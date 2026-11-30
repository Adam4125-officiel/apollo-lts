/**
 * @file src/builtin_vdisplay.cpp
 * @brief apollo-lts: user-editable settings of the built-in "Virtual Display" entry.
 */
// standard includes
#include <array>
#include <optional>

// local includes
#include "builtin_vdisplay.h"
#include "display_overrides.h"
#include "logging.h"

namespace builtin_vdisplay {
  using namespace std::literals;
  using json = nlohmann::json;

  namespace {
    constexpr auto DEFAULT_NAME = "Virtual Display";
    constexpr int MIN_SCALE_FACTOR = 20;  // limits of the web UI slider
    constexpr int MAX_SCALE_FACTOR = 200;

    constexpr std::array USER_KEYS {
      "name",
      "image-path",
      "display-overrides",
      "scale-factor",
      "gamepad",
      "terminate-on-pause",
      "allow-client-commands",
      "use-app-identity",
      "per-client-app-identity",
      "prep-cmd",
      "state-cmd",
      "exclude-global-prep-cmd",
      "exclude-global-state-cmd",
      "hidden",
    };

    void warn_invalid(const char *key) {
      BOOST_LOG(warning) << "Built-in Virtual Display entry: ignoring invalid value of ["sv << key << ']';
    }

    std::optional<bool> read_bool(const json &node, const char *key) {
      const auto it = node.find(key);
      if (it == node.end()) {
        return std::nullopt;
      }
      if (!it->is_boolean()) {
        warn_invalid(key);
        return std::nullopt;
      }
      return it->get<bool>();
    }

    std::optional<std::string> read_string(const json &node, const char *key) {
      const auto it = node.find(key);
      if (it == node.end()) {
        return std::nullopt;
      }
      if (!it->is_string()) {
        warn_invalid(key);
        return std::nullopt;
      }
      return it->get<std::string>();
    }

    std::optional<int> read_scale_factor(const json &node) {
      const auto it = node.find("scale-factor");
      if (it == node.end()) {
        return std::nullopt;
      }
      if (it->is_number_integer()) {
        const auto value = it->get<double>();
        if (value >= MIN_SCALE_FACTOR && value <= MAX_SCALE_FACTOR) {
          return static_cast<int>(value);
        }
      }
      warn_invalid("scale-factor");
      return std::nullopt;
    }

    std::optional<std::string> try_expand(const expand_t &expand, const std::string &value, const char *key) {
      try {
        return expand(value);
      } catch (const std::exception &) {
        warn_invalid(key);
        return std::nullopt;
      }
    }

    // A prep-cmd/state-cmd item is usable if it's an object whose present fields have the right types.
    bool is_valid_cmd(const json &item) {
      if (!item.is_object()) {
        return false;
      }
      for (const auto *key : {"do", "undo"}) {
        if (item.contains(key) && !item[key].is_string()) {
          return false;
        }
      }
      return !item.contains("elevated") || item["elevated"].is_boolean();
    }

    std::vector<proc::cmd_t> read_cmds(
      const json &node,
      const char *key,
      const char *exclude_global_key,
      const std::vector<config::prep_cmd_t> &global_cmds,
      const expand_t &expand
    ) {
      std::vector<proc::cmd_t> cmds;

      const auto add = [&](const std::string &do_cmd, const std::string &undo_cmd, bool elevated) {
        auto expanded_do = try_expand(expand, do_cmd, key);
        auto expanded_undo = try_expand(expand, undo_cmd, key);
        if (expanded_do && expanded_undo) {
          cmds.emplace_back(std::move(*expanded_do), std::move(*expanded_undo), std::move(elevated));
        }
      };

      // Unlike normal apps, the default is to exclude the global commands.
      if (!read_bool(node, exclude_global_key).value_or(true)) {
        for (const auto &cmd : global_cmds) {
          add(cmd.do_cmd, cmd.undo_cmd, cmd.elevated);
        }
      }

      const auto it = node.find(key);
      if (it == node.end()) {
        return cmds;
      }
      if (!it->is_array()) {
        warn_invalid(key);
        return cmds;
      }
      for (const auto &item : *it) {
        if (!is_valid_cmd(item)) {
          warn_invalid(key);
          continue;
        }
        add(item.value("do", ""), item.value("undo", ""), item.value("elevated", false));
      }
      return cmds;
    }

    json web_defaults() {
      return {
        {"uuid", VIRTUAL_DISPLAY_UUID},
        {"name", DEFAULT_NAME},
        {"image-path", ""},
        {"virtual-display", true},
        {"scale-factor", 100},
        {"gamepad", ""},
        {"terminate-on-pause", false},
        {"allow-client-commands", false},
        {"use-app-identity", false},
        {"per-client-app-identity", false},
        {"prep-cmd", json::array()},
        {"state-cmd", json::array()},
        {"exclude-global-prep-cmd", true},
        {"exclude-global-state-cmd", true},
        {"hidden", false},
      };
    }
  }  // namespace

  bool is_builtin_node(const json &node) {
    if (!node.is_object()) {
      return false;
    }
    const auto it = node.find("uuid");
    return it != node.end() && it->is_string() && it->get_ref<const std::string &>() == VIRTUAL_DISPLAY_UUID;
  }

  void apply_user_settings(
    proc::ctx_t &ctx,
    const json &stored,
    const expand_t &expand,
    const std::vector<config::prep_cmd_t> &global_prep_cmds,
    const std::vector<config::prep_cmd_t> &global_state_cmds
  ) {
    if (stored.is_object()) {
      if (const auto name = read_string(stored, "name")) {
        if (auto expanded = try_expand(expand, *name, "name"); expanded && !expanded->empty()) {
          ctx.name = std::move(*expanded);
        }
      }
      if (const auto image = read_string(stored, "image-path"); image && !image->empty()) {
        if (auto expanded = try_expand(expand, *image, "image-path"); expanded && !expanded->empty()) {
          ctx.image_path = std::move(*expanded);
        }
      }

      ctx.scale_factor = read_scale_factor(stored).value_or(ctx.scale_factor);
      ctx.gamepad = read_string(stored, "gamepad").value_or(ctx.gamepad);
      ctx.terminate_on_pause = read_bool(stored, "terminate-on-pause").value_or(ctx.terminate_on_pause);
      ctx.allow_client_commands = read_bool(stored, "allow-client-commands").value_or(ctx.allow_client_commands);
      ctx.use_app_identity = read_bool(stored, "use-app-identity").value_or(ctx.use_app_identity);
      ctx.per_client_app_identity = read_bool(stored, "per-client-app-identity").value_or(ctx.per_client_app_identity);
      ctx.hidden = read_bool(stored, "hidden").value_or(ctx.hidden);

      ctx.prep_cmds = read_cmds(stored, "prep-cmd", "exclude-global-prep-cmd", global_prep_cmds, expand);
      ctx.state_cmds = read_cmds(stored, "state-cmd", "exclude-global-state-cmd", global_state_cmds, expand);

      if (const auto it = stored.find("display-overrides"); it != stored.end()) {
        ctx.dd_overrides = display_overrides::parse_dd_overrides(*it, ctx.name);
      }
    }

    // Forced: the built-in entry is always a virtual display without any command.
    ctx.virtual_display = true;
    ctx.cmd.clear();
    ctx.working_dir.clear();
    ctx.output.clear();
    ctx.detached.clear();
  }

  json sanitize_for_save(const json &input) {
    json out {
      {"uuid", VIRTUAL_DISPLAY_UUID},
      {"virtual-display", true},
    };
    if (input.is_object()) {
      for (const auto *key : USER_KEYS) {
        if (input.contains(key)) {
          out[key] = input[key];
        }
      }
    }
    if (!out.contains("name") || !out["name"].is_string() || out["name"].get_ref<const std::string &>().empty()) {
      out["name"] = DEFAULT_NAME;
    }
    return out;
  }

  void decorate_for_web(json &apps_tree, bool driver_ok) {
    if (!apps_tree.is_object()) {
      return;
    }

    json apps = json::array();
    std::optional<json> stored;
    if (apps_tree.contains("apps") && apps_tree["apps"].is_array()) {
      for (const auto &app : apps_tree["apps"]) {
        if (!is_builtin_node(app)) {
          apps.push_back(app);
        } else if (!stored) {
          stored = app;  // proc::parse() also only uses the first one
        }
      }
    }

    if (stored || driver_ok) {
      json entry = web_defaults();
      if (stored) {
        for (const auto *key : USER_KEYS) {
          const auto it = stored->find(key);
          if (it == stored->end()) {
            continue;
          }
          if (key == "display-overrides"sv) {
            if (it->is_object()) {
              entry[key] = *it;
            }
          } else if (key == "scale-factor"sv) {
            entry[key] = read_scale_factor(*stored).value_or(100);
          } else if (key == "prep-cmd"sv || key == "state-cmd"sv) {
            if (it->is_array()) {
              for (const auto &item : *it) {
                if (is_valid_cmd(item)) {
                  entry[key].push_back(item);
                }
              }
            }
          } else if (it->type() == entry[key].type()) {
            entry[key] = *it;
          }
        }
        if (entry["name"].get_ref<const std::string &>().empty()) {
          entry["name"] = DEFAULT_NAME;
        }
      }
      entry["builtin"] = true;
      apps.push_back(std::move(entry));
    }

    apps_tree["apps"] = std::move(apps);
  }
}  // namespace builtin_vdisplay
