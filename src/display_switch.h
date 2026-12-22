/**
 * @file src/display_switch.h
 * @brief apollo-lts: list the host's monitors and switch the stream to one of them (docs/lts/FEATURE-display-list.md).
 */
#pragma once

// standard includes
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// lib includes
#include <display_device/types.h>
#include <Simple-Web-Server/status_code.hpp>

// local includes
#include "crypto.h"
#include "display_device.h"
#include "utility.h"

namespace input {
  struct touch_port_t;
}

namespace display_switch {
  /// Value of mail::switch_display that means "the monitor passed to request_switch()". The shortcut only sends >= 0.
  constexpr int BY_ID = -1;

  struct request_t {
    crypto::PERM perm;  ///< Permissions of the paired client.
    bool keyboard_enabled;  ///< The host's `keyboard` setting.
    bool mouse_enabled;  ///< The host's `mouse` setting.
    bool streaming;  ///< The client has a session right now.
    bool is_switch;  ///< Switch (POST) or list (GET).
    std::string id;  ///< Target monitor (switch only).
    bool center_cursor;  ///< Also move the mouse cursor there (switch only). Ignored without mouse permission.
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
    const std::function<void(const std::string &id, bool center_cursor)> &do_switch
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
  int resolve(
    int event,
    const std::vector<std::string> &names,
    int current,
    const std::function<std::string(const std::string &)> &display_name_of = display_device::map_output_name
  );

  /// Ask the capture thread to switch to a monitor by device id. Does nothing if no capture is running.
  void request_switch(const std::string &id, bool center_cursor);

  /**
   * @brief Set by the capture thread when it opened a display, and to an empty string when it ends.
   * @return True if this completes a switch whose request asked to move the cursor to this display.
   */
  bool set_capturing(const std::string &display_name);
  std::string get_capturing();

  /**
   * @brief Where to put the cursor to have it in the middle of the captured monitor.
   * @param cursor Cursor position from the top-left corner of the whole desktop, if known.
   * @return Position on the monitor for platf::abs_mouse(), or nothing if the cursor is already on it (or unknown).
   */
  std::optional<std::pair<float, float>> cursor_target(const input::touch_port_t &port, const std::optional<util::point_t> &cursor);

  /// Cursor position from the top-left corner of the whole desktop. Windows only.
  std::optional<util::point_t> cursor_position();
}  // namespace display_switch
