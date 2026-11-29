/**
 * @file src/display_overrides.cpp
 * @brief apollo-lts: per-app display device overrides (see docs/lts/FEATURE-per-app-display.md).
 */
// header include
#include "display_overrides.h"

// standard includes
#include <array>
#include <fstream>
#include <regex>
#include <sstream>
#include <utility>

// local includes
#include "logging.h"

using namespace std::literals;

namespace display_overrides {
  namespace {
    using dd_t = config::video_t::dd_t;

    // Same strings as sunshine.conf (see config.cpp dd::*_from_view), but strict: unknown values are rejected
    // instead of silently mapped to "disabled".
    constexpr std::array<std::pair<std::string_view, dd_t::config_option_e>, 5> config_options {{
      {"disabled"sv, dd_t::config_option_e::disabled},
      {"verify_only"sv, dd_t::config_option_e::verify_only},
      {"ensure_active"sv, dd_t::config_option_e::ensure_active},
      {"ensure_primary"sv, dd_t::config_option_e::ensure_primary},
      {"ensure_only_display"sv, dd_t::config_option_e::ensure_only_display},
    }};

    constexpr std::array<std::pair<std::string_view, dd_t::resolution_option_e>, 3> resolution_options {{
      {"disabled"sv, dd_t::resolution_option_e::disabled},
      {"auto"sv, dd_t::resolution_option_e::automatic},
      {"manual"sv, dd_t::resolution_option_e::manual},
    }};

    constexpr std::array<std::pair<std::string_view, dd_t::refresh_rate_option_e>, 3> refresh_rate_options {{
      {"disabled"sv, dd_t::refresh_rate_option_e::disabled},
      {"auto"sv, dd_t::refresh_rate_option_e::automatic},
      {"manual"sv, dd_t::refresh_rate_option_e::manual},
    }};

    constexpr std::array<std::pair<std::string_view, dd_t::hdr_option_e>, 2> hdr_options {{
      {"disabled"sv, dd_t::hdr_option_e::disabled},
      {"auto"sv, dd_t::hdr_option_e::automatic},
    }};

    template<class Table>
    std::optional<typename Table::value_type::second_type> from_string(const Table &table, std::string_view value) {
      for (const auto &[key, enum_value] : table) {
        if (key == value) {
          return enum_value;
        }
      }
      return std::nullopt;
    }

    template<class Table, class E>
    std::string_view to_view(const Table &table, E value) {
      for (const auto &[key, enum_value] : table) {
        if (enum_value == value) {
          return key;
        }
      }
      return "?"sv;
    }

    void warn(std::string_view app_name, std::string_view key, const nlohmann::json &value) {
      BOOST_LOG(warning) << "App ["sv << app_name << "]: ignoring invalid display-overrides value for \""sv << key
                         << "\": "sv << value.dump() << " (using the global setting)"sv;
    }

    /**
     * @brief Read an enum option. Missing key or empty string = not set.
     */
    template<class Table>
    std::optional<typename Table::value_type::second_type> read_option(const nlohmann::json &node, std::string_view key, const Table &table, std::string_view app_name) {
      const auto it = node.find(std::string {key});
      if (it == node.end() || it->is_null()) {
        return std::nullopt;
      }
      if (it->is_string()) {
        const auto &str = it->get_ref<const std::string &>();
        if (str.empty()) {
          return std::nullopt;
        }
        if (auto parsed = from_string(table, str)) {
          return parsed;
        }
      }
      warn(app_name, key, *it);
      return std::nullopt;
    }

    /**
     * @brief Read a boolean option. Only JSON booleans are accepted. Missing key or empty string = not set.
     */
    std::optional<bool> read_bool(const nlohmann::json &node, std::string_view key, std::string_view app_name) {
      const auto it = node.find(std::string {key});
      if (it == node.end() || it->is_null()) {
        return std::nullopt;
      }
      if (it->is_boolean()) {
        return it->get<bool>();
      }
      if (it->is_string() && it->get_ref<const std::string &>().empty()) {
        return std::nullopt;
      }
      warn(app_name, key, *it);
      return std::nullopt;
    }

    std::optional<std::string> read_manual_resolution(const nlohmann::json &node, std::string_view app_name) {
      static const std::regex resolution_regex {R"(^\s*\d+x\d+\s*$)"};
      constexpr auto key = "manual-resolution"sv;
      const auto it = node.find(std::string {key});
      if (it == node.end() || it->is_null()) {
        return std::nullopt;
      }
      if (it->is_string()) {
        const auto &str = it->get_ref<const std::string &>();
        if (str.empty()) {
          return std::nullopt;
        }
        if (std::regex_match(str, resolution_regex)) {
          return str;
        }
      }
      warn(app_name, key, *it);
      return std::nullopt;
    }

    std::optional<std::string> read_manual_refresh_rate(const nlohmann::json &node, std::string_view app_name) {
      static const std::regex refresh_rate_regex {R"(^\s*\d+(\.\d+)?\s*$)"};
      constexpr auto key = "manual-refresh-rate"sv;
      const auto it = node.find(std::string {key});
      if (it == node.end() || it->is_null()) {
        return std::nullopt;
      }

      std::string str;
      if (it->is_string()) {
        str = it->get<std::string>();
        if (str.empty()) {
          return std::nullopt;
        }
      } else if (it->is_number_unsigned() || it->is_number_integer() || it->is_number_float()) {
        str = it->dump();  // e.g. 120 -> "120", 119.88 -> "119.88"
      }

      if (!str.empty() && std::regex_match(str, refresh_rate_regex)) {
        return str;
      }
      warn(app_name, key, *it);
      return std::nullopt;
    }
  }  // namespace

  bool dd_overrides_t::any() const {
    return configuration_option || resolution_option || manual_resolution || refresh_rate_option || manual_refresh_rate || hdr_option;
  }

  dd_overrides_t parse_dd_overrides(const nlohmann::json &node, std::string_view app_name) {
    dd_overrides_t result;
    if (node.is_null()) {
      return result;
    }
    if (!node.is_object()) {
      BOOST_LOG(warning) << "App ["sv << app_name << "]: \"display-overrides\" must be an object, ignoring it: "sv << node.dump();
      return result;
    }

    try {
      result.configuration_option = read_option(node, "configuration-option"sv, config_options, app_name);
      result.resolution_option = read_option(node, "resolution-option"sv, resolution_options, app_name);
      result.manual_resolution = read_manual_resolution(node, app_name);
      result.refresh_rate_option = read_option(node, "refresh-rate-option"sv, refresh_rate_options, app_name);
      result.manual_refresh_rate = read_manual_refresh_rate(node, app_name);
      result.hdr_option = read_option(node, "hdr-option"sv, hdr_options, app_name);
      result.revert_on_disconnect = read_bool(node, "revert-on-disconnect"sv, app_name);

      static constexpr std::array known_keys {
        "configuration-option"sv,
        "resolution-option"sv,
        "manual-resolution"sv,
        "refresh-rate-option"sv,
        "manual-refresh-rate"sv,
        "hdr-option"sv,
        "revert-on-disconnect"sv,
      };
      for (const auto &item : node.items()) {
        bool known = false;
        for (const auto &k : known_keys) {
          known = known || item.key() == k;
        }
        if (!known) {
          BOOST_LOG(warning) << "App ["sv << app_name << "]: unknown display-overrides key \""sv << item.key() << "\" ignored"sv;
        }
      }
    } catch (const std::exception &e) {
      // Should not happen, but never fail app loading because of overrides.
      BOOST_LOG(warning) << "App ["sv << app_name << "]: failed to parse display-overrides, ignoring them: "sv << e.what();
      return {};
    }

    return result;
  }

  config::video_t apply_dd_overrides(config::video_t base, const dd_overrides_t &overrides) {
    if (overrides.configuration_option) {
      base.dd.configuration_option = *overrides.configuration_option;
    }
    if (overrides.resolution_option) {
      base.dd.resolution_option = *overrides.resolution_option;
    }
    if (overrides.manual_resolution) {
      base.dd.manual_resolution = *overrides.manual_resolution;
    }
    if (overrides.refresh_rate_option) {
      base.dd.refresh_rate_option = *overrides.refresh_rate_option;
    }
    if (overrides.manual_refresh_rate) {
      base.dd.manual_refresh_rate = *overrides.manual_refresh_rate;
    }
    if (overrides.hdr_option) {
      base.dd.hdr_option = *overrides.hdr_option;
    }
    if (overrides.revert_on_disconnect) {
      base.dd.config_revert_on_disconnect = *overrides.revert_on_disconnect;
    }
    return base;
  }

  bool deactivates_other_displays(const config::video_t &video) {
    return video.dd.configuration_option == dd_t::config_option_e::ensure_only_display;
  }

  bool apps_enable_display_config(const nlohmann::json &apps_tree) {
    try {
      if (!apps_tree.is_object() || !apps_tree.contains("apps") || !apps_tree["apps"].is_array()) {
        return false;
      }
      for (const auto &app : apps_tree["apps"]) {
        if (!app.is_object() || !app.contains("display-overrides")) {
          continue;
        }
        const auto &node = app["display-overrides"];
        if (!node.is_object() || !node.contains("configuration-option") || !node["configuration-option"].is_string()) {
          continue;
        }
        const auto option = from_string(config_options, node["configuration-option"].get<std::string>());
        if (option && *option != dd_t::config_option_e::disabled) {
          return true;
        }
      }
    } catch (const std::exception &) {
      // Fall through: treat as "no overrides".
    }
    return false;
  }

  bool apps_file_enables_display_config(const std::filesystem::path &file_apps) {
    try {
      std::ifstream in {file_apps};
      if (!in) {
        return false;
      }
      const auto tree = nlohmann::json::parse(in, nullptr, false);
      return !tree.is_discarded() && apps_enable_display_config(tree);
    } catch (const std::exception &) {
      return false;
    }
  }

  std::string to_string(const config::video_t &video) {
    std::ostringstream ss;
    ss << "configuration=" << to_view(config_options, video.dd.configuration_option)
       << ", resolution=" << to_view(resolution_options, video.dd.resolution_option);
    if (video.dd.resolution_option == dd_t::resolution_option_e::manual) {
      ss << " (" << video.dd.manual_resolution << ")";
    }
    ss << ", refresh_rate=" << to_view(refresh_rate_options, video.dd.refresh_rate_option);
    if (video.dd.refresh_rate_option == dd_t::refresh_rate_option_e::manual) {
      ss << " (" << video.dd.manual_refresh_rate << ")";
    }
    ss << ", hdr=" << to_view(hdr_options, video.dd.hdr_option);
    return ss.str();
  }
}  // namespace display_overrides
