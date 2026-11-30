/**
 * @file tests/unit/test_updater.cpp
 * @brief apollo-lts: tests for the auto-updater's pure logic (src/updater/version.*, signature.*, policy.*).
 */
#include "../tests_common.h"

#include <memory>

#include <openssl/evp.h>
#include <src/update_pubkeys.h>
#include <src/updater/policy.h>
#include <src/updater/signature.h>
#include <src/updater/version.h>

using namespace std::literals;
using namespace updater;

namespace {
  version_t V(std::string_view s) {
    auto v = parse_semver(s);
    EXPECT_TRUE(v.has_value()) << s;
    return v.value_or(version_t {});
  }

  /// Throwaway Ed25519 key generated at test time (no private key is ever committed).
  struct test_key_t {
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> pkey {nullptr, EVP_PKEY_free};
    pubkey_t pub {};

    test_key_t() {
      std::unique_ptr<EVP_PKEY_CTX, decltype(&EVP_PKEY_CTX_free)> ctx {EVP_PKEY_CTX_new_id(EVP_PKEY_ED25519, nullptr), EVP_PKEY_CTX_free};
      EVP_PKEY *raw = nullptr;
      if (!ctx || EVP_PKEY_keygen_init(ctx.get()) != 1 || EVP_PKEY_keygen(ctx.get(), &raw) != 1) {
        ADD_FAILURE() << "keygen failed";
        return;
      }
      pkey.reset(raw);
      std::size_t len = pub.size();
      if (EVP_PKEY_get_raw_public_key(raw, pub.data(), &len) != 1 || len != pub.size()) {
        ADD_FAILURE() << "get_raw_public_key failed";
      }
    }

    /// Signature as the content of an Apollo.exe.sig file.
    std::string sign(std::string_view message) const {
      std::unique_ptr<EVP_MD_CTX, decltype(&EVP_MD_CTX_free)> ctx {EVP_MD_CTX_new(), EVP_MD_CTX_free};
      signature_t sig {};
      std::size_t len = sig.size();
      if (EVP_DigestSignInit(ctx.get(), nullptr, nullptr, nullptr, pkey.get()) != 1 ||
          EVP_DigestSign(ctx.get(), sig.data(), &len, reinterpret_cast<const unsigned char *>(message.data()), message.size()) != 1) {
        ADD_FAILURE() << "sign failed";
      }
      static constexpr char digits[] = "0123456789abcdef";
      std::string hex;
      for (auto b : sig) {
        hex.push_back(digits[b >> 4]);
        hex.push_back(digits[b & 0xF]);
      }
      return hex + "\n";
    }
  };

  release_t make_release(const std::string &tag, bool draft = false) {
    const std::string base = "https://github.com/Adam4125-officiel/apollo-lts/releases/download/" + tag + "/";
    return release_t {tag, draft, {{"Apollo.exe", base + "Apollo.exe", 40'000'000}, {"Apollo.exe.sig", base + "Apollo.exe.sig", 129}, {"SHA256SUMS.txt", base + "SHA256SUMS.txt", 200}, {"Apollo.zip", base + "Apollo.zip", 40'000'000}}};
  }
}  // namespace

// ---------------------------------------------------------------- version compare

TEST(UpdaterVersion, OrdersPreReleasesBeforeReleases) {
  EXPECT_LT(compare(V("1.0.0-rc.2"), V("1.0.0")), 0);
  EXPECT_LT(compare(V("1.0.0"), V("1.0.1")), 0);
  EXPECT_LT(compare(V("1.0.0-rc.2"), V("1.0.1")), 0);
  EXPECT_LT(compare(V("1.0.0-rc.9"), V("1.0.0-rc.10")), 0);  // numeric, not lexical
  EXPECT_LT(compare(V("1.0.0-rc.1"), V("1.0.0-rc.2")), 0);
  EXPECT_LT(compare(V("0.4.6"), V("1.0.0-rc.1")), 0);
  EXPECT_LT(compare(V("1.9.9"), V("1.10.0")), 0);
  EXPECT_EQ(compare(V("1.0.0-rc.2"), V("1.0.0-rc.2")), 0);
  EXPECT_EQ(compare(V("1.0.0+build.5"), V("1.0.0")), 0);
  EXPECT_GT(compare(V("2.0.0"), V("1.99.99")), 0);
  // SemVer spec example ordering.
  EXPECT_LT(compare(V("1.0.0-alpha"), V("1.0.0-alpha.1")), 0);
  EXPECT_LT(compare(V("1.0.0-alpha.1"), V("1.0.0-alpha.beta")), 0);
  EXPECT_LT(compare(V("1.0.0-beta.11"), V("1.0.0-rc.1")), 0);
  // Dev builds of 1.0.0 sort below its release candidates.
  EXPECT_LT(compare(V("1.0.0-dev.0-gabc1234"), V("1.0.0-rc.1")), 0);
}

TEST(UpdaterVersion, RejectsInvalidSemver) {
  for (auto s : {"", "1", "1.0", "1.0.0.0", "01.0.0", "1.0.0-", "1.0.0-rc..1", "1.0.0-rc.01", "v1.0.0", " 1.0.0", "1.0.0 ", "1.0.0-rc_1", "9999999999.0.0"}) {
    EXPECT_FALSE(parse_semver(s).has_value()) << s;
  }
}

TEST(UpdaterVersion, StrictReleaseTags) {
  EXPECT_TRUE(parse_release_tag("v1.0.0").has_value());
  EXPECT_TRUE(parse_release_tag("v1.0.0-rc.2").has_value());
  EXPECT_EQ(parse_release_tag("v1.0.0-rc.2")->text, "1.0.0-rc.2");
  for (auto s : {"1.0.0", "v1.0.0-beta.1", "v1.0.0-rc", "v1.0.0-rc.2.1", "v1.0.0-rc.2-test", "v1.0.0+x", "v1.0.0-dev.0-gabc", "vv1.0.0", "v1.0.0/../x", "v01.0.0"}) {
    EXPECT_FALSE(parse_release_tag(s).has_value()) << s;
  }
  EXPECT_EQ(channel_of(*parse_release_tag("v1.0.0-rc.2")), "rc");
  EXPECT_EQ(channel_of(*parse_release_tag("v1.0.0")), "stable");
}

// ---------------------------------------------------------------- signatures

TEST(UpdaterSignature, MessageFormatIsExact) {
  EXPECT_EQ(build_signed_message(std::string(64, 'a'), "1.0.1", "stable"), "apollo-lts-update-sig-v1\nsha256=" + std::string(64, 'a') + "\nversion=1.0.1\nchannel=stable\n");
}

TEST(UpdaterSignature, GoodSignatureVerifies) {
  test_key_t key;
  const auto sha = sha256_hex("installer bytes");
  const auto sig = key.sign(build_signed_message(sha, "1.0.1", "stable"));
  auto r = verify_release(sha, "1.0.1", "stable", sig, {key.pub});
  EXPECT_TRUE(r.ok) << r.error;
  EXPECT_EQ(r.key_index, 0);
  // CRLF line ending in the .sig file is tolerated.
  EXPECT_TRUE(verify_release(sha, "1.0.1", "stable", sig.substr(0, 128) + "\r\n", {key.pub}).ok);
}

TEST(UpdaterSignature, BadSignatureIsRejected) {
  test_key_t key;
  const auto sha = sha256_hex("installer bytes");
  auto sig = key.sign(build_signed_message(sha, "1.0.1", "stable"));
  sig[10] = sig[10] == '0' ? '1' : '0';
  EXPECT_FALSE(verify_release(sha, "1.0.1", "stable", sig, {key.pub}).ok);
  // Tampered installer: different hash.
  const auto good = key.sign(build_signed_message(sha, "1.0.1", "stable"));
  EXPECT_FALSE(verify_release(sha256_hex("installer bytes!"), "1.0.1", "stable", good, {key.pub}).ok);
  // Malformed files.
  for (auto s : {""s, "zz"s, good.substr(0, 127), good.substr(0, 128) + "\n\n", " " + good, good.substr(0, 128) + "00"}) {
    EXPECT_FALSE(verify_release(sha, "1.0.1", "stable", s, {key.pub}).ok) << s;
  }
  // Uppercase hex is not the canonical format.
  std::string upper = good;
  for (auto &c : upper) {
    c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
  }
  EXPECT_FALSE(verify_release(sha, "1.0.1", "stable", upper, {key.pub}).ok);
}

TEST(UpdaterSignature, WrongVersionIsRejected) {
  test_key_t key;
  const auto sha = sha256_hex("installer bytes");
  const auto sig = key.sign(build_signed_message(sha, "1.0.0", "stable"));
  EXPECT_FALSE(verify_release(sha, "1.0.1", "stable", sig, {key.pub}).ok);  // replay of an old signed installer as newer
}

TEST(UpdaterSignature, WrongChannelIsRejected) {
  test_key_t key;
  const auto sha = sha256_hex("installer bytes");
  const auto sig = key.sign(build_signed_message(sha, "1.0.1", "rc"));
  EXPECT_FALSE(verify_release(sha, "1.0.1", "stable", sig, {key.pub}).ok);  // an RC can't pass as stable
  EXPECT_FALSE(verify_release(sha, "1.0.1", "bogus", sig, {key.pub}).ok);
}

TEST(UpdaterSignature, WrongKeyIsRejected) {
  test_key_t key, other;
  const auto sha = sha256_hex("installer bytes");
  const auto sig = key.sign(build_signed_message(sha, "1.0.1", "stable"));
  EXPECT_FALSE(verify_release(sha, "1.0.1", "stable", sig, {other.pub}).ok);
  EXPECT_FALSE(verify_release(sha, "1.0.1", "stable", sig, {}).ok);
}

TEST(UpdaterSignature, RecoveryKeyIsAccepted) {
  test_key_t primary, recovery;
  const auto sha = sha256_hex("installer bytes");
  const auto sig = recovery.sign(build_signed_message(sha, "1.1.0", "stable"));
  auto r = verify_release(sha, "1.1.0", "stable", sig, {primary.pub, recovery.pub});
  EXPECT_TRUE(r.ok) << r.error;
  EXPECT_EQ(r.key_index, 1);
}

TEST(UpdaterSignature, ScriptCrossCheckVector) {
  // Produced by scripts/lts/sign-release.sh with a throwaway key whose private half was destroyed.
  // Proves the shell signer and this verifier agree on the message format.
  const auto pub = decode_hex<32>("f07eccfa37c1d2544539ef221c172b5eb69063e7a8012799c4a20c2c41e314a3");
  ASSERT_TRUE(pub.has_value());
  const auto sha = sha256_hex("apollo-lts cross-check installer\n");
  EXPECT_EQ(sha, "4748101d6a70d4571e062e3d0636ac8894d3e56d1fc23e654b7812fcbeee5402");
  const std::string sig_rc = "525b057634e2b85e8c901a1af503fa52a9cc686cce890a37e9b35ebf599df206136cc2633cdb3143144729ca6f022b629e8e06e65985d67421df1c632bbd0c08\n";
  const std::string sig_stable = "4cae0442c353a1e1c39bcdaf04ff8da483cd90adb7b6becaa41a3aae5697db94ee3bc4187d8fe8329ab6ebbd5c8ad0c9e0abbd74b52638b9f5345e8081e0020d\n";
  EXPECT_TRUE(verify_release(sha, "1.2.3-rc.4", "rc", sig_rc, {*pub}).ok);
  EXPECT_TRUE(verify_release(sha, "1.2.3", "stable", sig_stable, {*pub}).ok);
  EXPECT_FALSE(verify_release(sha, "1.2.3", "stable", sig_rc, {*pub}).ok);
  EXPECT_FALSE(verify_release(sha, "1.2.3-rc.4", "rc", sig_stable, {*pub}).ok);
}

TEST(UpdaterSignature, EmbeddedKeysAreValid) {
  auto keys = embedded_pubkeys();
  ASSERT_EQ(keys.size(), 2u);
  EXPECT_NE(keys[0], keys[1]);
  EXPECT_EQ(std::string_view(UPDATE_PUBKEY_PRIMARY_HEX).size(), 64u);
  EXPECT_EQ(std::string_view(UPDATE_PUBKEY_RECOVERY_HEX).size(), 64u);
  // Each decodes into a usable OpenSSL Ed25519 key.
  for (const auto &k : keys) {
    std::unique_ptr<EVP_PKEY, decltype(&EVP_PKEY_free)> p {EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, k.data(), k.size()), EVP_PKEY_free};
    EXPECT_TRUE(p != nullptr);
  }
}

TEST(UpdaterSignature, Sha256Sums) {
  const std::string a(64, 'a'), b(64, 'B');
  const std::string sums = a + "  Apollo.exe\n" + b + " *Apollo.zip\r\n";
  EXPECT_EQ(find_sha256sum(sums, "Apollo.exe"), a);
  EXPECT_EQ(find_sha256sum(sums, "Apollo.zip"), std::string(64, 'b'));
  EXPECT_FALSE(find_sha256sum(sums, "Apollo.ex").has_value());
  EXPECT_FALSE(find_sha256sum(sums + a + "  Apollo.exe\n", "Apollo.exe").has_value());  // listed twice
  EXPECT_FALSE(find_sha256sum(std::string(63, 'a') + "   Apollo.exe\n", "Apollo.exe").has_value());
}

// ---------------------------------------------------------------- asset selection

TEST(UpdaterPolicy, ParsesReleasesJson) {
  const auto json = R"([
    {"tag_name": "v1.0.1", "draft": false, "prerelease": false, "assets": [
      {"name": "Apollo.exe", "size": 123, "browser_download_url": "https://github.com/Adam4125-officiel/apollo-lts/releases/download/v1.0.1/Apollo.exe"}]},
    {"tag_name": 5},
    "junk",
    {"tag_name": "v1.0.2"}
  ])";
  auto rel = parse_releases_json(json);
  ASSERT_TRUE(rel.has_value());
  ASSERT_EQ(rel->size(), 2u);
  EXPECT_EQ((*rel)[0].tag, "v1.0.1");
  EXPECT_FALSE((*rel)[0].draft);
  EXPECT_EQ((*rel)[0].assets.size(), 1u);
  EXPECT_TRUE((*rel)[1].draft);  // draft flag missing: treated as draft
  EXPECT_FALSE(parse_releases_json(R"({"message": "API rate limit exceeded"})").has_value());
  EXPECT_FALSE(parse_releases_json("not json").has_value());
}

TEST(UpdaterPolicy, AssetUrlAllowList) {
  EXPECT_TRUE(asset_url_allowed("https://github.com/Adam4125-officiel/apollo-lts/releases/download/v1.0.1/Apollo.exe"));
  EXPECT_FALSE(asset_url_allowed("http://github.com/Adam4125-officiel/apollo-lts/releases/download/v1.0.1/Apollo.exe"));
  EXPECT_FALSE(asset_url_allowed("https://github.com/someone/apollo-lts/releases/download/v1.0.1/Apollo.exe"));
  EXPECT_FALSE(asset_url_allowed("https://github.com.evil.example/Adam4125-officiel/apollo-lts/releases/download/v1/Apollo.exe"));
  EXPECT_FALSE(asset_url_allowed("https://github.com/Adam4125-officiel/apollo-lts/releases/download/../../x"));
  EXPECT_FALSE(asset_url_allowed("https://github.com/Adam4125-officiel/apollo-lts/releases/download/v1/Apollo.exe?x=1"));
}

TEST(UpdaterPolicy, SelectsNewestEligible) {
  const std::vector<release_t> rels {make_release("v1.0.0-rc.2"), make_release("v1.0.0"), make_release("v1.0.1-rc.1"), make_release("v1.0.1"), make_release("v1.0.2-rc.1"), make_release("v0.4.8")};
  auto stable = select_target(rels, V("1.0.0-rc.2"), channel_e::stable, {});
  ASSERT_TRUE(stable.has_value());
  EXPECT_EQ(stable->version.text, "1.0.1");
  EXPECT_EQ(stable->channel, "stable");
  auto rc = select_target(rels, V("1.0.0-rc.2"), channel_e::rc, {});
  ASSERT_TRUE(rc.has_value());
  EXPECT_EQ(rc->version.text, "1.0.2-rc.1");
  EXPECT_EQ(rc->channel, "rc");
  EXPECT_EQ(rc->installer.name, "Apollo.exe");
  EXPECT_EQ(rc->signature.name, "Apollo.exe.sig");
  EXPECT_EQ(rc->sums.name, "SHA256SUMS.txt");
  // Never downgrade or reinstall.
  EXPECT_FALSE(select_target(rels, V("1.0.2-rc.1"), channel_e::rc, {}).has_value());
  EXPECT_FALSE(select_target(rels, V("1.0.1"), channel_e::stable, {}).has_value());
  EXPECT_FALSE(select_target(rels, V("2.0.0"), channel_e::rc, {}).has_value());
}

TEST(UpdaterPolicy, SkipsBadDraftAndIncompleteReleases) {
  auto missing_sig = make_release("v1.0.3");
  missing_sig.assets.erase(missing_sig.assets.begin() + 1);
  auto foreign_url = make_release("v1.0.4");
  foreign_url.assets[0].url = "https://example.com/Apollo.exe";
  auto huge = make_release("v1.0.5");
  huge.assets[0].size = MAX_INSTALLER_SIZE + 1;
  auto dup = make_release("v1.0.6");
  dup.assets.push_back(dup.assets[0]);
  const std::vector<release_t> rels {make_release("v1.0.1"), make_release("v1.0.2"), make_release("v1.0.7", true), missing_sig, foreign_url, huge, dup, make_release("v1.0.8-beta.1"), make_release("latest")};
  auto t = select_target(rels, V("1.0.0"), channel_e::rc, {"1.0.2"});
  ASSERT_TRUE(t.has_value());
  EXPECT_EQ(t->version.text, "1.0.1");  // 1.0.2 is bad; 1.0.3-1.0.8 are unusable
  // A bad version doesn't block newer releases.
  auto rels2 = rels;
  rels2.push_back(make_release("v1.0.9"));
  EXPECT_EQ(select_target(rels2, V("1.0.0"), channel_e::stable, {"1.0.2"})->version.text, "1.0.9");
}

TEST(UpdaterPolicy, FindsRollbackRelease) {
  const std::vector<release_t> rels {make_release("v1.0.0-rc.2"), make_release("v1.0.0")};
  EXPECT_EQ(find_release(rels, V("1.0.0-rc.2"))->version.text, "1.0.0-rc.2");
  EXPECT_FALSE(find_release(rels, V("1.0.0-rc.3")).has_value());
}

TEST(UpdaterPolicy, ParsesModeAndChannel) {
  EXPECT_EQ(parse_mode("enabled"), mode_e::enabled);
  EXPECT_EQ(parse_mode("notify"), mode_e::notify);
  EXPECT_EQ(parse_mode("disabled"), mode_e::disabled);
  EXPECT_FALSE(parse_mode("on").has_value());
  EXPECT_EQ(parse_channel("stable"), channel_e::stable);
  EXPECT_EQ(parse_channel("rc"), channel_e::rc);
  EXPECT_FALSE(parse_channel("beta").has_value());
}

// ---------------------------------------------------------------- superseding

TEST(UpdaterPolicy, SupersedingLogic) {
  const auto cur = V("1.0.0");
  const std::optional<version_t> none;
  EXPECT_EQ(decide_pending(none, none, cur, {}), pending_action_e::none);
  EXPECT_EQ(decide_pending(none, V("1.0.1"), cur, {}), pending_action_e::fetch);
  EXPECT_EQ(decide_pending(V("1.0.1"), V("1.0.1"), cur, {}), pending_action_e::keep);
  // A newer release replaces the pending one (versions may be skipped).
  EXPECT_EQ(decide_pending(V("1.0.1"), V("1.0.3"), cur, {}), pending_action_e::fetch);
  // Pending release withdrawn or marked bad: fall back to the newest eligible one.
  EXPECT_EQ(decide_pending(V("1.0.2"), V("1.0.1"), cur, {}), pending_action_e::fetch);
  EXPECT_EQ(decide_pending(V("1.0.1"), V("1.0.1"), cur, {"1.0.1"}), pending_action_e::fetch);
  // Nothing eligible any more (e.g. channel switched from rc to stable): drop it.
  EXPECT_EQ(decide_pending(V("1.0.1-rc.1"), none, cur, {}), pending_action_e::discard);
  // Already installed (e.g. manual install): pending is stale.
  EXPECT_EQ(decide_pending(V("1.0.0"), none, cur, {}), pending_action_e::discard);
  EXPECT_EQ(decide_pending(V("0.9.0"), V("1.0.1"), cur, {}), pending_action_e::fetch);
}

// ---------------------------------------------------------------- safe moments

TEST(UpdaterPolicy, SafeMomentStartupWindow) {
  safe_inputs_t in;
  in.since_start = 60s;
  in.input_idle = 5s;
  EXPECT_EQ(evaluate_safe_moment(in), safe_moment_e::startup);
  in.since_start = 30s;
  EXPECT_EQ(evaluate_safe_moment(in), safe_moment_e::none);  // too early
  in.since_start = 121s;
  EXPECT_EQ(evaluate_safe_moment(in), safe_moment_e::none);  // window closed, user not idle
  in.since_start = 60s;
  in.client_connected_since_start = true;
  EXPECT_EQ(evaluate_safe_moment(in), safe_moment_e::none);
}

TEST(UpdaterPolicy, SafeMomentIdle) {
  safe_inputs_t in;
  in.since_start = 5h;
  in.client_connected_since_start = true;
  in.input_idle = 31min;
  EXPECT_EQ(evaluate_safe_moment(in), safe_moment_e::idle);
  in.input_idle = 29min;
  EXPECT_EQ(evaluate_safe_moment(in), safe_moment_e::none);
  in.input_idle = std::nullopt;
  EXPECT_EQ(evaluate_safe_moment(in), safe_moment_e::none);  // unknown idle time: fail safe
}

TEST(UpdaterPolicy, NeverWhileStreamingOrAppRunning) {
  safe_inputs_t in;
  in.since_start = 60s;
  in.input_idle = 10h;
  in.stream_sessions = 1;
  EXPECT_EQ(evaluate_safe_moment(in), safe_moment_e::none);
  in.since_start = 5h;
  EXPECT_EQ(evaluate_safe_moment(in), safe_moment_e::none);
  in.stream_sessions = 0;
  in.app_running = true;
  EXPECT_EQ(evaluate_safe_moment(in), safe_moment_e::none);
}

TEST(UpdaterPolicy, CountdownCancelsOnActivity) {
  safe_inputs_t in;
  in.input_idle = 40s;
  EXPECT_TRUE(countdown_may_continue(in, 30s));
  EXPECT_FALSE(countdown_may_continue(in, 50s));  // local input during the countdown
  in.stream_sessions = 1;
  EXPECT_FALSE(countdown_may_continue(in, 1s));  // a client connected
  in.stream_sessions = 0;
  in.app_running = true;
  EXPECT_FALSE(countdown_may_continue(in, 1s));
  in.app_running = false;
  in.input_idle = std::nullopt;
  EXPECT_FALSE(countdown_may_continue(in, 1s));
}

TEST(UpdaterPolicy, ReminderAfterThreeDays) {
  const auto t0 = std::chrono::system_clock::time_point {} + std::chrono::hours(1000);
  EXPECT_FALSE(should_remind(t0 + 71h, t0, std::nullopt));
  EXPECT_TRUE(should_remind(t0 + 72h, t0, std::nullopt));
  EXPECT_FALSE(should_remind(t0 + 100h, t0, t0 + 72h));
  EXPECT_TRUE(should_remind(t0 + 144h, t0, t0 + 72h));
}

TEST(UpdaterPolicy, CheckIntervalJitter) {
  EXPECT_EQ(next_check_delay(0.0), std::chrono::seconds(22h));
  EXPECT_EQ(next_check_delay(0.5), std::chrono::seconds(24h));
  EXPECT_EQ(next_check_delay(1.0), std::chrono::seconds(26h));
  EXPECT_EQ(next_check_delay(7.0), std::chrono::seconds(26h));
}

TEST(UpdaterForcedCheck, RateLimitedToOnePerMinute) {
  using namespace std::chrono_literals;
  const std::chrono::steady_clock::time_point last {1000s};
  EXPECT_EQ(updater::forced_check_wait(std::nullopt, last), 0s);
  EXPECT_EQ(updater::forced_check_wait(last, last), 60s);
  EXPECT_EQ(updater::forced_check_wait(last, last + 1ms), 60s);  // rounded up
  EXPECT_EQ(updater::forced_check_wait(last, last + 59s), 1s);
  EXPECT_EQ(updater::forced_check_wait(last, last + 59999ms), 1s);
  EXPECT_EQ(updater::forced_check_wait(last, last + 60s), 0s);
  EXPECT_EQ(updater::forced_check_wait(last, last + 61s), 0s);
}

TEST(UpdaterNotice, ReadyIsDueUntilShown) {
  using namespace std::chrono_literals;
  updater::notice_inputs_t in;
  in.installable = true;
  in.ready_owed = true;
  in.now = std::chrono::system_clock::time_point {1000h};
  in.waiting_since = in.now;
  EXPECT_EQ(updater::due_notice(in), updater::notice_e::ready);
  in.now += 240h;  // still owed long after: "ready", not also a reminder
  EXPECT_EQ(updater::due_notice(in), updater::notice_e::ready);
  in.ready_owed = false;
  in.waiting_since = in.now;  // shown just now
  EXPECT_EQ(updater::due_notice(in), updater::notice_e::none);
}

TEST(UpdaterNotice, ReminderEveryThreeDaysAfterBeingShown) {
  using namespace std::chrono_literals;
  updater::notice_inputs_t in;
  in.installable = true;
  in.waiting_since = std::chrono::system_clock::time_point {1000h};
  in.now = in.waiting_since + 71h;
  EXPECT_EQ(updater::due_notice(in), updater::notice_e::none);
  in.now = in.waiting_since + 73h;
  EXPECT_EQ(updater::due_notice(in), updater::notice_e::reminder);
  in.last_reminder = in.now;
  in.now += 1h;
  EXPECT_EQ(updater::due_notice(in), updater::notice_e::none);
}

TEST(UpdaterNotice, OnlyEnabledModeAndInstallableUpdatesNotify) {
  updater::notice_inputs_t in;
  in.ready_owed = true;
  EXPECT_EQ(updater::due_notice(in), updater::notice_e::none);  // e.g. no rollback copy yet
  in.installable = true;
  for (const auto mode : {updater::mode_e::notify, updater::mode_e::disabled}) {
    in.mode = mode;
    EXPECT_EQ(updater::due_notice(in), updater::notice_e::none);
  }
}

TEST(UpdaterNotice, OnlyTheAcceptingWindowsStateAllowsNotifications) {
  EXPECT_TRUE(updater::notification_blocker(5).empty());
  for (const int state : {0, 1, 2, 3, 4, 6, 7, 8}) {
    EXPECT_FALSE(updater::notification_blocker(state).empty()) << state;
  }
}

TEST(UpdaterNotice, DeferralIsLoggedOnlyWhenItChanges) {
  updater::deferral_log_t log;
  EXPECT_TRUE(log.should_log("ready: busy"));
  EXPECT_FALSE(log.should_log("ready: busy"));
  EXPECT_TRUE(log.should_log("ready: locked"));
  EXPECT_TRUE(log.should_log("ready: busy"));
  log.reset();
  EXPECT_TRUE(log.should_log("ready: busy"));
}
