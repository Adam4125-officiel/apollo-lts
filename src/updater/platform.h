/**
 * @file src/updater/platform.h
 * @brief apollo-lts: OS-specific parts of the auto-updater. Only Windows is supported; elsewhere these are stubs.
 */
#pragma once

// standard includes
#include <chrono>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace updater::platform {
  /// Whether auto-install can work on this platform at all.
  bool supported();

  /**
   * @brief `%ProgramData%\apollo-lts\updates`, created if needed with a protected DACL (SYSTEM + Administrators
   * only). Refuses (nullopt + error) if a directory on the path exists but is a reparse point, or is owned by
   * anyone other than SYSTEM or Administrators.
   * @param create Create missing directories. If false and the directory is missing, returns nullopt without error.
   */
  std::optional<std::filesystem::path> secure_updates_dir(bool create, std::string &error);

  /// Local keyboard/mouse idle time of the interactive session, or nullopt if unknown.
  std::optional<std::chrono::seconds> input_idle();

  /// True if Windows reports a full-screen D3D app, presentation mode or "busy" (e.g. a game played with a gamepad,
  /// which doesn't update the keyboard/mouse idle time). Treated as "user active".
  bool user_busy();

  /**
   * @brief Start the helper script detached from this process and outside its job object.
   * @param script Path of the PowerShell script.
   * @param args Arguments after `-File <script>`, each passed as a separate (quoted) argument.
   * @param working_dir Working directory for the helper.
   */
  bool launch_helper(const std::filesystem::path &script, const std::vector<std::wstring> &args, const std::filesystem::path &working_dir, std::string &error);

  /// Show a Yes/No dialog in the interactive session. Returns true only if the user picked Yes (times out as No).
  bool confirm_dialog(const std::string &title, const std::string &text);
}  // namespace updater::platform
