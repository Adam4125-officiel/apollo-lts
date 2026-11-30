/**
 * @file src/builtin_vdisplay.h
 * @brief apollo-lts: user-editable settings of the built-in "Virtual Display" entry.
 *
 * The built-in entry is synthesized by proc::parse(). An optional apps.json entry with
 * `uuid == VIRTUAL_DISPLAY_UUID` stores the user's settings for it; it is never loaded as a normal app.
 * See docs/lts/FEATURE-per-app-display.md.
 */
#pragma once

// standard includes
#include <functional>
#include <string>
#include <vector>

// lib includes
#include <nlohmann/json.hpp>

// local includes
#include "config.h"
#include "process.h"

namespace builtin_vdisplay {
  /// Expands `$(VAR)` references, like the normal app loader does. May throw.
  using expand_t = std::function<std::string(const std::string &)>;

  /**
   * @brief True if the apps.json (or API) object is the stored entry of the built-in app. Never throws.
   */
  [[nodiscard]] bool is_builtin_node(const nlohmann::json &node);

  /**
   * @brief Merge the stored user settings into the synthesized built-in entry.
   *
   * Only user-editable fields are read. Values with a wrong type or out of range are logged and ignored.
   * Afterwards the entry is always a virtual display app without any command. Never throws.
   *
   * Global prep/state commands are only added if the stored entry has `exclude-global-*-cmd: false`,
   * because upstream Apollo runs none for the built-in entry.
   */
  void apply_user_settings(
    proc::ctx_t &ctx,
    const nlohmann::json &stored,
    const expand_t &expand,
    const std::vector<config::prep_cmd_t> &global_prep_cmds,
    const std::vector<config::prep_cmd_t> &global_state_cmds
  );

  /**
   * @brief The object to store in apps.json when the web UI saves the built-in entry.
   *
   * Drops every key which is not user-editable. `virtual-display: true` and a name are always written, so
   * that a build without this feature (rollback) still loads the entry as a working virtual display app.
   */
  [[nodiscard]] nlohmann::json sanitize_for_save(const nlohmann::json &input);

  /**
   * @brief Prepare the apps tree sent to the web UI.
   *
   * The built-in entry is listed last, as clients see it: its defaults overlaid with the valid stored values,
   * and marked with `builtin: true` (never saved). It is added if it is not stored and `driver_ok` is true.
   */
  void decorate_for_web(nlohmann::json &apps_tree, bool driver_ok);
}  // namespace builtin_vdisplay
