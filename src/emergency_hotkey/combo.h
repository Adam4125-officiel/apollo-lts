/**
 * @file src/emergency_hotkey/combo.h
 * @brief apollo-lts: platform-independent logic of the emergency stop hotkey (docs/lts/FEATURE-emergency-hotkey.md).
 *
 * Key codes are Windows virtual-key codes (they are plain numbers, so this file builds and is unit tested everywhere).
 */
#pragma once

// standard includes
#include <bitset>
#include <chrono>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace emergency_hotkey {
  /// Windows virtual-key codes used here (values from WinUser.h).
  namespace vk {
    constexpr std::uint8_t shift = 0x10, control = 0x11, menu = 0x12;
    constexpr std::uint8_t lshift = 0xA0, rshift = 0xA1, lcontrol = 0xA2, rcontrol = 0xA3, lmenu = 0xA4, rmenu = 0xA5;
    constexpr std::uint8_t lwin = 0x5B, rwin = 0x5C;
  }  // namespace vk

  struct combo_t {
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    bool win = false;
    std::uint8_t key = 0;  ///< The one non-modifier key (virtual-key code).

    bool operator==(const combo_t &) const = default;
  };

  /**
   * @brief Parse a combo such as "Ctrl+Alt+Shift+F12" (case-insensitive, spaces ignored).
   * @details Modifiers: Ctrl (or Control), Alt, Shift, Win. Keys: F1-F24, A-Z, 0-9, Pause, ScrollLock, Insert,
   *          Delete, Home, End, PageUp, PageDown. Exactly one key, each modifier at most once, and at least one of
   *          Ctrl, Alt or Win (Shift alone is ordinary typing).
   * @return The combo, or nothing if the text is not a valid combo.
   */
  std::optional<combo_t> parse_combo(std::string_view text);

  /// Normalized text of a combo, e.g. "Ctrl+Alt+Shift+F12".
  std::string to_string(const combo_t &combo);

  /// What to do with one keyboard event.
  enum class verdict_e {
    pass,  ///< Let the event through.
    trigger,  ///< The combo was pressed: act, and swallow this key-down.
    swallow,  ///< Swallow (auto-repeat or release of the key that triggered).
  };

  /**
   * @brief Tracks which keys are down on the physical keyboard and recognizes the combo.
   * @details Injected events (SendInput, which is how Apollo replays the client's keys) are ignored entirely, for the
   *          whole chord: they neither count as held modifiers nor trigger. Modifier state is tracked by the matcher,
   *          never read from the OS, because the OS key state also contains keys held by the client.
   */
  class matcher_t {
  public:
    /// @param still_down Reports whether a key is down right now (any source). A key this matcher believes is
    ///        physically down but which the OS reports as up had its release delivered elsewhere (e.g. the lock
    ///        screen): it is forgotten. May be empty (tests).
    explicit matcher_t(combo_t combo, std::function<bool(std::uint8_t)> still_down = {});

    verdict_e on_event(std::uint8_t vk_code, bool down, bool injected);

  private:
    bool modifier_down(std::uint8_t generic, std::uint8_t left, std::uint8_t right) const;
    void forget_stale_keys();

    combo_t _combo;
    std::function<bool(std::uint8_t)> _still_down;
    std::bitset<256> _down;
    bool _swallowing_key = false;
  };

  /// What a recognized press does.
  enum class action_e {
    stop_session,  ///< First press: same as quitting the app from the client.
    force_extend,  ///< Second press within the window: turn every monitor on (like Win+P, Extend).
  };

  /// A press within this long after the previous one is a second press.
  constexpr std::chrono::seconds second_press_window {5};

  /// Classifies presses: a press within second_press_window of a first press is a second press; the next one is a
  /// first press again.
  class press_tracker_t {
  public:
    action_e on_press(std::chrono::steady_clock::time_point now);

  private:
    std::optional<std::chrono::steady_clock::time_point> _first_press;
  };
}  // namespace emergency_hotkey
