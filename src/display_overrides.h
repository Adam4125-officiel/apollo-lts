/**
 * @file src/display_overrides.h
 * @brief apollo-lts: per-app display device overrides (see docs/lts/FEATURE-per-app-display.md).
 */
#pragma once

// standard includes
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

// lib includes
#include <nlohmann/json.hpp>

// local includes
#include "config.h"

namespace display_overrides {
  /**
   * @brief Optional per-app values for the display device options. An empty optional means "use global".
   */
  struct dd_overrides_t {
    std::optional<config::video_t::dd_t::config_option_e> configuration_option;
    std::optional<config::video_t::dd_t::resolution_option_e> resolution_option;
    std::optional<std::string> manual_resolution;
    std::optional<config::video_t::dd_t::refresh_rate_option_e> refresh_rate_option;
    std::optional<std::string> manual_refresh_rate;
    std::optional<config::video_t::dd_t::hdr_option_e> hdr_option;
    std::optional<bool> revert_on_disconnect;

    /**
     * @brief True if at least one display device option is overridden.
     *
     * `revert_on_disconnect` is deliberately not counted: it only decides when to revert, and must not change
     * how a session is applied (see the kept-persistence path in process.cpp).
     */
    [[nodiscard]] bool any() const;

    bool operator==(const dd_overrides_t &) const = default;
  };

  /**
   * @brief Parse the `display-overrides` object of an app.
   *
   * Invalid values (or a non-object node) are logged as warnings naming the app and key, and ignored.
   * Empty strings mean "use global". A null node means no overrides. Never throws.
   *
   * @param node The value of `display-overrides` (may be null).
   * @param app_name App name, used in warnings.
   */
  [[nodiscard]] dd_overrides_t parse_dd_overrides(const nlohmann::json &node, std::string_view app_name);

  /**
   * @brief Return a copy of `base` with the set overrides applied. Pure function.
   */
  [[nodiscard]] config::video_t apply_dd_overrides(config::video_t base, const dd_overrides_t &overrides);

  /**
   * @brief True if the configuration option turns off the other displays (`ensure_only_display`).
   */
  [[nodiscard]] bool deactivates_other_displays(const config::video_t &video);

  /**
   * @brief True if any app in the given apps.json object overrides `configuration-option` with a valid
   *        value other than `disabled`. Never throws.
   */
  [[nodiscard]] bool apps_enable_display_config(const nlohmann::json &apps_tree);

  /**
   * @brief Same as `apps_enable_display_config`, reading the apps file from disk. Missing or invalid file = false.
   */
  [[nodiscard]] bool apps_file_enables_display_config(const std::filesystem::path &file_apps);

  /**
   * @brief Short human-readable summary of the display device options, for logging.
   */
  [[nodiscard]] std::string to_string(const config::video_t &video);
}  // namespace display_overrides
