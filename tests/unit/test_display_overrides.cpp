/**
 * @file tests/unit/test_display_overrides.cpp
 * @brief apollo-lts: test src/display_overrides.*.
 */
#include "../tests_common.h"

#include <src/config.h>
#include <src/display_overrides.h>

namespace {
  using config_option_e = config::video_t::dd_t::config_option_e;
  using resolution_option_e = config::video_t::dd_t::resolution_option_e;
  using refresh_rate_option_e = config::video_t::dd_t::refresh_rate_option_e;
  using hdr_option_e = config::video_t::dd_t::hdr_option_e;
  using display_overrides::apply_dd_overrides;
  using display_overrides::dd_overrides_t;
  using display_overrides::parse_dd_overrides;
  using json = nlohmann::json;

  config::video_t make_base() {
    config::video_t base {};
    base.output_name = "{some-device-id}";
    base.dd.configuration_option = config_option_e::disabled;
    base.dd.resolution_option = resolution_option_e::disabled;
    base.dd.manual_resolution = "1920x1080";
    base.dd.refresh_rate_option = refresh_rate_option_e::disabled;
    base.dd.manual_refresh_rate = "60";
    base.dd.hdr_option = hdr_option_e::disabled;
    base.dd.config_revert_delay = std::chrono::milliseconds {3000};
    base.dd.config_revert_on_disconnect = true;
    base.dd.wa.hdr_toggle_delay = std::chrono::milliseconds {500};
    return base;
  }

  void expect_same_dd(const config::video_t &a, const config::video_t &b) {
    EXPECT_EQ(a.output_name, b.output_name);
    EXPECT_EQ(a.dd.configuration_option, b.dd.configuration_option);
    EXPECT_EQ(a.dd.resolution_option, b.dd.resolution_option);
    EXPECT_EQ(a.dd.manual_resolution, b.dd.manual_resolution);
    EXPECT_EQ(a.dd.refresh_rate_option, b.dd.refresh_rate_option);
    EXPECT_EQ(a.dd.manual_refresh_rate, b.dd.manual_refresh_rate);
    EXPECT_EQ(a.dd.hdr_option, b.dd.hdr_option);
    EXPECT_EQ(a.dd.config_revert_delay, b.dd.config_revert_delay);
    EXPECT_EQ(a.dd.config_revert_on_disconnect, b.dd.config_revert_on_disconnect);
    EXPECT_EQ(a.dd.wa.hdr_toggle_delay, b.dd.wa.hdr_toggle_delay);
  }
}  // namespace

TEST(DisplayOverridesParse, AbsentOrNullGivesNoOverrides) {
  EXPECT_FALSE(parse_dd_overrides(json {}, "app").any());  // null
  EXPECT_FALSE(parse_dd_overrides(json::object(), "app").any());
}

TEST(DisplayOverridesParse, NonObjectIsIgnored) {
  EXPECT_FALSE(parse_dd_overrides(json::array({1, 2}), "app").any());
  EXPECT_FALSE(parse_dd_overrides(json("ensure_only_display"), "app").any());
  EXPECT_FALSE(parse_dd_overrides(json(42), "app").any());
}

TEST(DisplayOverridesParse, AllValidKeys) {
  const auto node = json::parse(R"({
    "configuration-option": "ensure_only_display",
    "resolution-option": "manual",
    "manual-resolution": "2560x1440",
    "refresh-rate-option": "manual",
    "manual-refresh-rate": "119.88",
    "hdr-option": "auto"
  })");
  const auto o = parse_dd_overrides(node, "app");
  ASSERT_TRUE(o.configuration_option);
  EXPECT_EQ(*o.configuration_option, config_option_e::ensure_only_display);
  ASSERT_TRUE(o.resolution_option);
  EXPECT_EQ(*o.resolution_option, resolution_option_e::manual);
  EXPECT_EQ(o.manual_resolution, std::optional<std::string> {"2560x1440"});
  ASSERT_TRUE(o.refresh_rate_option);
  EXPECT_EQ(*o.refresh_rate_option, refresh_rate_option_e::manual);
  EXPECT_EQ(o.manual_refresh_rate, std::optional<std::string> {"119.88"});
  ASSERT_TRUE(o.hdr_option);
  EXPECT_EQ(*o.hdr_option, hdr_option_e::automatic);
}

TEST(DisplayOverridesParse, EveryEnumString) {
  const std::vector<std::pair<std::string, config_option_e>> configs {
    {"disabled", config_option_e::disabled},
    {"verify_only", config_option_e::verify_only},
    {"ensure_active", config_option_e::ensure_active},
    {"ensure_primary", config_option_e::ensure_primary},
    {"ensure_only_display", config_option_e::ensure_only_display},
  };
  for (const auto &[str, value] : configs) {
    const auto o = parse_dd_overrides(json {{"configuration-option", str}}, "app");
    ASSERT_TRUE(o.configuration_option) << str;
    EXPECT_EQ(*o.configuration_option, value) << str;
  }

  EXPECT_EQ(*parse_dd_overrides(json {{"resolution-option", "disabled"}}, "app").resolution_option, resolution_option_e::disabled);
  EXPECT_EQ(*parse_dd_overrides(json {{"resolution-option", "auto"}}, "app").resolution_option, resolution_option_e::automatic);
  EXPECT_EQ(*parse_dd_overrides(json {{"refresh-rate-option", "disabled"}}, "app").refresh_rate_option, refresh_rate_option_e::disabled);
  EXPECT_EQ(*parse_dd_overrides(json {{"refresh-rate-option", "auto"}}, "app").refresh_rate_option, refresh_rate_option_e::automatic);
  EXPECT_EQ(*parse_dd_overrides(json {{"hdr-option", "disabled"}}, "app").hdr_option, hdr_option_e::disabled);
}

TEST(DisplayOverridesParse, PartialOverrides) {
  const auto o = parse_dd_overrides(json {{"configuration-option", "ensure_only_display"}}, "app");
  EXPECT_TRUE(o.any());
  EXPECT_TRUE(o.configuration_option);
  EXPECT_FALSE(o.resolution_option);
  EXPECT_FALSE(o.manual_resolution);
  EXPECT_FALSE(o.refresh_rate_option);
  EXPECT_FALSE(o.manual_refresh_rate);
  EXPECT_FALSE(o.hdr_option);
}

TEST(DisplayOverridesParse, InvalidValuesAreIgnoredIndividually) {
  const auto node = json::parse(R"({
    "configuration-option": "turn_everything_off",
    "resolution-option": "Auto",
    "manual-resolution": "2560*1440",
    "refresh-rate-option": 5,
    "manual-refresh-rate": "-60",
    "hdr-option": true,
    "unknown-key": "x"
  })");
  EXPECT_FALSE(parse_dd_overrides(node, "app").any());

  // One invalid key does not drop the valid ones.
  const auto mixed = parse_dd_overrides(json {{"configuration-option", "bogus"}, {"hdr-option", "auto"}}, "app");
  EXPECT_FALSE(mixed.configuration_option);
  ASSERT_TRUE(mixed.hdr_option);
  EXPECT_EQ(*mixed.hdr_option, hdr_option_e::automatic);
}

TEST(DisplayOverridesParse, EmptyStringsMeanUseGlobal) {
  const auto node = json::parse(R"({
    "configuration-option": "", "resolution-option": "", "manual-resolution": "",
    "refresh-rate-option": "", "manual-refresh-rate": "", "hdr-option": ""
  })");
  EXPECT_FALSE(parse_dd_overrides(node, "app").any());
}

TEST(DisplayOverridesParse, ManualRefreshRateAcceptsNumbers) {
  EXPECT_EQ(parse_dd_overrides(json {{"manual-refresh-rate", 120}}, "app").manual_refresh_rate, std::optional<std::string> {"120"});
  EXPECT_EQ(parse_dd_overrides(json {{"manual-refresh-rate", 59.94}}, "app").manual_refresh_rate, std::optional<std::string> {"59.94"});
  EXPECT_FALSE(parse_dd_overrides(json {{"manual-refresh-rate", -1}}, "app").manual_refresh_rate);
  EXPECT_FALSE(parse_dd_overrides(json {{"manual-refresh-rate", "abc"}}, "app").manual_refresh_rate);
}

TEST(DisplayOverridesParse, RevertOnDisconnectAcceptsBooleans) {
  EXPECT_EQ(parse_dd_overrides(json {{"revert-on-disconnect", true}}, "app").revert_on_disconnect, std::optional<bool> {true});
  EXPECT_EQ(parse_dd_overrides(json {{"revert-on-disconnect", false}}, "app").revert_on_disconnect, std::optional<bool> {false});
}

TEST(DisplayOverridesParse, RevertOnDisconnectUnsetOrInvalidMeansGlobal) {
  EXPECT_FALSE(parse_dd_overrides(json::object(), "app").revert_on_disconnect);
  for (const auto &value : {json(nullptr), json(""), json("true"), json("false"), json("enabled"), json(1), json(0), json::object()}) {
    const auto o = parse_dd_overrides(json {{"revert-on-disconnect", value}, {"hdr-option", "auto"}}, "app");
    EXPECT_FALSE(o.revert_on_disconnect) << value.dump();
    EXPECT_TRUE(o.hdr_option) << value.dump();  // other keys are still read
  }
}

TEST(DisplayOverridesApply, RevertOnDisconnectOverridesGlobalBothWays) {
  for (const bool global : {false, true}) {
    auto base = make_base();
    base.dd.config_revert_on_disconnect = global;
    expect_same_dd(apply_dd_overrides(base, dd_overrides_t {}), base);

    for (const bool value : {false, true}) {
      const auto o = parse_dd_overrides(json {{"revert-on-disconnect", value}}, "app");
      auto expected = base;
      expected.dd.config_revert_on_disconnect = value;
      expect_same_dd(apply_dd_overrides(base, o), expected);
    }
  }
}

TEST(DisplayOverridesApply, RevertOnDisconnectIsNotADisplayOption) {
  const auto o = parse_dd_overrides(json {{"revert-on-disconnect", true}}, "app");
  EXPECT_FALSE(o.any());
  EXPECT_FALSE(display_overrides::apps_enable_display_config(
    json::parse(R"({"apps": [{"name": "A", "display-overrides": {"revert-on-disconnect": true}}]})")
  ));
}

TEST(DisplayOverridesApply, NoOverridesIsNoOp) {
  const auto base = make_base();
  expect_same_dd(apply_dd_overrides(base, dd_overrides_t {}), base);
}

TEST(DisplayOverridesApply, EachFieldIndividually) {
  const auto base = make_base();
  {
    dd_overrides_t o;
    o.configuration_option = config_option_e::ensure_only_display;
    auto expected = base;
    expected.dd.configuration_option = config_option_e::ensure_only_display;
    expect_same_dd(apply_dd_overrides(base, o), expected);
  }
  {
    dd_overrides_t o;
    o.resolution_option = resolution_option_e::automatic;
    auto expected = base;
    expected.dd.resolution_option = resolution_option_e::automatic;
    expect_same_dd(apply_dd_overrides(base, o), expected);
  }
  {
    dd_overrides_t o;
    o.manual_resolution = "2560x1440";
    auto expected = base;
    expected.dd.manual_resolution = "2560x1440";
    expect_same_dd(apply_dd_overrides(base, o), expected);
  }
  {
    dd_overrides_t o;
    o.refresh_rate_option = refresh_rate_option_e::manual;
    auto expected = base;
    expected.dd.refresh_rate_option = refresh_rate_option_e::manual;
    expect_same_dd(apply_dd_overrides(base, o), expected);
  }
  {
    dd_overrides_t o;
    o.manual_refresh_rate = "144";
    auto expected = base;
    expected.dd.manual_refresh_rate = "144";
    expect_same_dd(apply_dd_overrides(base, o), expected);
  }
  {
    dd_overrides_t o;
    o.hdr_option = hdr_option_e::automatic;
    auto expected = base;
    expected.dd.hdr_option = hdr_option_e::automatic;
    expect_same_dd(apply_dd_overrides(base, o), expected);
  }
}

TEST(DisplayOverridesApply, OverrideCanDisableAGlobalOption) {
  auto base = make_base();
  base.dd.configuration_option = config_option_e::ensure_only_display;
  base.dd.resolution_option = resolution_option_e::automatic;
  const auto o = parse_dd_overrides(json {{"configuration-option", "disabled"}, {"resolution-option", "disabled"}}, "Desktop");
  const auto effective = apply_dd_overrides(base, o);
  EXPECT_EQ(effective.dd.configuration_option, config_option_e::disabled);
  EXPECT_EQ(effective.dd.resolution_option, resolution_option_e::disabled);
  EXPECT_EQ(effective.dd.refresh_rate_option, base.dd.refresh_rate_option);
}

TEST(DisplayOverridesHelpers, DeactivatesOtherDisplays) {
  auto v = make_base();
  for (auto opt : {config_option_e::disabled, config_option_e::verify_only, config_option_e::ensure_active, config_option_e::ensure_primary}) {
    v.dd.configuration_option = opt;
    EXPECT_FALSE(display_overrides::deactivates_other_displays(v));
  }
  v.dd.configuration_option = config_option_e::ensure_only_display;
  EXPECT_TRUE(display_overrides::deactivates_other_displays(v));
}

TEST(DisplayOverridesHelpers, AppsEnableDisplayConfig) {
  using display_overrides::apps_enable_display_config;
  EXPECT_FALSE(apps_enable_display_config(json {}));
  EXPECT_FALSE(apps_enable_display_config(json::parse(R"({"apps": [{"name": "Desktop"}]})")));
  EXPECT_FALSE(apps_enable_display_config(json::parse(R"({"apps": [{"name": "A", "display-overrides": {"configuration-option": "disabled"}}]})")));
  EXPECT_FALSE(apps_enable_display_config(json::parse(R"({"apps": [{"name": "A", "display-overrides": {"configuration-option": "bogus"}}]})")));
  EXPECT_FALSE(apps_enable_display_config(json::parse(R"({"apps": [{"name": "A", "display-overrides": {"hdr-option": "auto"}}]})")));
  EXPECT_TRUE(apps_enable_display_config(json::parse(R"({"apps": [{"name": "Desktop"}, {"name": "VD", "display-overrides": {"configuration-option": "ensure_only_display"}}]})")));
  EXPECT_FALSE(display_overrides::apps_file_enables_display_config("this/file/does/not/exist.json"));
}

TEST(DisplayOverridesHelpers, ToString) {
  auto v = make_base();
  v.dd.configuration_option = config_option_e::ensure_only_display;
  v.dd.resolution_option = resolution_option_e::manual;
  EXPECT_EQ(display_overrides::to_string(v), "configuration=ensure_only_display, resolution=manual (1920x1080), refresh_rate=disabled, hdr=disabled");
}
