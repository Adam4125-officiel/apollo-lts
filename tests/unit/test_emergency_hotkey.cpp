/**
 * @file tests/unit/test_emergency_hotkey.cpp
 * @brief apollo-lts: tests for the emergency hotkey's pure logic (src/emergency_hotkey/combo.*).
 */
#include "../tests_common.h"

#include <set>
#include <src/emergency_hotkey/combo.h>

using namespace emergency_hotkey;
using namespace std::literals;

namespace {
  constexpr std::uint8_t F12 = 0x7B;

  combo_t default_combo() {
    return combo_t {.ctrl = true, .alt = true, .shift = true, .win = false, .key = F12};
  }

  struct keyboard_t {
    matcher_t m;
    std::set<std::uint8_t> os_down;  ///< what GetAsyncKeyState would report (any source)

    explicit keyboard_t(combo_t c):
        m {c, [this](std::uint8_t k) {
             return os_down.contains(k);
           }} {
    }

    verdict_e press(std::uint8_t k, bool injected = false) {
      auto v = m.on_event(k, true, injected);
      os_down.insert(k);
      return v;
    }

    verdict_e release(std::uint8_t k, bool injected = false) {
      auto v = m.on_event(k, false, injected);
      os_down.erase(k);
      return v;
    }
  };
}  // namespace

TEST(EmergencyHotkeyParse, ValidCombos) {
  EXPECT_EQ(parse_combo("Ctrl+Alt+Shift+F12"), default_combo());
  EXPECT_EQ(parse_combo(" ctrl + ALT + shift + f12 "), default_combo());
  EXPECT_EQ(parse_combo("Shift+Control+F12+Alt"), default_combo());
  EXPECT_EQ(parse_combo("Win+Alt+K"), (combo_t {.alt = true, .win = true, .key = 'K'}));
  EXPECT_EQ(parse_combo("Ctrl+F1"), (combo_t {.ctrl = true, .key = 0x70}));
  EXPECT_EQ(parse_combo("Ctrl+F24"), (combo_t {.ctrl = true, .key = 0x87}));
  EXPECT_EQ(parse_combo("Alt+0"), (combo_t {.alt = true, .key = '0'}));
  EXPECT_EQ(parse_combo("Ctrl+Alt+Pause"), (combo_t {.ctrl = true, .alt = true, .key = 0x13}));
  EXPECT_EQ(parse_combo("Ctrl+Alt+pagedown"), (combo_t {.ctrl = true, .alt = true, .key = 0x22}));
}

TEST(EmergencyHotkeyParse, InvalidCombos) {
  for (const auto text : {""sv, " "sv, "F12"sv, "Shift+F12"sv, "Ctrl+Alt"sv, "Ctrl+F12+F11"sv, "Ctrl+Ctrl+F12"sv,
                          "Ctrl++F12"sv, "+Ctrl+F12"sv, "Ctrl+F12+"sv, "Ctrl+F0"sv, "Ctrl+F25"sv, "Ctrl+F012"sv,
                          "Ctrl+Enter"sv, "Ctrl+é"sv, "Hyper+F12"sv}) {
    EXPECT_FALSE(parse_combo(text).has_value()) << text;
  }
}

TEST(EmergencyHotkeyParse, ToStringRoundTrips) {
  EXPECT_EQ(to_string(default_combo()), "Ctrl+Alt+Shift+F12");
  for (const auto text : {"Ctrl+Alt+Shift+F12"sv, "Alt+Win+K"sv, "Ctrl+ScrollLock"sv, "Ctrl+Alt+9"sv}) {
    const auto c = parse_combo(text);
    ASSERT_TRUE(c.has_value()) << text;
    EXPECT_EQ(parse_combo(to_string(*c)), c) << text;
  }
}

TEST(EmergencyHotkeyMatcher, PhysicalChordTriggersAndSwallowsKey) {
  keyboard_t kb {default_combo()};
  EXPECT_EQ(kb.press(vk::lcontrol), verdict_e::pass);
  EXPECT_EQ(kb.press(vk::lmenu), verdict_e::pass);
  EXPECT_EQ(kb.press(vk::rshift), verdict_e::pass);
  EXPECT_EQ(kb.press(F12), verdict_e::trigger);
  EXPECT_EQ(kb.press(F12), verdict_e::swallow);  // auto-repeat: no second trigger
  EXPECT_EQ(kb.release(F12), verdict_e::swallow);
  EXPECT_EQ(kb.release(vk::rshift), verdict_e::pass);
  // Pressing F12 again while Ctrl+Alt are held but not Shift: no trigger.
  EXPECT_EQ(kb.press(F12), verdict_e::pass);
  EXPECT_EQ(kb.release(F12), verdict_e::pass);
}

TEST(EmergencyHotkeyMatcher, InjectedKeysNeverCount) {
  keyboard_t kb {default_combo()};
  // Whole chord from the stream.
  kb.press(vk::lcontrol, true);
  kb.press(vk::lmenu, true);
  kb.press(vk::lshift, true);
  EXPECT_EQ(kb.press(F12, true), verdict_e::pass);
  EXPECT_EQ(kb.release(F12, true), verdict_e::pass);
  // Modifiers held by the client + physical F12: no trigger.
  EXPECT_EQ(kb.press(F12), verdict_e::pass);
  kb.release(F12);
  kb.release(vk::lcontrol, true);
  kb.release(vk::lmenu, true);
  kb.release(vk::lshift, true);
  // Physical modifiers + injected F12: no trigger.
  kb.press(vk::lcontrol);
  kb.press(vk::lmenu);
  kb.press(vk::lshift);
  EXPECT_EQ(kb.press(F12, true), verdict_e::pass);
}

TEST(EmergencyHotkeyMatcher, ExtraModifierDoesNotTrigger) {
  keyboard_t kb {default_combo()};
  kb.press(vk::lcontrol);
  kb.press(vk::lmenu);
  kb.press(vk::lshift);
  kb.press(vk::lwin);
  EXPECT_EQ(kb.press(F12), verdict_e::pass);
}

TEST(EmergencyHotkeyMatcher, OtherKeysPass) {
  keyboard_t kb {default_combo()};
  kb.press(vk::lcontrol);
  kb.press(vk::lmenu);
  kb.press(vk::lshift);
  EXPECT_EQ(kb.press(0x7A), verdict_e::pass);  // F11
  EXPECT_EQ(kb.release(0x7A), verdict_e::pass);
}

TEST(EmergencyHotkeyMatcher, StaleModifierIsForgotten) {
  keyboard_t kb {default_combo()};
  kb.press(vk::lcontrol);
  kb.press(vk::lmenu);
  kb.press(vk::lshift);
  // Their releases went to another desktop (e.g. the lock screen): the OS reports them up, the matcher never saw it.
  kb.os_down.clear();
  EXPECT_EQ(kb.press(F12), verdict_e::pass);  // F12 alone must not trigger
}

TEST(EmergencyHotkeyMatcher, GenericModifierCodesCount) {
  keyboard_t kb {combo_t {.ctrl = true, .alt = true, .key = 'K'}};
  kb.press(vk::control);
  kb.press(vk::menu);
  EXPECT_EQ(kb.press('K'), verdict_e::trigger);
}

TEST(EmergencyHotkeyPresses, SecondPressWithinWindow) {
  press_tracker_t t;
  const auto t0 = std::chrono::steady_clock::time_point {} + 1h;
  EXPECT_EQ(t.on_press(t0), action_e::stop_session);
  EXPECT_EQ(t.on_press(t0 + 2s), action_e::force_extend);
  EXPECT_EQ(t.on_press(t0 + 3s), action_e::stop_session);  // third press starts over
  EXPECT_EQ(t.on_press(t0 + 3s + second_press_window), action_e::force_extend);
  EXPECT_EQ(t.on_press(t0 + 20s), action_e::stop_session);
  EXPECT_EQ(t.on_press(t0 + 20s + second_press_window + 1ms), action_e::stop_session);  // too late
}
