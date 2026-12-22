/**
 * @file tests/unit/test_display_switch.cpp
 * @brief apollo-lts: tests for the monitor list and switch API (src/display_switch.*).
 */
#include "../tests_common.h"

#include <nlohmann/json.hpp>
#include <src/display_switch.h>

using namespace display_switch;
using SimpleWeb::StatusCode;
using PERM = crypto::PERM;

namespace {
  constexpr auto KBD_VIEW = static_cast<PERM>(static_cast<uint32_t>(PERM::input_kbd) | static_cast<uint32_t>(PERM::view));

  display_device::EnumeratedDevice device(const std::string &id, const std::string &display_name, const std::string &friendly_name, int x, bool primary = false) {
    display_device::EnumeratedDevice d;
    d.m_device_id = id;
    d.m_display_name = display_name;
    d.m_friendly_name = friendly_name;
    display_device::EnumeratedDevice::Info info;
    info.m_resolution = {2560, 1440};
    info.m_origin_point = {x, 0};
    info.m_primary = primary;
    d.m_info = info;
    return d;
  }

  display_device::EnumeratedDevice virtual_device(const std::string &id, const std::string &display_name, int x) {
    auto d = device(id, display_name, "My phone", x);
    d.m_edid = display_device::EdidData {"SMK", "D1CE", 1};
    return d;
  }

  display_device::EnumeratedDevice inactive_device(const std::string &id) {
    display_device::EnumeratedDevice d;
    d.m_device_id = id;
    d.m_friendly_name = "Off";
    return d;
  }

  nlohmann::json list(const display_device::EnumeratedDeviceList &devices, const std::string &capturing = {}) {
    return nlohmann::json::parse(list_json(devices, capturing)).at("displays");
  }

  struct call_t {
    reply_t reply;
    int enumerated = 0;
    std::vector<std::string> switched;

    nlohmann::json body() const {
      return nlohmann::json::parse(reply.body);
    }
  };

  call_t call(const request_t &request, const std::string &capturing = R"(\\.\DISPLAY1)") {
    call_t c;
    c.reply = handle(
      request,
      capturing,
      [&c]() {
        ++c.enumerated;
        return display_device::EnumeratedDeviceList {
          device("{a}", R"(\\.\DISPLAY1)", "A", 0, true),
          device("{b}", R"(\\.\DISPLAY2)", "B", 2560),
          inactive_device("{off}"),
        };
      },
      [&c](const std::string &id) {
        c.switched.push_back(id);
      }
    );
    return c;
  }
}  // namespace

TEST(DisplaySwitchPermission, SameAsTheKeyboardShortcut) {
  EXPECT_TRUE(allowed(KBD_VIEW, true));
  EXPECT_TRUE(allowed(PERM::_all, true));

  EXPECT_FALSE(allowed(KBD_VIEW, false));  // the host ignores client keyboards
  EXPECT_FALSE(allowed(PERM::_default, true));  // view only
  EXPECT_FALSE(allowed(PERM::input_kbd, true));  // no stream permission
  EXPECT_FALSE(allowed(PERM::_no, true));

  // Every permission except the keyboard
  const auto no_kbd = static_cast<PERM>(static_cast<uint32_t>(PERM::_all) & ~static_cast<uint32_t>(PERM::input_kbd));
  EXPECT_FALSE(allowed(no_kbd, true));
}

TEST(DisplaySwitchHandle, RefusesBeforeTouchingDisplays) {
  for (const bool is_switch : {false, true}) {
    auto c = call({PERM::_default, true, true, is_switch, "{b}"});
    EXPECT_EQ(c.reply.code, StatusCode::client_error_unauthorized);
    EXPECT_EQ(c.body().at("error"), "permission_denied");
    EXPECT_EQ(c.enumerated, 0);
    EXPECT_TRUE(c.switched.empty());

    c = call({KBD_VIEW, true, false, is_switch, "{b}"});
    EXPECT_EQ(c.reply.code, StatusCode::client_error_forbidden);
    EXPECT_EQ(c.body().at("error"), "not_streaming");
    EXPECT_EQ(c.enumerated, 0);
    EXPECT_TRUE(c.switched.empty());
  }
}

TEST(DisplaySwitchHandle, ListNeverSwitches) {
  const auto c = call({KBD_VIEW, true, true, false, "{b}"});
  EXPECT_EQ(c.reply.code, StatusCode::success_ok);
  EXPECT_EQ(c.body().at("displays").size(), 2);
  EXPECT_TRUE(c.switched.empty());
}

TEST(DisplaySwitchHandle, SwitchesToAnActiveDisplay) {
  const auto c = call({KBD_VIEW, true, true, true, "{b}"});
  EXPECT_EQ(c.reply.code, StatusCode::success_accepted);
  EXPECT_EQ(c.body(), nlohmann::json({{"id", "{b}"}}));
  EXPECT_EQ(c.switched, std::vector<std::string> {"{b}"});
}

TEST(DisplaySwitchHandle, RefusesBadTargets) {
  for (const auto &id : {"{unknown}", "{off}", "{B}", "0", R"(\\.\DISPLAY2)"}) {
    const auto c = call({KBD_VIEW, true, true, true, id});
    EXPECT_EQ(c.reply.code, StatusCode::client_error_not_found) << id;
    EXPECT_EQ(c.body().at("error"), "unknown_display");
    EXPECT_TRUE(c.switched.empty());
  }

  auto c = call({KBD_VIEW, true, true, true, ""});
  EXPECT_EQ(c.reply.code, StatusCode::client_error_bad_request);
  EXPECT_EQ(c.body().at("error"), "missing_id");
  EXPECT_TRUE(c.switched.empty());

  c = call({KBD_VIEW, true, true, true, "{b}"}, "");
  EXPECT_EQ(c.reply.code, StatusCode::client_error_conflict);
  EXPECT_EQ(c.body().at("error"), "not_capturing");
  EXPECT_TRUE(c.switched.empty());
}

TEST(DisplaySwitchList, FieldsAndCapturing) {
  const auto l = list({device("{a}", R"(\\.\DISPLAY1)", "LG ULTRAGEAR", 0, true), device("{b}", R"(\\.\DISPLAY10)", "DELL", 2560)}, R"(\\.\DISPLAY1)");
  EXPECT_EQ(l.at(0), nlohmann::json({
                       {"id", "{a}"},
                       {"number", 1},
                       {"name", "LG ULTRAGEAR"},
                       {"label", "LG ULTRAGEAR"},
                       {"virtual", false},
                       {"primary", true},
                       {"capturing", true},
                       {"x", 0},
                       {"y", 0},
                       {"width", 2560},
                       {"height", 1440},
                     }));
  EXPECT_EQ(l.at(1).at("capturing"), false);
}

TEST(DisplaySwitchList, NothingCapturedOrNoDisplay) {
  EXPECT_EQ(list({device("{a}", R"(\\.\DISPLAY1)", "A", 0)}).at(0).at("capturing"), false);
  EXPECT_EQ(list_json({}, ""), R"({"displays":[]})");
  EXPECT_EQ(list({inactive_device("{off}")}).size(), 0);
}

TEST(DisplaySwitchList, OrderedByPositionThenId) {
  const auto a = device("{a}", R"(\\.\DISPLAY3)", "A", 0, true);
  const auto b = device("{b}", R"(\\.\DISPLAY2)", "B", -1920);
  const auto c = device("{c}", R"(\\.\DISPLAY1)", "C", 0);  // same position as A (mirrored)
  const auto l = list({c, a, b});
  EXPECT_EQ(l, list({a, b, c}));
  EXPECT_EQ(l.at(0).at("id"), "{b}");
  EXPECT_EQ(l.at(1).at("id"), "{a}");
  EXPECT_EQ(l.at(2).at("id"), "{c}");
  EXPECT_EQ(l.at(2).at("number"), 3);
}

TEST(DisplaySwitchList, Labels) {
  const auto l = list({
    device("{1}", "1", "LG ULTRAGEAR", 0),
    device("{2}", "2", "", 100),
    device("{3}", "3", "LG ULTRAGEAR", 200),
    device("{4}", "4", "  ", 300),
    virtual_device("{5}", "5", 400),
  });
  EXPECT_EQ(l.at(0).at("label"), "LG ULTRAGEAR (1)");
  EXPECT_EQ(l.at(1).at("label"), "Display 2");
  EXPECT_EQ(l.at(1).at("name"), "");
  EXPECT_EQ(l.at(2).at("label"), "LG ULTRAGEAR (3)");
  EXPECT_EQ(l.at(2).at("name"), "LG ULTRAGEAR");
  EXPECT_EQ(l.at(3).at("label"), "Display 4");
  EXPECT_EQ(l.at(4).at("label"), "Virtual display");
  EXPECT_EQ(l.at(4).at("name"), "My phone");
  EXPECT_EQ(l.at(4).at("virtual"), true);

  const auto two = list({virtual_device("{1}", "1", 0), virtual_device("{2}", "2", 100)});
  EXPECT_EQ(two.at(0).at("label"), "Virtual display (1)");
  EXPECT_EQ(two.at(1).at("label"), "Virtual display (2)");
}

TEST(DisplaySwitchList, EscapesNames) {
  const std::string name = "A\"}],\\ <b>&\n\x01 \xC3\xA9";
  const auto body = list_json({device("{a}", "1", name, 0)}, "");
  EXPECT_EQ(nlohmann::json::parse(body).at("displays").at(0).at("name"), name);
  for (const char ch : body) {
    EXPECT_GE(static_cast<unsigned char>(ch), 0x20);
  }

  // Invalid UTF-8 is replaced, not thrown
  EXPECT_EQ(list({device("{a}", "1", "A\xFF", 0)}).at(0).at("name"), "A\xEF\xBF\xBD");
}

TEST(DisplaySwitchPickIndex, ShortcutIsClampedAsBefore) {
  const std::vector<std::string> names {"1", "2", "3"};
  const auto never = []() -> std::string {
    ADD_FAILURE() << "the shortcut must not look up an id";
    return {};
  };
  EXPECT_EQ(pick_index(0, names, 1, never), 0);
  EXPECT_EQ(pick_index(2, names, 1, never), 2);
  EXPECT_EQ(pick_index(12, names, 1, never), 2);
}

TEST(DisplaySwitchPickIndex, ByIdUsesTheCurrentList) {
  const auto named = [](const char *name) {
    return [name]() {
      return std::string {name};
    };
  };
  EXPECT_EQ(pick_index(BY_ID, {"1", "2", "3"}, 0, named("3")), 2);
  EXPECT_EQ(pick_index(BY_ID, {"3", "1"}, 1, named("3")), 0);  // the index changed
  EXPECT_EQ(pick_index(BY_ID, {"1", "2"}, 1, named("3")), 1);  // gone or not capturable: keep
  EXPECT_EQ(pick_index(BY_ID, {"", "2"}, 1, named("")), 1);  // no name never matches
}

TEST(DisplaySwitchState, Capturing) {
  set_capturing("1");
  EXPECT_EQ(get_capturing(), "1");
  set_capturing({});
  EXPECT_EQ(get_capturing(), "");
}
