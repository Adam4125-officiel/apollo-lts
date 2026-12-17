/**
 * @file src/emergency_hotkey/combo.cpp
 * @brief apollo-lts: platform-independent logic of the emergency stop hotkey.
 */
// standard includes
#include <algorithm>
#include <array>
#include <cctype>
#include <utility>

// local includes
#include "combo.h"

namespace emergency_hotkey {
  namespace {
    struct named_key_t {
      std::string_view name;
      std::uint8_t code;
    };

    // Named keys besides F1-F24, A-Z and 0-9. The first name of a code is the one to_string() prints.
    constexpr std::array named_keys {
      named_key_t {"Pause", 0x13},
      named_key_t {"ScrollLock", 0x91},
      named_key_t {"Insert", 0x2D},
      named_key_t {"Delete", 0x2E},
      named_key_t {"Home", 0x24},
      named_key_t {"End", 0x23},
      named_key_t {"PageUp", 0x21},
      named_key_t {"PageDown", 0x22},
    };

    std::string lower(std::string_view s) {
      std::string out;
      out.reserve(s.size());
      for (const char c : s) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
      }
      return out;
    }

    std::optional<std::uint8_t> parse_key(const std::string &k) {
      if (k.size() == 1) {
        const char c = k[0];
        if (c >= 'a' && c <= 'z') {
          return static_cast<std::uint8_t>('A' + (c - 'a'));
        }
        if (c >= '0' && c <= '9') {
          return static_cast<std::uint8_t>(c);
        }
        return std::nullopt;
      }
      if (k[0] == 'f' && k.size() <= 3 && std::all_of(k.begin() + 1, k.end(), [](char c) {
            return c >= '0' && c <= '9';
          })) {
        if (k[1] == '0') {
          return std::nullopt;
        }
        const int n = std::stoi(k.substr(1));
        if (n >= 1 && n <= 24) {
          return static_cast<std::uint8_t>(0x70 + n - 1);  // VK_F1 = 0x70 ... VK_F24 = 0x87
        }
        return std::nullopt;
      }
      for (const auto &named : named_keys) {
        if (k == lower(named.name)) {
          return named.code;
        }
      }
      return std::nullopt;
    }

    std::string key_name(std::uint8_t code) {
      if (code >= 'A' && code <= 'Z') {
        return std::string(1, static_cast<char>(code));
      }
      if (code >= '0' && code <= '9') {
        return std::string(1, static_cast<char>(code));
      }
      if (code >= 0x70 && code <= 0x87) {
        return "F" + std::to_string(code - 0x70 + 1);
      }
      for (const auto &named : named_keys) {
        if (named.code == code) {
          return std::string(named.name);
        }
      }
      return "?";
    }
  }  // namespace

  std::optional<combo_t> parse_combo(std::string_view text) {
    std::string cleaned;
    for (const char c : text) {
      if (!std::isspace(static_cast<unsigned char>(c))) {
        cleaned.push_back(c);
      }
    }
    cleaned = lower(cleaned);
    if (cleaned.empty()) {
      return std::nullopt;
    }

    combo_t combo;
    bool have_key = false;
    std::size_t start = 0;
    while (true) {
      const auto plus = cleaned.find('+', start);
      const std::string token = cleaned.substr(start, plus == std::string::npos ? std::string::npos : plus - start);
      if (token.empty()) {
        return std::nullopt;  // "Ctrl++F12", leading or trailing '+'
      }

      bool *modifier = nullptr;
      if (token == "ctrl" || token == "control") {
        modifier = &combo.ctrl;
      } else if (token == "alt") {
        modifier = &combo.alt;
      } else if (token == "shift") {
        modifier = &combo.shift;
      } else if (token == "win") {
        modifier = &combo.win;
      }

      if (modifier) {
        if (*modifier) {
          return std::nullopt;  // repeated modifier
        }
        *modifier = true;
      } else {
        const auto key = parse_key(token);
        if (!key || have_key) {
          return std::nullopt;  // unknown key, or two keys
        }
        combo.key = *key;
        have_key = true;
      }

      if (plus == std::string::npos) {
        break;
      }
      start = plus + 1;
    }

    if (!have_key || !(combo.ctrl || combo.alt || combo.win)) {
      return std::nullopt;
    }
    return combo;
  }

  std::string to_string(const combo_t &combo) {
    std::string out;
    if (combo.ctrl) {
      out += "Ctrl+";
    }
    if (combo.alt) {
      out += "Alt+";
    }
    if (combo.shift) {
      out += "Shift+";
    }
    if (combo.win) {
      out += "Win+";
    }
    return out + key_name(combo.key);
  }

  matcher_t::matcher_t(combo_t combo, std::function<bool(std::uint8_t)> still_down):
      _combo {combo},
      _still_down {std::move(still_down)} {
  }

  bool matcher_t::modifier_down(std::uint8_t generic, std::uint8_t left, std::uint8_t right) const {
    return _down[generic] || _down[left] || _down[right];
  }

  void matcher_t::forget_stale_keys() {
    if (!_still_down) {
      return;
    }
    for (std::size_t code = 0; code < _down.size(); ++code) {
      if (_down[code] && !_still_down(static_cast<std::uint8_t>(code))) {
        _down[code] = false;
      }
    }
  }

  verdict_e matcher_t::on_event(std::uint8_t vk_code, bool down, bool injected) {
    if (injected) {
      // Keys replayed from the stream (or by any other software) never count, not even as held modifiers.
      return verdict_e::pass;
    }

    const bool was_down = _down[vk_code];
    _down[vk_code] = down;

    if (vk_code != _combo.key) {
      return verdict_e::pass;
    }

    if (!down) {
      if (_swallowing_key) {
        _swallowing_key = false;
        return verdict_e::swallow;
      }
      return verdict_e::pass;
    }

    if (was_down) {
      // Auto-repeat: never a new press.
      return _swallowing_key ? verdict_e::swallow : verdict_e::pass;
    }

    forget_stale_keys();
    _down[vk_code] = true;  // the key itself is down whatever the OS said a moment ago

    const bool ctrl = modifier_down(vk::control, vk::lcontrol, vk::rcontrol);
    const bool alt = modifier_down(vk::menu, vk::lmenu, vk::rmenu);
    const bool shift = modifier_down(vk::shift, vk::lshift, vk::rshift);
    const bool win = _down[vk::lwin] || _down[vk::rwin];
    if (ctrl == _combo.ctrl && alt == _combo.alt && shift == _combo.shift && win == _combo.win) {
      _swallowing_key = true;
      return verdict_e::trigger;
    }
    return verdict_e::pass;
  }

  action_e press_tracker_t::on_press(std::chrono::steady_clock::time_point now) {
    if (_first_press && now - *_first_press <= second_press_window) {
      _first_press.reset();
      return action_e::force_extend;
    }
    _first_press = now;
    return action_e::stop_session;
  }
}  // namespace emergency_hotkey
