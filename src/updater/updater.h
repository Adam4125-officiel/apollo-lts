/**
 * @file src/updater/updater.h
 * @brief apollo-lts: silent auto-update service (docs/lts/FEATURE-auto-update.md).
 *
 * All log lines start with "Updater:". Any error leaves the current install untouched.
 */
#pragma once

// standard includes
#include <string>

// lib includes
#include <nlohmann/json.hpp>

namespace updater {
  /// Start the background updater (call once, after the web servers and the tray have started).
  void start();

  /// Stop the background updater (blocks until its thread has exited).
  void stop();

  /// State for the web UI: mode, channel, last check/result, pending version, streaming flag.
  nlohmann::json status();

  enum class install_now_e {
    started,  ///< The install was queued.
    needs_confirmation,  ///< A stream is active; ask the user and call again with confirmed = true.
    nothing_pending,  ///< No verified update is pending (or an install is already running).
    unavailable,  ///< Auto-install is not possible on this build/host (see status()["blocked_reason"]).
  };

  /**
   * @brief "Update now" from the web UI or the tray.
   * @param confirmed_streaming The user confirmed that an active stream may be disconnected.
   */
  install_now_e request_install_now(bool confirmed_streaming);

  /// "Update now" from the tray: asks for confirmation in the user session if a stream is active. Non-blocking.
  void tray_install_now();
}  // namespace updater
