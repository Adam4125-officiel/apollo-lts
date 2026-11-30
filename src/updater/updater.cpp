/**
 * @file src/updater/updater.cpp
 * @brief apollo-lts: silent auto-update service (docs/lts/FEATURE-auto-update.md).
 */
// standard includes
#include <atomic>
#include <condition_variable>
#include <fstream>
#include <mutex>
#include <random>
#include <regex>
#include <sstream>
#include <thread>

// local includes
#include "helper_script.h"
#include "http.h"
#include "platform.h"
#include "policy.h"
#include "signature.h"
#include "src/config.h"
#include "src/confighttp.h"
#include "src/logging.h"
#include "src/network.h"
#include "src/process.h"
#include "src/rtsp.h"
#include "updater.h"
#include "version.h"

#if defined SUNSHINE_TRAY && SUNSHINE_TRAY >= 1
  #include "src/system_tray.h"
#endif

using namespace std::literals;
namespace fs = std::filesystem;

namespace updater {
  namespace {
    constexpr auto FIRST_CHECK_DELAY = 10min;
    constexpr auto MARKER_DELAY = 30s;
    constexpr auto HELPER_TIMEOUT = 20min;
    constexpr int MAX_INSTALL_ATTEMPTS = 2;
    constexpr int MAX_STARTUP_ATTEMPTS = 2;
    constexpr auto RETRY_BACKOFF = 1h;  ///< After a failed automatic attempt (keeps API calls well under the rate limit).

    std::int64_t now_epoch() {
      return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    }

    std::chrono::system_clock::time_point from_epoch(std::int64_t s) {
      return std::chrono::system_clock::time_point {std::chrono::seconds(s)};
    }

    struct file_ref_t {
      std::string version;
      std::string sha256;
    };

    struct pending_t: file_ref_t {
      std::int64_t ready_since = 0;
      std::int64_t ready_shown = 0;  ///< When the "ready" notification was shown; 0 = still owed.
      std::int64_t last_reminder = 0;  ///< Last reminder actually shown.
    };

    struct state_t {
      std::optional<pending_t> pending;  ///< Downloaded and verified, not installed yet.
      std::optional<file_ref_t> rollback;  ///< Verified installer of the running version.
      std::optional<file_ref_t> previous;  ///< The rollback copy before that (we keep the last 2 versions).
      std::string installing;  ///< Version of the last launched install, until its outcome is known.
      int install_attempts = 0;
      std::int64_t last_check = 0;
      std::string last_result;
      std::string available;  ///< Newest eligible version seen (notify mode / blocked auto-install).
    };

    nlohmann::json ref_to_json(const file_ref_t &r) {
      return {{"version", r.version}, {"sha256", r.sha256}};
    }

    std::optional<file_ref_t> ref_from_json(const nlohmann::json &j) {
      if (!j.is_object() || !j.contains("version") || !j.contains("sha256") || !j["version"].is_string() || !j["sha256"].is_string()) {
        return std::nullopt;
      }
      file_ref_t r {j["version"].get<std::string>(), j["sha256"].get<std::string>()};
      if (!parse_release_version(r.version) || r.sha256.size() != 64) {
        return std::nullopt;
      }
      return r;
    }

    std::string read_file(const fs::path &p, std::size_t max = 1 << 20) {
      std::ifstream in(p, std::ios::binary);
      if (!in) {
        return {};
      }
      std::string s(max, '\0');
      in.read(s.data(), static_cast<std::streamsize>(max));
      s.resize(static_cast<std::size_t>(in.gcount()));
      return s;
    }

    bool write_file_atomic(const fs::path &p, const std::string &content) {
      auto tmp = p;
      tmp += ".tmp";
      {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
          return false;
        }
        out << content;
        out.close();
        if (!out) {
          return false;
        }
      }
      std::error_code ec;
      fs::rename(tmp, p, ec);
      return !ec;
    }

    std::string first_line(const std::string &s) {
      auto line = s.substr(0, s.find('\n'));
      while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
        line.pop_back();
      }
      return line;
    }

    /// A one-off notification about a manual check; not retried.
    void tray_message([[maybe_unused]] const std::string &text) {
#if defined SUNSHINE_TRAY && SUNSHINE_TRAY >= 1
      if (const auto why = system_tray::update_tray_update_message(text); why.empty()) {
        BOOST_LOG(info) << "Updater: notification shown: "sv << text;
      } else {
        BOOST_LOG(info) << "Updater: notification failed: "sv << text << " ("sv << why << ")"sv;
      }
#endif
    }

    class updater_t {
    public:
      void start() {
        std::lock_guard lg {mutex_};
        if (thread_.joinable()) {
          return;
        }
        start_time_ = std::chrono::steady_clock::now();
        mode_ = parse_mode(config::sunshine.auto_update).value_or(mode_e::enabled);
        channel_ = parse_channel(config::sunshine.update_channel).value_or(channel_e::stable);
        current_any_ = parse_semver(PROJECT_VERSION);
        current_ = parse_release_version(PROJECT_VERSION);

        if (!platform::supported()) {
          blocked_reason_ = "auto-install is only supported on Windows";
        } else if (!current_any_) {
          blocked_reason_ = "cannot parse the running version ("s + PROJECT_VERSION + ")";
        } else if (!current_) {
          blocked_reason_ = "this build ("s + PROJECT_VERSION + ") is not a release build; updates are only reported";
        } else if (embedded_pubkeys().size() != 2) {
          blocked_reason_ = "no valid trusted update keys in this build";
        }
        BOOST_LOG(info) << "Updater: version "sv << PROJECT_VERSION << ", auto_update="sv << to_string(mode_) << ", update_channel="sv << to_string(channel_) << (blocked_reason_.empty() ? ""s : " (" + blocked_reason_ + ")");

        if (!platform::supported()) {
          return;
        }
        stop_ = false;
        alive_ = true;
        thread_ = std::thread([this]() {
          try {
            run();
          } catch (const std::exception &e) {
            BOOST_LOG(error) << "Updater: stopped after an unexpected error: "sv << e.what();
          }
          std::lock_guard lg {mutex_};
          alive_ = false;
          checking_ = false;
          check_requested_ = false;
        });
      }

      void stop() {
        {
          std::lock_guard lg {mutex_};
          stop_ = true;
        }
        http::cancel_all();
        cv_.notify_all();
        if (thread_.joinable()) {
          thread_.join();
        }
      }

      nlohmann::json status() {
        nlohmann::json j;
        std::lock_guard lg {mutex_};
        j["mode"] = to_string(mode_);
        j["channel"] = to_string(channel_);
        j["current_version"] = PROJECT_VERSION;
        j["auto_install"] = mode_ == mode_e::enabled && auto_install_ok();
        j["blocked_reason"] = blocked_reason_;
        j["last_check"] = state_.last_check;
        j["last_result"] = state_.last_result;
        j["available_version"] = state_.available;
        j["pending_version"] = state_.pending ? state_.pending->version : "";
        j["installing"] = installing_now_.load();
        j["checking"] = checking_;
        j["check_outcome"] = check_outcome_;
        j["streaming"] = rtsp_stream::session_count() > 0;
        return j;
      }

      install_now_e request_install_now(bool confirmed_streaming) {
        std::lock_guard lg {mutex_};
        if (mode_ != mode_e::enabled || !auto_install_ok()) {
          return install_now_e::unavailable;
        }
        if (!thread_.joinable() || !state_.pending || installing_now_) {
          return install_now_e::nothing_pending;
        }
        if (rtsp_stream::session_count() > 0 && !confirmed_streaming) {
          return install_now_e::needs_confirmation;
        }
        BOOST_LOG(info) << "Updater: \"update now\" requested"sv << (confirmed_streaming ? " (stream disconnect confirmed)"sv : ""sv);
        install_requested_ = true;
        cv_.notify_all();
        return install_now_e::started;
      }

      check_request_t request_check_now(bool from_tray) {
        std::lock_guard lg {mutex_};
        if (!alive_ || !current_any_ || installing_now_) {
          return {check_now_e::unavailable};
        }
        if (checking_) {
          tray_wants_result_ = tray_wants_result_ || from_tray;
          return {check_now_e::in_progress};
        }
        const auto now = std::chrono::steady_clock::now();
        if (const auto wait = forced_check_wait(last_forced_check_, now); wait.count() > 0) {
          return {check_now_e::throttled, wait};
        }
        last_forced_check_ = now;
        BOOST_LOG(info) << "Updater: manual check requested"sv << (from_tray ? " from the system tray"sv : ""sv);
        // A request made right after startup is served once the health marker delay is over.
        checking_ = true;
        check_requested_ = true;
        check_outcome_.clear();
        tray_wants_result_ = from_tray;
        cv_.notify_all();
        return {check_now_e::started};
      }

    private:
      // ------------------------------------------------------------ helpers

      bool auto_install_ok() const {
        return blocked_reason_.empty();
      }

      /**
       * Sleep, waking early on stop or an install request (and, in the main loop only, a check request: other
       * callers don't consume it, so they must not wake on it). Returns false if stopping.
       */
      bool sleep_for(std::chrono::steady_clock::duration d, bool wake_on_check = false) {
        std::unique_lock lk {mutex_};
        cv_.wait_for(lk, d, [this, wake_on_check]() {
          return stop_ || install_requested_ || (wake_on_check && check_requested_);
        });
        return !stop_;
      }

      bool stopping() {
        std::lock_guard lg {mutex_};
        return stop_;
      }

      template<class F>
      void mutate(F &&f) {
        {
          std::lock_guard lg {mutex_};
          f(state_);
        }
        save_state();
      }

      /// Machine-readable result of the running check, for the web UI (last_result is free text).
      void set_outcome(const char *outcome) {
        std::lock_guard lg {mutex_};
        check_outcome_ = outcome;
      }

      void set_result(const std::string &r) {
        mutate([&](state_t &s) {
          s.last_result = r;
        });
      }

      fs::path installer_path(const std::string &v) const {
        return dir_ / ("Apollo-" + v + ".exe");
      }

      fs::path sig_path(const std::string &v) const {
        return dir_ / ("Apollo-" + v + ".exe.sig");
      }

      void remove_files(const std::string &v) {
        std::error_code ec;
        fs::remove(installer_path(v), ec);
        fs::remove(sig_path(v), ec);
      }

      void load_state() {
        auto j = nlohmann::json::parse(read_file(dir_ / "state.json"), nullptr, false);
        if (j.is_discarded() || !j.is_object()) {
          return;
        }
        state_t s;
        if (j.contains("pending")) {
          if (auto r = ref_from_json(j["pending"])) {
            pending_t p;
            static_cast<file_ref_t &>(p) = *r;
            p.ready_since = j["pending"].value("ready_since", std::int64_t {0});
            // Absent (older builds): owed. One notification too many beats a lost one.
            p.ready_shown = j["pending"].value("ready_shown", std::int64_t {0});
            p.last_reminder = j["pending"].value("last_reminder", std::int64_t {0});
            s.pending = p;
          }
        }
        if (j.contains("rollback")) {
          s.rollback = ref_from_json(j["rollback"]);
        }
        if (j.contains("previous")) {
          s.previous = ref_from_json(j["previous"]);
        }
        s.installing = j.value("installing", ""s);
        if (!s.installing.empty() && !parse_release_version(s.installing)) {
          s.installing.clear();
        }
        s.install_attempts = j.value("install_attempts", 0);
        s.last_check = j.value("last_check", std::int64_t {0});
        s.last_result = j.value("last_result", ""s);
        std::lock_guard lg {mutex_};
        state_ = std::move(s);
      }

      void save_state() {
        nlohmann::json j;
        {
          std::lock_guard lg {mutex_};
          if (state_.pending) {
            j["pending"] = ref_to_json(*state_.pending);
            j["pending"]["ready_since"] = state_.pending->ready_since;
            j["pending"]["ready_shown"] = state_.pending->ready_shown;
            j["pending"]["last_reminder"] = state_.pending->last_reminder;
          }
          if (state_.rollback) {
            j["rollback"] = ref_to_json(*state_.rollback);
          }
          if (state_.previous) {
            j["previous"] = ref_to_json(*state_.previous);
          }
          j["installing"] = state_.installing;
          j["install_attempts"] = state_.install_attempts;
          j["last_check"] = state_.last_check;
          j["last_result"] = state_.last_result;
        }
        if (!write_file_atomic(dir_ / "state.json", j.dump(2))) {
          BOOST_LOG(warning) << "Updater: could not save state.json"sv;
        }
      }

      std::set<std::string> load_bad() const {
        std::set<std::string> bad;
        std::istringstream in(read_file(dir_ / "bad-versions.txt"));
        std::string line;
        while (std::getline(in, line)) {
          line = first_line(line);
          // PowerShell may write a UTF-8 BOM; strip anything before the first digit.
          auto pos = line.find_first_of("0123456789");
          if (pos != std::string::npos && parse_release_version(line.substr(pos))) {
            bad.insert(line.substr(pos));
          }
        }
        return bad;
      }

      void add_bad(const std::string &v) {
        std::ofstream out(dir_ / "bad-versions.txt", std::ios::app | std::ios::binary);
        out << v << "\r\n";
      }

      safe_inputs_t sample() {
        safe_inputs_t in;
        in.since_start = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start_time_);
        in.stream_sessions = rtsp_stream::session_count();
        in.app_running = proc::proc.running() != 0;
        in.input_idle = platform::input_idle();
        if (in.input_idle && platform::user_busy()) {
          in.input_idle = 0s;  // full-screen game (e.g. played with a gamepad): the user is active
        }
        if (in.stream_sessions > 0 || in.app_running) {
          client_connected_since_start_ = true;
        }
        in.client_connected_since_start = client_connected_since_start_;
        return in;
      }

      void tray_cleared() {
        menu_version_.clear();
        reshow_ready_ = false;
        menu_log_.reset();
        notice_log_.reset();
#if defined SUNSHINE_TRAY && SUNSHINE_TRAY >= 1
        system_tray::update_tray_update_cleared();
#endif
      }

      // ------------------------------------------------------------ network + verification

      std::optional<std::vector<release_t>> fetch_releases() {
        const auto url = "https://api.github.com/repos/"s + std::string(UPDATE_REPO) + "/releases?per_page=30";
        auto r = http::get(url, 8ull * 1024 * 1024, true);
        mutate([](state_t &s) {
          s.last_check = now_epoch();
        });
        if (!r.ok) {
          const bool limited = r.status == 403 || r.status == 429;
          BOOST_LOG(info) << "Updater: release check failed ("sv << (limited ? "rate limited"s : r.error) << "); will retry later"sv;
          set_result(limited ? "Check failed: GitHub rate limit; will retry" : "Check failed: " + r.error + "; will retry");
          set_outcome("error");
          return std::nullopt;
        }
        auto releases = parse_releases_json(r.body);
        if (!releases) {
          BOOST_LOG(warning) << "Updater: unexpected response from the GitHub releases API"sv;
          set_result("Check failed: unexpected response; will retry");
          set_outcome("error");
        }
        return releases;
      }

      /// Download a release's installer, signature and checksums, and verify them. Nothing is kept on failure.
      std::optional<file_ref_t> download_verified(const candidate_t &c) {
        const auto &v = c.version.text;
        BOOST_LOG(info) << "Updater: downloading "sv << v << " ("sv << c.channel << ")"sv;
        auto fail = [&](const std::string &why) -> std::optional<file_ref_t> {
          BOOST_LOG(warning) << "Updater: "sv << v << " rejected: "sv << why << "; nothing installed, will retry next cycle"sv;
          set_result("Update " + v + " rejected: " + why);
          return std::nullopt;
        };
        auto sig = http::get(c.signature.url, MAX_SMALL_ASSET_SIZE);
        if (!sig.ok) {
          return fail("signature download failed (" + sig.error + ")");
        }
        auto sums = http::get(c.sums.url, MAX_SMALL_ASSET_SIZE);
        if (!sums.ok) {
          return fail("SHA256SUMS download failed (" + sums.error + ")");
        }
        auto expected = find_sha256sum(sums.body, INSTALLER_ASSET);
        if (!expected) {
          return fail("Apollo.exe missing from SHA256SUMS.txt");
        }
        auto part = installer_path(v);
        part += ".part";
        auto d = http::download(c.installer.url, part, MAX_INSTALLER_SIZE);
        if (!d.ok) {
          return fail("installer download failed (" + d.error + ")");
        }
        std::error_code ec;
        auto sha = sha256_file_hex(part);
        if (!sha || *sha != *expected) {
          fs::remove(part, ec);
          return fail("installer hash does not match SHA256SUMS.txt");
        }
        auto vr = verify_release(*sha, v, c.channel, sig.body, embedded_pubkeys());
        if (!vr.ok) {
          fs::remove(part, ec);
          return fail("signature check failed: " + vr.error);
        }
        if (!write_file_atomic(sig_path(v), sig.body)) {
          fs::remove(part, ec);
          return fail("cannot store the signature");
        }
        fs::rename(part, installer_path(v), ec);
        if (ec) {
          fs::remove(part, ec);
          return fail("cannot store the installer");
        }
        BOOST_LOG(info) << "Updater: "sv << v << " downloaded and verified (signed with the "sv << (vr.key_index == 0 ? "primary"sv : "recovery"sv) << " key)"sv;
        return file_ref_t {v, *sha};
      }

      /// Re-verify a stored installer from disk (hash and signature).
      bool reverify(const file_ref_t &r) {
        auto v = parse_release_version(r.version);
        if (!v) {
          return false;
        }
        auto sha = sha256_file_hex(installer_path(r.version));
        if (!sha || *sha != r.sha256) {
          BOOST_LOG(warning) << "Updater: stored installer for "sv << r.version << " changed or is missing"sv;
          return false;
        }
        auto vr = verify_release(*sha, r.version, channel_of(*v), read_file(sig_path(r.version), 4096), embedded_pubkeys());
        if (!vr.ok) {
          BOOST_LOG(warning) << "Updater: stored signature for "sv << r.version << " no longer verifies: "sv << vr.error;
        }
        return vr.ok;
      }

      /// Make sure a verified installer of the running version exists (needed to roll back).
      bool ensure_rollback(const std::vector<release_t> &releases) {
        if (state_.rollback && state_.rollback->version == current_->text && reverify(*state_.rollback)) {
          return true;
        }
        auto c = find_release(releases, *current_);
        if (!c) {
          // Not on the first page of the list (older release): ask for that tag directly.
          const auto url = "https://api.github.com/repos/"s + std::string(UPDATE_REPO) + "/releases/tags/v" + current_->text;
          if (auto r = http::get(url, 2ull * 1024 * 1024, true); r.ok) {
            if (auto one = parse_releases_json("[" + r.body + "]")) {
              c = find_release(*one, *current_);
            }
          }
        }
        if (!c) {
          BOOST_LOG(warning) << "Updater: no published release for the running version "sv << current_->text << "; can't keep a rollback copy, so updates won't be installed automatically"sv;
          set_result("No rollback copy: release " + current_->text + " not found; updates not installed");
          return false;
        }
        auto ref = download_verified(*c);
        if (!ref) {
          return false;
        }
        mutate([&](state_t &s) {
          s.rollback = *ref;
        });
        return true;
      }

      /// The pending update is still allowed without asking the network: newer than us, on our channel, not bad.
      bool pending_allowed_offline() {
        if (!state_.pending) {
          return false;
        }
        auto pv = parse_release_version(state_.pending->version);
        if (!pv || compare(*pv, *current_) <= 0) {
          return false;
        }
        if (channel_ == channel_e::stable && pv->is_prerelease()) {
          return false;
        }
        return !load_bad().contains(pv->text);
      }

      void discard_pending(const std::string &why) {
        if (!state_.pending) {
          return;
        }
        BOOST_LOG(info) << "Updater: dropping pending update "sv << state_.pending->version << " ("sv << why << ")"sv;
        auto v = state_.pending->version;
        mutate([](state_t &s) {
          s.pending.reset();
        });
        if (!(state_.rollback && state_.rollback->version == v) && !(state_.previous && state_.previous->version == v)) {
          remove_files(v);
        }
        tray_cleared();
      }

      // ------------------------------------------------------------ check cycle

      /// Apply the newest release list: notify, or fetch/keep/discard the pending update. Returns true if a
      /// different update became pending.
      bool apply_releases(const std::vector<release_t> &releases) {
        const auto bad = load_bad();
        const auto &cur = current_ ? *current_ : *current_any_;
        auto target = select_target(releases, cur, channel_, bad);

        if (mode_ != mode_e::enabled || !auto_install_ok()) {
          const auto avail = target ? target->version.text : ""s;
          if (!avail.empty()) {
            BOOST_LOG(info) << "Updater: update "sv << avail << " available"sv << (mode_ == mode_e::notify ? " (auto_update = notify)"sv : ""sv);
          }
          mutate([&](state_t &s) {
            s.available = avail;
            s.last_result = avail.empty() ? "Up to date" : "Update " + avail + " available";
          });
          set_outcome(avail.empty() ? "up_to_date" : "available");
          return false;
        }

        std::optional<version_t> pending_v;
        if (state_.pending) {
          pending_v = parse_release_version(state_.pending->version);
        }
        switch (decide_pending(pending_v, target ? std::optional {target->version} : std::nullopt, *current_, bad)) {
          case pending_action_e::none:
            set_result("Up to date");
            set_outcome("up_to_date");
            return false;
          case pending_action_e::keep:
            set_outcome("ready");
            set_result("Update " + state_.pending->version + " ready; installs at the next safe moment");
            return false;
          case pending_action_e::discard:
            discard_pending("no longer the newest eligible release");
            set_result("Up to date");
            set_outcome("up_to_date");
            return false;
          case pending_action_e::fetch:
            break;
        }

        auto ref = download_verified(*target);
        if (!ref) {
          set_outcome("error");
          return false;
        }
        if (state_.pending && state_.pending->version != ref->version) {
          discard_pending("superseded by " + ref->version);
        }
        mutate([&](state_t &s) {
          pending_t p;
          static_cast<file_ref_t &>(p) = *ref;
          p.ready_since = now_epoch();
          s.pending = p;
          s.last_result = "Update " + ref->version + " ready; installs at the next safe moment";
        });
        set_outcome("ready");
        // service_notices() notifies once the rollback copy makes the update installable.
        ensure_rollback(releases);
        return true;
      }

      void check_cycle() {
        {
          std::lock_guard lg {mutex_};
          checking_ = true;
          check_requested_ = false;  // this check serves any pending request
          check_outcome_.clear();
        }
        if (auto releases = fetch_releases()) {
          apply_releases(*releases);
          if (state_.pending && mode_ == mode_e::enabled && auto_install_ok()) {
            ensure_rollback(*releases);
          }
        }
        bool tell_tray = false;
        std::string outcome;
        {
          std::lock_guard lg {mutex_};
          checking_ = false;
          tell_tray = tray_wants_result_;
          tray_wants_result_ = false;
          outcome = check_outcome_;
        }
        if (tell_tray) {
          report_to_tray(outcome);
        }
      }

      /// A verified update is pending and has a verified rollback copy, so it can be installed.
      bool installable() const {
        return auto_install_ok() && state_.pending && state_.rollback && current_ && state_.rollback->version == current_->text;
      }

      /// Result of a check started from the tray.
      void report_to_tray(const std::string &outcome) {
        if (outcome == "ready" && state_.pending) {
          if (!installable()) {
            tray_message("An update was downloaded but can't be installed yet. See the web UI.");
          } else if (state_.pending->ready_shown != 0) {
            reshow_ready_ = true;  // asked again: service_notices() shows it
          }
        } else if (outcome == "up_to_date") {
          tray_message("apollo-lts is up to date.");
        } else if (outcome == "available") {
          tray_message("apollo-lts " + state_.available + " is available. It was not downloaded.");
        } else {
          tray_message("The update check failed. See the log or the web UI.");
        }
      }

      // ------------------------------------------------------------ install

      bool countdown(safe_moment_e why) {
        const auto params = safe_params_t {};
        BOOST_LOG(info) << "Updater: safe moment ("sv << (why == safe_moment_e::startup ? "startup"sv : "idle"sv) << "); installing "sv << state_.pending->version << " in "sv << params.countdown.count() << " s unless a client connects or local input is detected"sv;
        const auto begin = std::chrono::steady_clock::now();
        while (true) {
          if (!sleep_for(1s)) {
            return false;
          }
          {
            std::lock_guard lg {mutex_};
            if (install_requested_) {
              return false;  // "update now" clicked: the main loop takes the manual path
            }
            if (check_requested_) {
              return false;  // "check now" clicked: check first; the countdown can start again afterwards
            }
          }
          const auto elapsed = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - begin);
          if (!countdown_may_continue(sample(), elapsed)) {
            BOOST_LOG(info) << "Updater: install postponed (activity detected)"sv;
            return false;
          }
          if (elapsed >= params.countdown) {
            return true;
          }
        }
      }

      /// Re-check, re-verify and launch the helper. Returns true if the helper was started.
      bool try_install(bool manual) {
        if (!state_.pending) {
          return false;
        }
        // Right before installing: is the pending version still the newest eligible one?
        if (auto releases = fetch_releases()) {
          const bool changed = apply_releases(*releases);
          if (!state_.pending || (changed && !manual)) {
            return false;  // discarded, or superseded: install the newer one at the next safe moment
          }
          if (!ensure_rollback(*releases)) {
            return false;
          }
        } else {
          if (!pending_allowed_offline()) {
            discard_pending("not eligible any more (channel or bad list)");
            return false;
          }
          BOOST_LOG(info) << "Updater: re-check failed; installing the already verified "sv << state_.pending->version << " anyway"sv;
        }
        if (!state_.rollback || state_.rollback->version != current_->text) {
          BOOST_LOG(warning) << "Updater: no verified rollback copy of "sv << current_->text << "; not installing"sv;
          return false;
        }
        if (!reverify(*state_.rollback)) {
          mutate([](state_t &s) {
            s.rollback.reset();
          });
          return false;
        }
        if (!reverify(*state_.pending)) {
          discard_pending("stored files failed re-verification");
          return false;
        }
        if (!manual && rtsp_stream::session_count() > 0) {
          return false;
        }

        const auto pending = *state_.pending;
        const auto rollback = *state_.rollback;
        const auto script = dir_ / "update-helper.ps1";
        if (!write_file_atomic(script, HELPER_SCRIPT)) {
          BOOST_LOG(warning) << "Updater: cannot write the update helper; not installing"sv;
          return false;
        }
        std::error_code ec;
        fs::remove(dir_ / "helper-result.txt", ec);
        mutate([&](state_t &s) {
          s.install_attempts = s.installing == pending.version ? s.install_attempts + 1 : 1;
          s.installing = pending.version;
          s.last_result = "Installing " + pending.version;
        });

        const auto port = std::to_wstring(net::map_port(confighttp::PORT_HTTPS));
        auto w = [](const std::string &s) {
          return std::wstring(s.begin(), s.end());  // ASCII only: validated versions, hex, our own paths
        };
        const std::vector<std::wstring> args {
          L"-Dir", dir_.wstring(),
          L"-NewInstaller", installer_path(pending.version).wstring(),
          L"-NewSha256", w(pending.sha256),
          L"-NewVersion", w(pending.version),
          L"-RollbackInstaller", installer_path(rollback.version).wstring(),
          L"-RollbackSha256", w(rollback.sha256),
          L"-RollbackVersion", w(rollback.version),
          L"-Port", port,
        };
        std::string error;
        if (!platform::launch_helper(script, args, dir_, error)) {
          BOOST_LOG(warning) << "Updater: "sv << error << "; not installing"sv;
          mutate([&](state_t &s) {
            s.install_attempts = (std::max)(0, s.install_attempts - 1);
            if (s.install_attempts == 0) {
              s.installing.clear();
            }
            s.last_result = "Install of " + pending.version + " could not start: " + error;
          });
          return false;
        }
        BOOST_LOG(info) << "Updater: installing "sv << pending.version << " (rollback copy: "sv << rollback.version << "); the service will restart"sv;
        installing_now_ = true;
        return true;
      }

      /// After a launched install: normally the installer stops this process. If it doesn't, find out why.
      void wait_for_helper() {
        const auto deadline = std::chrono::steady_clock::now() + HELPER_TIMEOUT;
        while (std::chrono::steady_clock::now() < deadline) {
          if (!sleep_for(10s)) {
            return;
          }
          std::lock_guard lg {mutex_};
          install_requested_ = false;
        }
        const auto result = first_line(read_file(dir_ / "helper-result.txt", 4096));
        BOOST_LOG(warning) << "Updater: the install did not restart the service (helper: "sv << (result.empty() ? "no result"s : result) << ")"sv;
        installing_now_ = false;
        post_install_bookkeeping();
      }

      /// Outcome of the last launched install, as seen by the version now running.
      void post_install_bookkeeping() {
        if (state_.installing.empty()) {
          return;
        }
        const auto x = state_.installing;
        const auto helper = first_line(read_file(dir_ / "helper-result.txt", 4096));
        const auto bad = load_bad();
        if (current_ && current_->text == x) {
          BOOST_LOG(info) << "Updater: update to "sv << x << " applied"sv;
          mutate([&](state_t &s) {
            if (s.pending && s.pending->version == x) {
              if (s.rollback && s.rollback->version != x) {
                s.previous = s.rollback;
              }
              s.rollback = static_cast<file_ref_t>(*s.pending);
            }
            s.pending.reset();
            s.installing.clear();
            s.install_attempts = 0;
            s.last_result = "Updated to " + x;
          });
          return;
        }
        if (bad.contains(x)) {
          BOOST_LOG(warning) << "Updater: "sv << x << " failed its health check and was rolled back; it will not be retried (helper: "sv << helper << ")"sv;
          mutate([&](state_t &s) {
            s.installing.clear();
            s.install_attempts = 0;
            s.last_result = "Update " + x + " failed and was rolled back; it will not be retried";
          });
          discard_pending("marked bad");
          return;
        }
        if (state_.install_attempts >= MAX_INSTALL_ATTEMPTS) {
          BOOST_LOG(warning) << "Updater: install of "sv << x << " did not complete after "sv << state_.install_attempts << " attempts (helper: "sv << helper << "); marking it bad"sv;
          add_bad(x);
          mutate([&](state_t &s) {
            s.installing.clear();
            s.install_attempts = 0;
            s.last_result = "Update " + x + " could not be installed; it will not be retried";
          });
          discard_pending("marked bad");
          return;
        }
        BOOST_LOG(warning) << "Updater: install of "sv << x << " did not complete (helper: "sv << (helper.empty() ? "no result"s : helper) << "); will retry"sv;
        set_result("Install of " + x + " did not complete; will retry");
      }

      /// Keep only the installers we may still need: pending, rollback copy, previous version.
      void cleanup_files() {
        std::set<std::string> keep;
        if (state_.pending) {
          keep.insert(state_.pending->version);
        }
        if (state_.rollback) {
          keep.insert(state_.rollback->version);
        }
        if (state_.previous) {
          keep.insert(state_.previous->version);
        }
        static const std::regex pattern {R"(^Apollo-(.+)\.exe(\.sig|\.part)?$)"};
        std::error_code ec;
        for (const auto &entry : fs::directory_iterator(dir_, ec)) {
          const auto name = entry.path().filename().string();
          std::smatch m;
          if (!std::regex_match(name, m, pattern)) {
            continue;
          }
          if (m[2] == ".part" || !keep.contains(m[1].str())) {
            std::error_code ec2;
            fs::remove(entry.path(), ec2);
          }
        }
      }

      void write_marker() {
        std::string error;
        auto dir = platform::secure_updates_dir(false, error);
        if (!dir) {
          return;  // no updater directory: nothing is waiting for the marker
        }
        if (!write_file_atomic(*dir / "applied.txt", std::string(PROJECT_VERSION) + "\n")) {
          BOOST_LOG(warning) << "Updater: could not write applied.txt"sv;
        }
      }

      /**
       * Called on every main loop iteration: keep the tray menu item up to date, and show the notification that is
       * due. A notification that can't be shown now stays due and is retried; nothing is recorded as shown before
       * the tray accepted it.
       */
      void service_notices() {
#if defined SUNSHINE_TRAY && SUNSHINE_TRAY >= 1
        if (mode_ != mode_e::enabled || !auto_install_ok() || !state_.pending) {
          return;
        }
        const auto version = state_.pending->version;
        if (menu_version_ != version) {
          if (const auto why = system_tray::update_tray_update_menu(version); why.empty()) {
            menu_version_ = version;
            BOOST_LOG(info) << "Updater: tray menu item \"Update now ("sv << version << ")\" set"sv;
          } else if (menu_log_.should_log(version + why)) {
            BOOST_LOG(info) << "Updater: tray menu item for "sv << version << " not set: "sv << why;
          }
        }

        notice_inputs_t in;
        in.mode = mode_;
        in.installable = installable();
        in.ready_owed = state_.pending->ready_shown == 0 || reshow_ready_;
        in.now = std::chrono::system_clock::now();
        in.waiting_since = from_epoch((std::max)(state_.pending->ready_since, state_.pending->ready_shown));
        if (state_.pending->last_reminder) {
          in.last_reminder = from_epoch(state_.pending->last_reminder);
        }
        const auto notice = due_notice(in);
        if (notice == notice_e::none) {
          return;
        }
        const bool reminder = notice == notice_e::reminder;
        const auto what = (reminder ? "update reminder ("s : "update ready ("s) + version + ")";
        if (const auto why = system_tray::update_tray_update_ready(version, reminder); !why.empty()) {
          if (notice_log_.should_log(what + why)) {
            BOOST_LOG(info) << "Updater: notification failed: "sv << what << ": "sv << why << "; will retry"sv;
          }
          return;
        }
        BOOST_LOG(info) << "Updater: notification shown: "sv << what;
        notice_log_.reset();
        reshow_ready_ = false;
        mutate([reminder](state_t &s) {
          if (reminder) {
            s.pending->last_reminder = now_epoch();
          } else {
            s.pending->ready_shown = now_epoch();
          }
        });
#endif
      }

      // ------------------------------------------------------------ main loop

      void run() {
        // Health marker for the update helper: this version started and stayed up.
        if (!sleep_for(MARKER_DELAY)) {
          return;
        }
        write_marker();
        if (!current_any_) {
          BOOST_LOG(info) << "Updater: not checking for updates"sv;
          return;
        }
        if (mode_ == mode_e::disabled) {
          BOOST_LOG(info) << "Updater: not checking for updates (auto_update = disabled)"sv;
          // Only a manual check wakes us. Until then, don't touch the updates directory.
          std::unique_lock lk {mutex_};
          cv_.wait(lk, [this]() {
            return stop_ || check_requested_;
          });
          if (stop_) {
            return;
          }
        }

        std::string error;
        auto dir = platform::secure_updates_dir(true, error);
        if (!dir) {
          BOOST_LOG(warning) << "Updater: "sv << error << "; auto-update is off"sv;
          bool tell_tray = false;
          {
            std::lock_guard lg {mutex_};
            blocked_reason_ = "updates directory unusable: " + error;
            check_outcome_ = checking_ ? "error" : "";
            tell_tray = tray_wants_result_;
          }
          if (tell_tray) {
            tray_message("The update check failed. See the log or the web UI.");
          }
          return;
        }
        dir_ = *dir;
        load_state();
        if (current_) {
          post_install_bookkeeping();
        }
        if (mode_ != mode_e::enabled || !auto_install_ok()) {
          discard_pending("auto-install is off");
        } else if (state_.pending) {
          if (!pending_allowed_offline()) {
            discard_pending("already installed, wrong channel or marked bad");
          }
        }
        cleanup_files();

        std::mt19937_64 rng {std::random_device {}()};
        std::uniform_real_distribution<double> unit {0.0, 1.0};
        auto next_check = start_time_ + FIRST_CHECK_DELAY;
        int startup_attempts = 0;
        auto next_auto_attempt = std::chrono::steady_clock::time_point {};

        while (!stopping()) {
          bool check_now = false;
          {
            std::lock_guard lg {mutex_};
            check_now = check_requested_;
          }
          if (check_now) {
            check_cycle();
            if (mode_ != mode_e::disabled) {
              next_check = std::chrono::steady_clock::now() + next_check_delay(unit(rng));
            }
          }

          bool manual = false;
          {
            std::lock_guard lg {mutex_};
            manual = install_requested_;
            install_requested_ = false;
          }
          const bool can_install = mode_ == mode_e::enabled && auto_install_ok() && state_.pending;
          if (manual && can_install) {
            if (try_install(true)) {
              wait_for_helper();
              continue;
            }
          } else if (can_install && std::chrono::steady_clock::now() >= next_auto_attempt) {
            const auto in = sample();
            const auto moment = evaluate_safe_moment(in);
            const bool go = moment == safe_moment_e::idle || (moment == safe_moment_e::startup && startup_attempts < MAX_STARTUP_ATTEMPTS);
            if (go) {
              if (moment == safe_moment_e::startup) {
                ++startup_attempts;
              }
              if (countdown(moment)) {
                if (try_install(false)) {
                  wait_for_helper();
                  continue;
                }
                next_auto_attempt = std::chrono::steady_clock::now() + RETRY_BACKOFF;
              }
            }
          }

          if (mode_ != mode_e::disabled && std::chrono::steady_clock::now() >= next_check) {
            check_cycle();
            next_check = std::chrono::steady_clock::now() + next_check_delay(unit(rng));
          }
          service_notices();

          const auto since_start = std::chrono::steady_clock::now() - start_time_;
          sleep_for(since_start < safe_params_t {}.startup_window_end + 5s ? 1s : 30s, true);
        }
      }

      std::thread thread_;
      std::mutex mutex_;
      std::condition_variable cv_;
      bool stop_ = false;
      bool install_requested_ = false;
      bool alive_ = false;  ///< The thread is running.
      bool checking_ = false;  ///< A check is queued or running.
      bool check_requested_ = false;  ///< A manual check is queued.
      bool tray_wants_result_ = false;
      std::string check_outcome_;
      std::string menu_version_;  ///< Version the tray menu item was set for. Updater thread only, like the next three.
      bool reshow_ready_ = false;  ///< A tray check asks to see the "ready" notification again.
      deferral_log_t menu_log_;
      deferral_log_t notice_log_;
      std::optional<std::chrono::steady_clock::time_point> last_forced_check_;
      std::atomic<bool> installing_now_ {false};
      state_t state_;  ///< Written only by the updater thread (under mutex_); read by status().
      fs::path dir_;
      std::optional<version_t> current_;  ///< Running version, if it is a release version.
      std::optional<version_t> current_any_;  ///< Running version as any SemVer (dev builds).
      mode_e mode_ = mode_e::enabled;
      channel_e channel_ = channel_e::stable;
      std::string blocked_reason_;
      std::chrono::steady_clock::time_point start_time_;
      bool client_connected_since_start_ = false;
    };

    updater_t &instance() {
      static updater_t u;
      return u;
    }
  }  // namespace

  void start() {
    instance().start();
  }

  void stop() {
    instance().stop();
  }

  nlohmann::json status() {
    return instance().status();
  }

  install_now_e request_install_now(bool confirmed_streaming) {
    return instance().request_install_now(confirmed_streaming);
  }

  check_request_t request_check_now(bool from_tray) {
    return instance().request_check_now(from_tray);
  }

  void tray_check_now() {
    const auto r = request_check_now(true);
    switch (r.result) {
      case check_now_e::started:
      case check_now_e::in_progress:
        break;  // the result is shown when the check ends
      case check_now_e::throttled:
        tray_message("Please wait " + std::to_string(r.retry_after.count()) + " s before checking again.");
        break;
      case check_now_e::unavailable:
        tray_message("Update checks are not available right now.");
        break;
    }
  }

  void tray_install_now() {
    std::thread([]() {
      auto r = request_install_now(false);
      if (r == install_now_e::needs_confirmation) {
        if (platform::confirm_dialog("Apollo update", "A stream is active and will disconnect. Update anyway?")) {
          r = request_install_now(true);
        } else {
          BOOST_LOG(info) << "Updater: \"update now\" cancelled by the user"sv;
          return;
        }
      }
      if (r != install_now_e::started) {
        BOOST_LOG(info) << "Updater: \"update now\" ignored (no verified update pending or auto-install unavailable)"sv;
      }
    }).detach();
  }
}  // namespace updater
