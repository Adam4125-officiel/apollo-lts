/**
 * @file src/audio_host_sink.h
 * @brief apollo-lts: which audio device to give back to the user after a stream (docs/lts/DECISIONS.md #39).
 */
#pragma once

// standard includes
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace audio {
  struct host_sink_choice_t {
    std::string sink;  ///< The device to restore when the stream ends.
    std::string_view reason;  ///< For the log.
  };

  /**
   * @brief Pick the device that counts as the user's own default (the one restored after the stream).
   * @param current_default Default playback device right now (when the audio context starts).
   * @param before_display_change Default playback device recorded before Apollo changed the displays for this
   *        session, if any. Turning a monitor off or changing its mode can make its audio endpoint disappear for a
   *        moment, and Windows then moves the default elsewhere (often to Steam Streaming Speakers).
   * @param configured_sink The `audio_sink` setting (may be empty).
   * @param is_virtual Whether a device is the virtual sink (Steam Streaming Speakers or `virtual_sink`), which is
   *        never the user's own device.
   */
  host_sink_choice_t choose_host_sink(
    const std::string &current_default,
    const std::optional<std::string> &before_display_change,
    const std::string &configured_sink,
    const std::function<bool(const std::string &)> &is_virtual
  );
}  // namespace audio
