/**
 * @file tests/unit/test_builtin_vdisplay.cpp
 * @brief apollo-lts: test src/builtin_vdisplay.*.
 */
#include "../tests_common.h"

#include <src/builtin_vdisplay.h>

namespace {
  using json = nlohmann::json;
  using builtin_vdisplay::apply_user_settings;
  using builtin_vdisplay::decorate_for_web;
  using builtin_vdisplay::is_builtin_node;
  using builtin_vdisplay::sanitize_for_save;

  // Mirrors the entry synthesized by proc::parse()
  proc::ctx_t make_ctx() {
    proc::ctx_t ctx {};
    ctx.uuid = VIRTUAL_DISPLAY_UUID;
    ctx.name = "Virtual Display";
    ctx.image_path = "virtual_desktop.png";
    ctx.virtual_display = true;
    ctx.scale_factor = 100;
    ctx.use_app_identity = false;
    ctx.per_client_app_identity = false;
    ctx.allow_client_commands = false;
    ctx.terminate_on_pause = false;
    ctx.elevated = false;
    ctx.auto_detach = true;
    ctx.wait_all = false;
    ctx.exit_timeout = std::chrono::seconds {5};
    return ctx;
  }

  std::string no_expand(const std::string &value) {
    return value;
  }

  std::vector<config::prep_cmd_t> make_global_cmds() {
    std::vector<config::prep_cmd_t> cmds;
    cmds.emplace_back(std::string {"global-do"}, std::string {"global-undo"}, false);
    return cmds;
  }

  proc::ctx_t merged(const json &stored) {
    auto ctx = make_ctx();
    apply_user_settings(ctx, stored, no_expand, make_global_cmds(), make_global_cmds());
    return ctx;
  }

  void expect_defaults(const proc::ctx_t &ctx) {
    EXPECT_EQ(ctx.uuid, VIRTUAL_DISPLAY_UUID);
    EXPECT_EQ(ctx.name, "Virtual Display");
    EXPECT_EQ(ctx.image_path, "virtual_desktop.png");
    EXPECT_EQ(ctx.scale_factor, 100);
    EXPECT_EQ(ctx.gamepad, "");
    EXPECT_FALSE(ctx.terminate_on_pause);
    EXPECT_FALSE(ctx.allow_client_commands);
    EXPECT_FALSE(ctx.use_app_identity);
    EXPECT_FALSE(ctx.per_client_app_identity);
    EXPECT_FALSE(ctx.hidden);
    EXPECT_TRUE(ctx.prep_cmds.empty());
    EXPECT_TRUE(ctx.state_cmds.empty());
    EXPECT_FALSE(ctx.dd_overrides.any());
    EXPECT_TRUE(ctx.virtual_display);
    EXPECT_TRUE(ctx.cmd.empty());
  }
}  // namespace

TEST(BuiltinVDisplayNode, MatchesOnlyTheBuiltinUuid) {
  EXPECT_TRUE(is_builtin_node(json {{"uuid", VIRTUAL_DISPLAY_UUID}}));
  EXPECT_FALSE(is_builtin_node(json {{"uuid", REMOTE_INPUT_UUID}}));
  EXPECT_FALSE(is_builtin_node(json {{"uuid", 42}}));
  EXPECT_FALSE(is_builtin_node(json {{"name", "Virtual Display"}}));
  EXPECT_FALSE(is_builtin_node(json::array()));
  EXPECT_FALSE(is_builtin_node(json {}));
}

TEST(BuiltinVDisplayMerge, StoredEntryWithoutSettingsKeepsDefaults) {
  // Also: a stored entry must not start running the global commands by itself
  expect_defaults(merged(json {{"uuid", VIRTUAL_DISPLAY_UUID}}));
}

TEST(BuiltinVDisplayMerge, PartialSettingsOnlyChangeTheirFields) {
  const auto ctx = merged(json {
    {"name", "My Display"},
    {"display-overrides", {{"configuration-option", "ensure_only_display"}, {"revert-on-disconnect", false}}},
  });
  EXPECT_EQ(ctx.name, "My Display");
  EXPECT_EQ(ctx.image_path, "virtual_desktop.png");
  EXPECT_EQ(ctx.scale_factor, 100);
  EXPECT_FALSE(ctx.hidden);
  EXPECT_TRUE(ctx.dd_overrides.any());
  EXPECT_EQ(ctx.dd_overrides.revert_on_disconnect, std::optional<bool> {false});
}

TEST(BuiltinVDisplayMerge, AllUserFields) {
  const auto ctx = merged(json {
    {"name", "N"},
    {"image-path", "image.png"},
    {"scale-factor", 150},
    {"gamepad", "ds4"},
    {"terminate-on-pause", true},
    {"allow-client-commands", true},
    {"use-app-identity", true},
    {"per-client-app-identity", true},
    {"hidden", true},
    {"prep-cmd", {{{"do", "a"}, {"undo", "b"}, {"elevated", true}}}},
    {"state-cmd", {{{"do", "c"}}}},
  });
  EXPECT_EQ(ctx.name, "N");
  EXPECT_EQ(ctx.image_path, "image.png");
  EXPECT_EQ(ctx.scale_factor, 150);
  EXPECT_EQ(ctx.gamepad, "ds4");
  EXPECT_TRUE(ctx.terminate_on_pause);
  EXPECT_TRUE(ctx.allow_client_commands);
  EXPECT_TRUE(ctx.use_app_identity);
  EXPECT_TRUE(ctx.per_client_app_identity);
  EXPECT_TRUE(ctx.hidden);
  ASSERT_EQ(ctx.prep_cmds.size(), 1u);
  EXPECT_EQ(ctx.prep_cmds[0].do_cmd, "a");
  EXPECT_EQ(ctx.prep_cmds[0].undo_cmd, "b");
  EXPECT_TRUE(ctx.prep_cmds[0].elevated);
  ASSERT_EQ(ctx.state_cmds.size(), 1u);
  EXPECT_EQ(ctx.state_cmds[0].do_cmd, "c");
}

TEST(BuiltinVDisplayMerge, GlobalCommandsOnlyOnRequestAndFirst) {
  const auto ctx = merged(json {
    {"exclude-global-prep-cmd", false},
    {"prep-cmd", {{{"do", "own"}}}},
  });
  ASSERT_EQ(ctx.prep_cmds.size(), 2u);
  EXPECT_EQ(ctx.prep_cmds[0].do_cmd, "global-do");
  EXPECT_EQ(ctx.prep_cmds[1].do_cmd, "own");
  EXPECT_TRUE(ctx.state_cmds.empty());
}

TEST(BuiltinVDisplayMerge, InvalidValuesAreIgnored) {
  expect_defaults(merged(json {
    {"name", 5},
    {"image-path", false},
    {"scale-factor", "150"},
    {"gamepad", json::array()},
    {"terminate-on-pause", "true"},
    {"allow-client-commands", 1},
    {"use-app-identity", nullptr},
    {"per-client-app-identity", "yes"},
    {"hidden", "true"},
    {"prep-cmd", "calc"},
    {"state-cmd", {1, {{"do", 2}}, {{"do", "x"}, {"elevated", "no"}}}},
    {"exclude-global-prep-cmd", "false"},
    {"display-overrides", "ensure_only_display"},
  }));
  expect_defaults(merged(json {{"name", ""}, {"image-path", ""}, {"scale-factor", 19}}));
  expect_defaults(merged(json {{"scale-factor", 201}}));
  expect_defaults(merged(json {{"scale-factor", 18446744073709551615ull}}));
  expect_defaults(merged(json::array()));
  expect_defaults(merged(json("text")));
}

TEST(BuiltinVDisplayMerge, FailedVariableExpansionKeepsDefaults) {
  auto ctx = make_ctx();
  const auto throwing = [](const std::string &) -> std::string {
    throw std::out_of_range("Missing closing bracket");
  };
  EXPECT_NO_THROW(apply_user_settings(
    ctx,
    json {{"name", "$(X"}, {"image-path", "$(X"}, {"prep-cmd", {{{"do", "$(X"}}}}},
    throwing,
    {},
    {}
  ));
  expect_defaults(ctx);
}

TEST(BuiltinVDisplayMerge, ForcedFieldsCannotBeOverridden) {
  auto ctx = make_ctx();
  // Even if the synthesized entry already had them set
  ctx.cmd = "x";
  ctx.working_dir = "x";
  ctx.output = "x";
  ctx.detached = {"x"};
  apply_user_settings(
    ctx,
    json {
      {"uuid", "other"},
      {"virtual-display", false},
      {"cmd", "calc"},
      {"working-dir", "dir"},
      {"output", "log"},
      {"detached", {"calc"}},
      {"elevated", true},
      {"auto-detach", false},
      {"wait-all", true},
      {"exit-timeout", 100},
    },
    no_expand,
    {},
    {}
  );
  expect_defaults(ctx);
  EXPECT_TRUE(ctx.working_dir.empty());
  EXPECT_TRUE(ctx.output.empty());
  EXPECT_TRUE(ctx.detached.empty());
  EXPECT_FALSE(ctx.elevated);
  EXPECT_TRUE(ctx.auto_detach);
  EXPECT_FALSE(ctx.wait_all);
  EXPECT_EQ(ctx.exit_timeout, std::chrono::seconds {5});
}

TEST(BuiltinVDisplaySave, KeepsOnlyUserKeys) {
  const auto out = sanitize_for_save(json {
    {"uuid", VIRTUAL_DISPLAY_UUID},
    {"name", "N"},
    {"hidden", true},
    {"cmd", "calc"},
    {"detached", {"calc"}},
    {"working-dir", "dir"},
    {"elevated", true},
    {"virtual-display", false},
    {"builtin", true},
  });
  EXPECT_EQ(out, (json {{"uuid", VIRTUAL_DISPLAY_UUID}, {"name", "N"}, {"hidden", true}, {"virtual-display", true}}));
}

TEST(BuiltinVDisplaySave, AlwaysLoadableByOlderBuilds) {
  for (const auto &input : {json::object(), json {{"name", ""}}, json {{"name", 3}}}) {
    const auto out = sanitize_for_save(input);
    EXPECT_EQ(out["name"], "Virtual Display");
    EXPECT_EQ(out["virtual-display"], true);
    EXPECT_EQ(out["uuid"], VIRTUAL_DISPLAY_UUID);
  }
}

TEST(BuiltinVDisplayWeb, AddsDefaultsLastWhenDriverIsOk) {
  json tree {{"apps", {{{"uuid", "a"}, {"name", "A"}}}}};
  decorate_for_web(tree, true);
  ASSERT_EQ(tree["apps"].size(), 2u);
  const auto &entry = tree["apps"][1];
  EXPECT_EQ(entry["uuid"], VIRTUAL_DISPLAY_UUID);
  EXPECT_EQ(entry["builtin"], true);
  EXPECT_EQ(entry["hidden"], false);
  EXPECT_EQ(entry["allow-client-commands"], false);
  EXPECT_EQ(entry["exclude-global-prep-cmd"], true);
}

TEST(BuiltinVDisplayWeb, AbsentAndNoDriverAddsNothing) {
  json tree {{"apps", {{{"uuid", "a"}}}}};
  decorate_for_web(tree, false);
  EXPECT_EQ(tree["apps"], (json::array({{{"uuid", "a"}}})));
}

TEST(BuiltinVDisplayWeb, StoredEntryMovesLastWithoutDuplicates) {
  json tree {{"apps", {
    {{"uuid", VIRTUAL_DISPLAY_UUID}, {"name", "First"}, {"hidden", true}, {"scale-factor", "x"}, {"prep-cmd", "x"}},
    {{"uuid", "a"}},
    {{"uuid", VIRTUAL_DISPLAY_UUID}, {"name", "Second"}},
  }}};
  decorate_for_web(tree, false);
  ASSERT_EQ(tree["apps"].size(), 2u);
  EXPECT_EQ(tree["apps"][0]["uuid"], "a");
  EXPECT_EQ(tree["apps"][1]["name"], "First");
  EXPECT_EQ(tree["apps"][1]["hidden"], true);
  EXPECT_EQ(tree["apps"][1]["scale-factor"], 100);
  EXPECT_EQ(tree["apps"][1]["prep-cmd"], json::array());
}

TEST(BuiltinVDisplayWeb, SavingTheListedDefaultsChangesNothing) {
  json tree {{"apps", json::array()}};
  decorate_for_web(tree, true);
  expect_defaults(merged(sanitize_for_save(tree["apps"][0])));
}
