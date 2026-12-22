/**
 * @file src/display_switch.h
 * @brief apollo-lts: list the host's monitors and switch the stream to one of them (docs/lts/FEATURE-display-list.md).
 */
#pragma once

// standard includes
#include <functional>
#include <string>
#include <vector>

// lib includes
#include <display_device/types.h>
#include <Simple-Web-Server/status_code.hpp>

// local includes
#include "crypto.h"

namespace display_switch {
  /// Value of mail::switch_display that means "the monitor passed to request_switch()". The shortcut only sends >= 0.
  constexpr int BY_ID = -1;

  struct request_t {
    crypto::PERM perm;  ///< Permissions of the paired client.
    bool keyboard_enabled;  ///< The host's `keyboard` setting.
    bool streaming;  ///< The client has a session right now.
    bool is_switch;  ///< Switch (POST) or list (GET).
    std::string id;  ///< Target monitor (switch only).
  };

  struct reply_t {
    SimpleWeb::StatusCode code;
    std::string body;  ///< JSON
  };

  /**
   * @brief Whether a client may list and switch monitors: exactly when it could use the Ctrl+Alt+Shift+F1..F13 shortcut.
   */
  bool allowed(crypto::PERM perm, bool keyboard_enabled);

  /**
   * @brief Answer a request. Nothing is enumerated or switched unless every check passes.
   * @param capturing Display name (`\\.\DISPLAYn`) being captured, empty if none.
   */
  reply_t handle(
    const request_t &request,
    const std::string &capturing,
    const std::function<display_device::EnumeratedDeviceList()> &enumerate,
    const std::function<void(const std::string &)> &do_switch
  );

  /**
   * @brief JSON list of the active monitors, ordered by position on the desktop.
   */
  std::string list_json(display_device::EnumeratedDeviceList devices, const std::string &capturing);

  /**
   * @brief Index to capture for a mail::switch_display event.
   * @param event Index from the shortcut (clamped, as upstream), or BY_ID.
   * @param names Display names enumerated just now. Not empty.
   * @param current Index to keep if the requested monitor is gone.
   * @param requested_name Display name the requested id has just now, empty if it has none. Only called for BY_ID.
   */
  int pick_index(int event, const std::vector<std::string> &names, int current, const std::function<std::string()> &requested_name);

  /// pick_index() for the monitor passed to request_switch(). Capture thread only.
  int resolve(int event, const std::vector<std::string> &names, int current);

  /// Ask the capture thread to switch to a monitor by device id. Does nothing if no capture is running.
  void request_switch(const std::string &id);

  /// Set by the capture thread when it opened a display, and to an empty string when it ends.
  void set_capturing(const std::string &display_name);
  std::string get_capturing();
}  // namespace display_switch
