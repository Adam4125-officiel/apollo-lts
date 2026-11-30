/**
 * @file src/updater/policy.h
 * @brief apollo-lts: pure decision logic of the auto-updater (release selection, superseding, safe moments).
 *
 * Nothing in here does I/O, so all of it is unit-tested. See docs/lts/FEATURE-auto-update.md.
 */
#pragma once

// standard includes
#include <chrono>
#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

// local includes
#include "version.h"

namespace updater {
  /// Repository the updater talks to (build-time constant).
  inline constexpr std::string_view UPDATE_REPO = "Adam4125-officiel/apollo-lts";
  inline constexpr std::string_view INSTALLER_ASSET = "Apollo.exe";
  inline constexpr std::string_view SIGNATURE_ASSET = "Apollo.exe.sig";
  inline constexpr std::string_view SUMS_ASSET = "SHA256SUMS.txt";
  inline constexpr std::uint64_t MAX_INSTALLER_SIZE = 200ull * 1024 * 1024;
  inline constexpr std::uint64_t MAX_SMALL_ASSET_SIZE = 64ull * 1024;

  enum class mode_e {
    enabled,  ///< Download, verify and install automatically at safe moments.
    notify,  ///< Only check and show the web UI banner.
    disabled,  ///< Do nothing.
  };

  enum class channel_e {
    stable,  ///< Releases only.
    rc,  ///< Releases and release candidates.
  };

  std::optional<mode_e> parse_mode(std::string_view s);
  std::optional<channel_e> parse_channel(std::string_view s);
  std::string_view to_string(mode_e m);
  std::string_view to_string(channel_e c);

  struct asset_t {
    std::string name;
    std::string url;
    std::uint64_t size = 0;
  };

  struct release_t {
    std::string tag;
    bool draft = false;
    std::vector<asset_t> assets;
  };

  /// A release that passed the structural checks (tag shape, assets present, URLs allowed, sizes sane).
  struct candidate_t {
    version_t version;
    std::string channel;  ///< Derived from the version, never from the GitHub "prerelease" flag.
    asset_t installer;
    asset_t signature;
    asset_t sums;
  };

  /**
   * @brief Parse the JSON array returned by `GET /repos/{repo}/releases`. Unknown or malformed entries are skipped.
   * @return The releases, or nullopt if the document is not a JSON array.
   */
  std::optional<std::vector<release_t>> parse_releases_json(std::string_view json);

  /// True if `url` is an https download URL of this repository's release assets.
  bool asset_url_allowed(std::string_view url);

  /// Turn a release into a candidate, or nullopt if it is a draft, has a non-release tag, or misses assets.
  std::optional<candidate_t> to_candidate(const release_t &release);

  /**
   * @brief The newest release that may be installed: newer than `current`, allowed on `channel`, not marked bad.
   */
  std::optional<candidate_t> select_target(const std::vector<release_t> &releases, const version_t &current, channel_e channel, const std::set<std::string> &bad_versions);

  /// The release whose version equals `version` exactly (used to fetch the rollback copy of the running version).
  std::optional<candidate_t> find_release(const std::vector<release_t> &releases, const version_t &version);

  enum class pending_action_e {
    none,  ///< Nothing pending and nothing to fetch.
    keep,  ///< The pending update is still the newest eligible one.
    fetch,  ///< Fetch and verify the target (replacing the pending one, if any).
    discard,  ///< Drop the pending update; there is nothing to replace it with.
  };

  /**
   * @brief Superseding logic: what to do with the pending (downloaded and verified) update given the latest check.
   * @param pending Version of the pending update, if any.
   * @param target Newest eligible version from the latest successful check, if any.
   * @param current The running version.
   * @param bad_versions Versions marked bad (rolled back).
   */
  pending_action_e decide_pending(const std::optional<version_t> &pending, const std::optional<version_t> &target, const version_t &current, const std::set<std::string> &bad_versions);

  /// Inputs of the safe-moment decision, sampled by the caller.
  struct safe_inputs_t {
    std::chrono::seconds since_start {0};  ///< Time since this process started.
    bool client_connected_since_start = false;  ///< A client started a stream since this process started.
    int stream_sessions = 0;  ///< Active RTSP stream sessions.
    bool app_running = false;  ///< An app launched by Apollo is running (streamed or paused).
    std::optional<std::chrono::seconds> input_idle;  ///< Local keyboard/mouse idle time; nullopt if unknown.
  };

  struct safe_params_t {
    std::chrono::seconds startup_window_begin {45};  ///< Earliest start of a startup countdown.
    std::chrono::seconds startup_window_end {120};  ///< Latest start of a startup countdown (install by ~3 min).
    std::chrono::seconds idle_threshold {30 * 60};  ///< Required local input idle time outside the startup window.
    std::chrono::seconds countdown {60};  ///< Pre-install countdown; any activity during it cancels.
  };

  enum class safe_moment_e {
    none,
    startup,  ///< Startup window: no client connected since start.
    idle,  ///< No stream, no app, no local input for idle_threshold.
  };

  /// Whether a pre-install countdown may begin now, and why.
  safe_moment_e evaluate_safe_moment(const safe_inputs_t &in, const safe_params_t &params = {});

  /**
   * @brief Whether a running countdown may continue: no stream, no app, no client, and no local input since the
   * countdown began (`elapsed` ago). Unknown input idle time cancels (fail safe).
   */
  bool countdown_may_continue(const safe_inputs_t &in, std::chrono::seconds elapsed);

  /**
   * @brief Whether to show the "update ready, installs on next restart or when you step away" reminder.
   * Shown once the update has waited 3 days, then at most every 3 days.
   */
  bool should_remind(std::chrono::system_clock::time_point now, std::chrono::system_clock::time_point ready_since, std::optional<std::chrono::system_clock::time_point> last_reminder);

  enum class notice_e {
    none,  ///< Nothing to show.
    ready,  ///< "Update X is ready."
    reminder,  ///< "Still waiting" reminder.
  };

  struct notice_inputs_t {
    mode_e mode = mode_e::enabled;
    bool installable = false;  ///< A verified update and a verified rollback copy exist, and auto-install works.
    bool ready_owed = false;  ///< The "ready" notification has not been shown yet.
    std::chrono::system_clock::time_point now;
    /// When the user was first told, or the update became ready if later: what reminders count from.
    std::chrono::system_clock::time_point waiting_since;
    std::optional<std::chrono::system_clock::time_point> last_reminder;  ///< Last reminder actually shown.
  };

  /**
   * @brief Which update notification is due. Only `enabled` notifies, and only about an installable update. An
   * owed "ready" notification wins over a reminder.
   */
  notice_e due_notice(const notice_inputs_t &in);

  /**
   * @brief Why Windows won't show a notification now, from `SHQueryUserNotificationState`.
   * The tray library silently drops notifications in every state but "accepts notifications".
   * @param state A `QUERY_USER_NOTIFICATION_STATE` value.
   * @return Empty if notifications are accepted.
   */
  std::string_view notification_blocker(int state);

  /// Logs a repeatedly deferred notification only when what is deferred, or why, changes.
  class deferral_log_t {
  public:
    /// True if this deferral differs from the previous one.
    bool should_log(const std::string &what_and_why) {
      if (what_and_why == last_) {
        return false;
      }
      last_ = what_and_why;
      return true;
    }

    void reset() {
      last_.clear();
    }

  private:
    std::string last_;
  };

  /// Minimum time between two manual ("Check now") checks: GitHub's unauthenticated API allows 60 requests/hour.
  inline constexpr std::chrono::seconds FORCED_CHECK_INTERVAL {60};

  /**
   * @brief Rate limit of manual checks.
   * @param last When the last manual check was accepted, if ever.
   * @return Zero if a manual check is allowed now, else how long to wait (rounded up to whole seconds).
   */
  std::chrono::seconds forced_check_wait(std::optional<std::chrono::steady_clock::time_point> last, std::chrono::steady_clock::time_point now);

  /// Delay until the next check: 24 h plus a jitter in [-2 h, +2 h]. `unit_random` must be in [0, 1].
  std::chrono::seconds next_check_delay(double unit_random);
}  // namespace updater
