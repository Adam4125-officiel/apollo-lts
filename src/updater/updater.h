/**
 * @file src/updater/updater.h
 * @brief apollo-lts: silent auto-update service (docs/lts/FEATURE-auto-update.md).
 *
 * All log lines start with "Updater:". Any error leaves the current install untouched.
 */
#pragma once

// standard includes
#include <chrono>
#include <string>

// lib includes
#include <nlohmann/json.hpp>

namespace updater {
  /// Start the background updater (call once, after the web servers and the tray have started).
  void start();

  /// Stop the background updater (blocks until its thread has exited).
  void stop();

  /**
   * @brief State for the web UI: mode, channel, last check/result, pending version, streaming flag, and
   * `checking` / `check_outcome` ("", "up_to_date", "ready", "available" or "error"; result of the last check).
   */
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

  enum class check_now_e {
    started,  ///< A check was queued on the updater thread.
    in_progress,  ///< A check is already queued or running.
    throttled,  ///< Too soon after the previous manual check.
    unavailable,  ///< The updater isn't running (yet), or an install is in progress.
  };

  struct check_request_t {
    check_now_e result;
    std::chrono::seconds retry_after {0};  ///< Only set when throttled.
  };

  /**
   * @brief "Check for updates now" from the web UI. Non-blocking.
   *
   * Runs the same check as the schedule: only `auto_update = enabled` downloads and verifies; `notify` and
   * `disabled` only report. Installing still follows the normal rules.
   * @param from_tray Show the result as a tray notification.
   */
  check_request_t request_check_now(bool from_tray = false);

  /// "Check for updates" from the tray. Non-blocking.
  void tray_check_now();

  /// "Update now" from the tray: asks for confirmation in the user session if a stream is active. Non-blocking.
  void tray_install_now();
}  // namespace updater
