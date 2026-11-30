/**
 * @file src/updater/policy.cpp
 * @brief apollo-lts: pure decision logic of the auto-updater.
 */
// standard includes
#include <algorithm>

// lib includes
#include <nlohmann/json.hpp>

// local includes
#include "policy.h"

using namespace std::literals;

namespace updater {
  std::optional<mode_e> parse_mode(std::string_view s) {
    if (s == "enabled") {
      return mode_e::enabled;
    }
    if (s == "notify") {
      return mode_e::notify;
    }
    if (s == "disabled") {
      return mode_e::disabled;
    }
    return std::nullopt;
  }

  std::optional<channel_e> parse_channel(std::string_view s) {
    if (s == "stable") {
      return channel_e::stable;
    }
    if (s == "rc") {
      return channel_e::rc;
    }
    return std::nullopt;
  }

  std::string_view to_string(mode_e m) {
    switch (m) {
      case mode_e::enabled:
        return "enabled";
      case mode_e::notify:
        return "notify";
      case mode_e::disabled:
        return "disabled";
    }
    return "disabled";
  }

  std::string_view to_string(channel_e c) {
    return c == channel_e::rc ? "rc" : "stable";
  }

  std::optional<std::vector<release_t>> parse_releases_json(std::string_view json) {
    auto doc = nlohmann::json::parse(json, nullptr, false);
    if (doc.is_discarded() || !doc.is_array()) {
      return std::nullopt;
    }
    std::vector<release_t> releases;
    for (const auto &r : doc) {
      if (!r.is_object() || !r.contains("tag_name") || !r["tag_name"].is_string()) {
        continue;
      }
      release_t rel;
      rel.tag = r["tag_name"].get<std::string>();
      rel.draft = r.value("draft", true);  // unknown: treat as draft (skipped)
      if (r.contains("assets") && r["assets"].is_array()) {
        for (const auto &a : r["assets"]) {
          if (!a.is_object() || !a.contains("name") || !a["name"].is_string() || !a.contains("browser_download_url") || !a["browser_download_url"].is_string() || !a.contains("size") || !a["size"].is_number_unsigned()) {
            continue;
          }
          rel.assets.push_back({a["name"].get<std::string>(), a["browser_download_url"].get<std::string>(), a["size"].get<std::uint64_t>()});
        }
      }
      releases.push_back(std::move(rel));
    }
    return releases;
  }

  bool asset_url_allowed(std::string_view url) {
    const std::string prefix = "https://github.com/"s + std::string(UPDATE_REPO) + "/releases/download/";
    if (!url.starts_with(prefix) || url.size() > 512) {
      return false;
    }
    // No query, fragment, traversal or odd characters.
    auto rest = url.substr(prefix.size());
    if (rest.find("..") != std::string_view::npos) {
      return false;
    }
    return std::all_of(rest.begin(), rest.end(), [](char c) {
      return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '_' || c == '/';
    });
  }

  std::optional<candidate_t> to_candidate(const release_t &release) {
    if (release.draft) {
      return std::nullopt;
    }
    auto version = parse_release_tag(release.tag);
    if (!version) {
      return std::nullopt;
    }
    candidate_t c;
    c.version = *version;
    c.channel = channel_of(*version);
    int found = 0;
    for (const auto &a : release.assets) {
      asset_t *slot = nullptr;
      std::uint64_t max_size = MAX_SMALL_ASSET_SIZE;
      if (a.name == INSTALLER_ASSET) {
        slot = &c.installer;
        max_size = MAX_INSTALLER_SIZE;
      } else if (a.name == SIGNATURE_ASSET) {
        slot = &c.signature;
      } else if (a.name == SUMS_ASSET) {
        slot = &c.sums;
      } else {
        continue;
      }
      if (!slot->name.empty()) {
        return std::nullopt;  // duplicate asset name: ambiguous
      }
      if (!asset_url_allowed(a.url) || a.size == 0 || a.size > max_size) {
        return std::nullopt;
      }
      *slot = a;
      ++found;
    }
    if (found != 3) {
      return std::nullopt;
    }
    return c;
  }

  std::optional<candidate_t> select_target(const std::vector<release_t> &releases, const version_t &current, channel_e channel, const std::set<std::string> &bad_versions) {
    std::optional<candidate_t> best;
    for (const auto &r : releases) {
      auto c = to_candidate(r);
      if (!c) {
        continue;
      }
      if (channel == channel_e::stable && c->version.is_prerelease()) {
        continue;
      }
      if (compare(c->version, current) <= 0 || bad_versions.contains(c->version.text)) {
        continue;
      }
      if (!best || compare(c->version, best->version) > 0) {
        best = std::move(c);
      }
    }
    return best;
  }

  std::optional<candidate_t> find_release(const std::vector<release_t> &releases, const version_t &version) {
    for (const auto &r : releases) {
      auto c = to_candidate(r);
      if (c && compare(c->version, version) == 0) {
        return c;
      }
    }
    return std::nullopt;
  }

  pending_action_e decide_pending(const std::optional<version_t> &pending, const std::optional<version_t> &target, const version_t &current, const std::set<std::string> &bad_versions) {
    const bool pending_valid = pending && compare(*pending, current) > 0 && !bad_versions.contains(pending->text);
    if (target) {
      if (pending_valid && compare(*pending, *target) == 0) {
        return pending_action_e::keep;
      }
      return pending_action_e::fetch;
    }
    return pending ? pending_action_e::discard : pending_action_e::none;
  }

  safe_moment_e evaluate_safe_moment(const safe_inputs_t &in, const safe_params_t &params) {
    if (in.stream_sessions > 0 || in.app_running) {
      return safe_moment_e::none;
    }
    if (!in.input_idle) {
      return safe_moment_e::none;  // can't tell whether the user is active: fail safe
    }
    if (!in.client_connected_since_start && in.since_start >= params.startup_window_begin && in.since_start <= params.startup_window_end) {
      return safe_moment_e::startup;
    }
    if (*in.input_idle >= params.idle_threshold) {
      return safe_moment_e::idle;
    }
    return safe_moment_e::none;
  }

  bool countdown_may_continue(const safe_inputs_t &in, std::chrono::seconds elapsed) {
    if (in.stream_sessions > 0 || in.app_running || !in.input_idle) {
      return false;
    }
    return *in.input_idle >= elapsed;
  }

  bool should_remind(std::chrono::system_clock::time_point now, std::chrono::system_clock::time_point ready_since, std::optional<std::chrono::system_clock::time_point> last_reminder) {
    constexpr auto interval = std::chrono::hours(72);
    if (now - ready_since < interval) {
      return false;
    }
    return !last_reminder || now - *last_reminder >= interval;
  }

  notice_e due_notice(const notice_inputs_t &in) {
    if (in.mode != mode_e::enabled || !in.installable) {
      return notice_e::none;
    }
    if (in.ready_owed) {
      return notice_e::ready;
    }
    return should_remind(in.now, in.waiting_since, in.last_reminder) ? notice_e::reminder : notice_e::none;
  }

  std::string_view notification_blocker(int state) {
    switch (state) {  // QUERY_USER_NOTIFICATION_STATE
      case 1:
        return "the screen is locked or a screen saver is running (QUNS_NOT_PRESENT)";
      case 2:
        return "a full-screen application is running (QUNS_BUSY)";
      case 3:
        return "a full-screen Direct3D application is running (QUNS_RUNNING_D3D_FULL_SCREEN)";
      case 4:
        return "presentation mode is on (QUNS_PRESENTATION_MODE)";
      case 5:  // QUNS_ACCEPTS_NOTIFICATIONS
        return {};
      case 6:
        return "Windows quiet time (QUNS_QUIET_TIME)";
      case 7:
        return "a full-screen Store app is running (QUNS_APP)";
      default:
        return "unknown Windows notification state";
    }
  }

  std::chrono::seconds forced_check_wait(std::optional<std::chrono::steady_clock::time_point> last, std::chrono::steady_clock::time_point now) {
    if (!last || now - *last >= FORCED_CHECK_INTERVAL) {
      return std::chrono::seconds {0};
    }
    return std::chrono::ceil<std::chrono::seconds>(*last + FORCED_CHECK_INTERVAL - now);
  }

  std::chrono::seconds next_check_delay(double unit_random) {
    unit_random = std::clamp(unit_random, 0.0, 1.0);
    const auto base = std::chrono::seconds(24h);
    const auto jitter = static_cast<long long>((unit_random * 2.0 - 1.0) * 7200.0);
    return base + std::chrono::seconds(jitter);
  }
}  // namespace updater
