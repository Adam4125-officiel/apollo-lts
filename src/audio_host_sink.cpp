/**
 * @file src/audio_host_sink.cpp
 * @brief apollo-lts: which audio device to give back to the user after a stream.
 */
// local includes
#include "audio_host_sink.h"

using namespace std::literals;

namespace audio {
  host_sink_choice_t choose_host_sink(
    const std::string &current_default,
    const std::optional<std::string> &before_display_change,
    const std::string &configured_sink,
    const std::function<bool(const std::string &)> &is_virtual
  ) {
    const auto usable = [&](const std::string &sink) {
      return !sink.empty() && !is_virtual(sink);
    };

    if (before_display_change && usable(*before_display_change) && *before_display_change != current_default) {
      return {*before_display_change, "the default changed while the displays were being set up"sv};
    }
    if (usable(current_default)) {
      return {current_default, "current default"sv};
    }
    if (usable(configured_sink)) {
      return {configured_sink, "the current default is the virtual sink; using audio_sink instead"sv};
    }
    // Upstream behavior: nothing better is known.
    return {current_default, "the current default is the virtual sink and nothing else is known"sv};
  }

  bool should_reassert_host_sink(
    const std::string &current_default,
    const std::string &user_sink,
    bool user_sink_available,
    const std::function<bool(const std::string &)> &is_virtual
  ) {
    return user_sink_available && !user_sink.empty() && !is_virtual(user_sink) && current_default != user_sink &&
           is_virtual(current_default);
  }
}  // namespace audio
