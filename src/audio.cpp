/**
 * @file src/audio.cpp
 * @brief Definitions for audio capture and encoding.
 */
// standard includes
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <optional>
#include <thread>

// lib includes
#include <opus/opus_multistream.h>

// local includes
#include "audio.h"
#include "audio_host_sink.h"  // apollo-lts
#include "config.h"
#include "globals.h"
#include "logging.h"
#include "platform/common.h"
#include "thread_safe.h"
#include "utility.h"

namespace audio {
  using namespace std::literals;
  using opus_t = util::safe_ptr<OpusMSEncoder, opus_multistream_encoder_destroy>;
  using sample_queue_t = std::shared_ptr<safe::queue_t<std::vector<float>>>;

  static int start_audio_control(audio_ctx_t &ctx);
  static void stop_audio_control(audio_ctx_t &);
  static void apply_surround_params(opus_stream_config_t &stream, const stream_params_t &params);

  int map_stream(int channels, bool quality);

  constexpr auto SAMPLE_RATE = 48000;

  // NOTE: If you adjust the bitrates listed here, make sure to update the
  // corresponding bitrate adjustment logic in rtsp_stream::cmd_announce()
  opus_stream_config_t stream_configs[MAX_STREAM_CONFIG] {
    {
      SAMPLE_RATE,
      2,
      1,
      1,
      platf::speaker::map_stereo,
      96000,
    },
    {
      SAMPLE_RATE,
      2,
      1,
      1,
      platf::speaker::map_stereo,
      512000,
    },
    {
      SAMPLE_RATE,
      6,
      4,
      2,
      platf::speaker::map_surround51,
      256000,
    },
    {
      SAMPLE_RATE,
      6,
      6,
      0,
      platf::speaker::map_surround51,
      1536000,
    },
    {
      SAMPLE_RATE,
      8,
      5,
      3,
      platf::speaker::map_surround71,
      450000,
    },
    {
      SAMPLE_RATE,
      8,
      8,
      0,
      platf::speaker::map_surround71,
      2048000,
    },
  };

  void encodeThread(sample_queue_t samples, config_t config, void *channel_data) {
    auto packets = mail::man->queue<packet_t>(mail::audio_packets);
    auto stream = stream_configs[map_stream(config.channels, config.flags[config_t::HIGH_QUALITY])];
    if (config.flags[config_t::CUSTOM_SURROUND_PARAMS]) {
      apply_surround_params(stream, config.customStreamParams);
    }

    // Encoding takes place on this thread
    platf::adjust_thread_priority(platf::thread_priority_e::high);

    opus_t opus {opus_multistream_encoder_create(
      stream.sampleRate,
      stream.channelCount,
      stream.streams,
      stream.coupledStreams,
      stream.mapping,
      OPUS_APPLICATION_RESTRICTED_LOWDELAY,
      nullptr
    )};

    opus_multistream_encoder_ctl(opus.get(), OPUS_SET_BITRATE(stream.bitrate));
    opus_multistream_encoder_ctl(opus.get(), OPUS_SET_VBR(0));

    BOOST_LOG(info) << "Opus initialized: "sv << stream.sampleRate / 1000 << " kHz, "sv
                    << stream.channelCount << " channels, "sv
                    << stream.bitrate / 1000 << " kbps (total), LOWDELAY"sv;

    auto frame_size = config.packetDuration * stream.sampleRate / 1000;
    while (auto sample = samples->pop()) {
      buffer_t packet {1400};

      int bytes = opus_multistream_encode_float(opus.get(), sample->data(), frame_size, std::begin(packet), packet.size());
      if (bytes < 0) {
        BOOST_LOG(error) << "Couldn't encode audio: "sv << opus_strerror(bytes);
        packets->stop();

        return;
      }

      packet.fake_resize(bytes);
      packets->raise(channel_data, std::move(packet));
    }
  }

  void capture(safe::mail_t mail, config_t config, void *channel_data) {
    auto shutdown_event = mail->event<bool>(mail::shutdown);
    if (!config::audio.stream || config.input_only) {
      shutdown_event->view();
      return;
    }
    auto stream = stream_configs[map_stream(config.channels, config.flags[config_t::HIGH_QUALITY])];
    if (config.flags[config_t::CUSTOM_SURROUND_PARAMS]) {
      apply_surround_params(stream, config.customStreamParams);
    }

    auto ref = get_audio_ctx_ref();
    if (!ref) {
      return;
    }

    auto init_failure_fg = util::fail_guard([&shutdown_event]() {
      BOOST_LOG(error) << "Unable to initialize audio capture. The stream will not have audio."sv;

      // Wait for shutdown to be signalled if we fail init.
      // This allows streaming to continue without audio.
      shutdown_event->view();
      return;
    });

    auto &control = ref->control;
    if (!control) {
      return;
    }

    // Order of priority:
    // 1. Virtual sink
    // 2. Audio sink
    // 3. Host
    std::string *sink = &ref->sink.host;
    if (!config::audio.sink.empty()) {
      sink = &config::audio.sink;
    }

    // Prefer the virtual sink if host playback is disabled or there's no other sink
    if (ref->sink.null && (!config.flags[config_t::HOST_AUDIO] || sink->empty())) {
      auto &null = *ref->sink.null;
      switch (stream.channelCount) {
        case 2:
          sink = &null.stereo;
          break;
        case 6:
          sink = &null.surround51;
          break;
        case 8:
          sink = &null.surround71;
          break;
      }
    }

    BOOST_LOG(info) << "Selected audio sink: "sv << *sink;

    // Only the first to start a session may change the default sink
    if (!ref->sink_flag->exchange(true, std::memory_order_acquire)) {
      // If the selected sink is different than the current one, change sinks.
      // apollo-lts: compare with the actual default, and also restore when the device to restore is not the
      // current default (it was moved while the displays changed). Same as upstream when both are equal.
      const bool switch_sink = ref->default_at_start != *sink;
      ref->restore_sink = switch_sink || ref->sink.host != ref->default_at_start;
      if (switch_sink) {
        if (control->set_sink(*sink)) {
          return;
        }
      }
    }

    auto frame_size = config.packetDuration * stream.sampleRate / 1000;
    auto mic = control->microphone(stream.mapping, stream.channelCount, stream.sampleRate, frame_size);
    if (!mic) {
      return;
    }

    // Audio is initialized, so we don't want to print the failure message
    init_failure_fg.disable();

    // Capture takes place on this thread
    platf::adjust_thread_priority(platf::thread_priority_e::critical);

    auto samples = std::make_shared<sample_queue_t::element_type>(30);
    std::thread thread {encodeThread, samples, config, channel_data};

    auto fg = util::fail_guard([&]() {
      samples->stop();
      thread.join();

      shutdown_event->view();
    });

    int samples_per_frame = frame_size * stream.channelCount;

    while (!shutdown_event->peek()) {
      std::vector<float> sample_buffer;
      sample_buffer.resize(samples_per_frame);

      auto status = mic->sample(sample_buffer);
      switch (status) {
        case platf::capture_e::ok:
          break;
        case platf::capture_e::timeout:
          continue;
        case platf::capture_e::reinit:
          if (config::audio.auto_capture) {
            BOOST_LOG(info) << "Reinitializing audio capture"sv;
            mic.reset();
            do {
              mic = control->microphone(stream.mapping, stream.channelCount, stream.sampleRate, frame_size);
              if (!mic) {
                BOOST_LOG(warning) << "Couldn't re-initialize audio input"sv;
              }
            } while (!mic && !shutdown_event->view(5s));
          }

          continue;
        default:
          return;
      }

      samples->raise(std::move(sample_buffer));
    }
  }

  audio_ctx_ref_t get_audio_ctx_ref() {
    static auto control_shared {safe::make_shared<audio_ctx_t>(start_audio_control, stop_audio_control)};
    return control_shared.ref();
  }

  bool is_audio_ctx_sink_available(const audio_ctx_t &ctx) {
    if (!ctx.control) {
      return false;
    }

    const std::string &sink = ctx.sink.host.empty() ? config::audio.sink : ctx.sink.host;
    if (sink.empty()) {
      return false;
    }

    return ctx.control->is_sink_available(sink);
  }

  // apollo-lts: default playback device recorded before the displays change (see remember_host_sink()).
  namespace {
    constexpr auto host_sink_snapshot_ttl = std::chrono::minutes {1};

    struct host_sink_snapshot_t {
      std::string sink;
      std::chrono::steady_clock::time_point taken;
    };

    std::mutex host_sink_snapshot_mutex;
    std::optional<host_sink_snapshot_t> host_sink_snapshot;

    bool is_virtual_sink(const platf::sink_t &sink, const std::string &device) {
      // Virtual sink names are "virtual-<format><device id>".
      return !device.empty() && sink.null &&
             (sink.null->stereo.ends_with(device) || sink.null->surround51.ends_with(device) ||
              sink.null->surround71.ends_with(device));
    }

    // Guard after a stream (should_reassert_host_sink()). One at a time; stopped by a new stream and at exit.
    class host_sink_guard_t {
    public:
      ~host_sink_guard_t() {
        stop();
      }

      void stop() {
        std::lock_guard lock {_control_mutex};
        stop_unlocked();
      }

      void start(const std::string &user_sink) {
        std::lock_guard lock {_control_mutex};
        stop_unlocked();
        _cancel = false;
        _thread = std::thread([this, user_sink]() {
          run(user_sink);
        });
      }

    private:
      void stop_unlocked() {
        {
          std::lock_guard lock {_wait_mutex};
          _cancel = true;
        }
        _cv.notify_all();
        if (_thread.joinable()) {
          _thread.join();
        }
      }

      /// Sleeps up to `duration`; returns false if cancelled.
      bool wait(std::chrono::milliseconds duration) {
        std::unique_lock lock {_wait_mutex};
        return !_cv.wait_for(lock, duration, [this] {
          return _cancel;
        });
      }

      void run(const std::string &user_sink) {
        auto control = platf::audio_control();
        if (!control) {
          return;
        }
        for (int i = 0; i < host_sink_guard_seconds; ++i) {
          if (!wait(1s)) {
            return;
          }
          const auto sink = control->sink_info();
          if (!sink) {
            continue;
          }
          const auto is_virtual = [&sink](const std::string &device) {
            return is_virtual_sink(*sink, device);
          };
          if (!should_reassert_host_sink(sink->host, user_sink, control->is_sink_available(user_sink), is_virtual)) {
            continue;
          }
          if (control->set_sink(user_sink) == 0) {
            BOOST_LOG(info) << "Default audio device fell back to the virtual sink after the stream; restored "sv << user_sink;
          } else {
            BOOST_LOG(warning) << "Default audio device fell back to the virtual sink after the stream; couldn't restore "sv << user_sink;
          }
        }
      }

      std::mutex _control_mutex;  ///< serializes start/stop
      std::mutex _wait_mutex;
      std::condition_variable _cv;
      bool _cancel = false;
      std::thread _thread;
    };

    host_sink_guard_t host_sink_guard;

    /// Returns the recorded device if it is recent, and forgets it either way.
    std::optional<std::string> take_host_sink_snapshot() {
      std::lock_guard lock {host_sink_snapshot_mutex};
      std::optional<std::string> result;
      if (host_sink_snapshot && std::chrono::steady_clock::now() - host_sink_snapshot->taken < host_sink_snapshot_ttl) {
        result = host_sink_snapshot->sink;
      }
      host_sink_snapshot.reset();
      return result;
    }
  }  // namespace

  void remember_host_sink() {
    {
      std::lock_guard lock {host_sink_snapshot_mutex};
      if (host_sink_snapshot && std::chrono::steady_clock::now() - host_sink_snapshot->taken < host_sink_snapshot_ttl) {
        return;  // already recorded for this launch, before any display change
      }
    }

    auto control = platf::audio_control();
    if (!control) {
      return;
    }
    auto sink = control->sink_info();
    if (!sink || sink->host.empty()) {
      return;
    }
    if (is_virtual_sink(*sink, sink->host)) {
      BOOST_LOG(info) << "Default audio device before the display change is the virtual sink; not recording it"sv;
      return;
    }

    BOOST_LOG(info) << "Default audio device before the display change: "sv << sink->host;
    std::lock_guard lock {host_sink_snapshot_mutex};
    host_sink_snapshot = host_sink_snapshot_t {sink->host, std::chrono::steady_clock::now()};
  }

  int map_stream(int channels, bool quality) {
    int shift = quality ? 1 : 0;
    switch (channels) {
      case 2:
        return STEREO + shift;
      case 6:
        return SURROUND51 + shift;
      case 8:
        return SURROUND71 + shift;
    }
    return STEREO;
  }

  int start_audio_control(audio_ctx_t &ctx) {
    host_sink_guard.stop();  // apollo-lts: a new stream owns the default device now

    auto fg = util::fail_guard([]() {
      BOOST_LOG(warning) << "There will be no audio"sv;
    });

    ctx.sink_flag = std::make_unique<std::atomic_bool>(false);

    // The default sink has not been replaced yet.
    ctx.restore_sink = false;

    if (!(ctx.control = platf::audio_control())) {
      return 0;
    }

    auto sink = ctx.control->sink_info();
    if (!sink) {
      // Let the calling code know it failed
      ctx.control.reset();
      return 0;
    }

    ctx.sink = std::move(*sink);
    ctx.default_at_start = ctx.sink.host;  // apollo-lts

    // apollo-lts: never treat the virtual sink, or a default Windows picked while the displays were changing, as
    // the user's own device (docs/lts/DECISIONS.md #39).
    {
      const auto before_display_change = take_host_sink_snapshot();
      const auto &sink_ref = ctx.sink;
      auto choice = choose_host_sink(ctx.sink.host, before_display_change, config::audio.sink, [&sink_ref](const std::string &device) {
        return is_virtual_sink(sink_ref, device);
      });
      if (choice.sink != ctx.sink.host) {
        BOOST_LOG(info) << "Default audio device now: "sv << ctx.sink.host << "; will restore "sv << choice.sink
                        << " after the stream ("sv << choice.reason << ')';
        ctx.sink.host = std::move(choice.sink);
      } else {
        BOOST_LOG(info) << "Default audio device to restore after the stream: "sv << ctx.sink.host;
      }
    }

    fg.disable();
    return 0;
  }

  void stop_audio_control(audio_ctx_t &ctx) {
    // Change back to the host sink, unless there was none
    const std::string &sink = ctx.sink.host.empty() ? config::audio.sink : ctx.sink.host;

    // apollo-lts: the display is usually restored after this point and can knock the default over to the virtual
    // sink again; watch for that for a while (DECISIONS #39).
    if (ctx.control && !sink.empty() && !is_virtual_sink(ctx.sink, sink)) {
      host_sink_guard.start(sink);
    }

    // restore audio-sink if applicable
    if (!ctx.restore_sink) {
      return;
    }

    if (!sink.empty()) {
      // Best effort, it's allowed to fail
      // apollo-lts: log the outcome; upstream only logged failures, so a wrong target left no trace.
      if (ctx.control->set_sink(sink) == 0) {
        BOOST_LOG(info) << "Restored default audio device: "sv << sink;
      } else {
        BOOST_LOG(warning) << "Couldn't restore default audio device: "sv << sink;
      }
    }
  }

  void apply_surround_params(opus_stream_config_t &stream, const stream_params_t &params) {
    stream.channelCount = params.channelCount;
    stream.streams = params.streams;
    stream.coupledStreams = params.coupledStreams;
    stream.mapping = params.mapping;
  }
}  // namespace audio
