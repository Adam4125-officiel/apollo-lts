/**
 * @file tests/unit/test_pairing_hardening.cpp
 * @brief Test pairing hardening backported from upstream fixes without an advisory.
 *
 * apollo-lts: adapted from Sunshine 0daeb0e35 (duplicate client certificates) and c33f3b46f (abandoned pairing
 * sessions). Apollo keeps the existing entry on re-pairing instead of replacing it, so the duplicate test checks
 * the lookup used for that decision.
 */
#include "../tests_common.h"

// standard includes
#include <chrono>
#include <string>
#include <vector>

// local includes
#include <src/crypto.h>
#include <src/nvhttp.h>

using namespace nvhttp;

namespace {
  crypto::p_named_cert_t named_cert(const std::string &name, const std::string &cert) {
    auto named_cert_p = std::make_shared<crypto::named_cert_t>();
    named_cert_p->name = name;
    named_cert_p->cert = cert;
    return named_cert_p;
  }

  pair_session_t session_in_phase(std::string unique_id, PAIR_PHASE phase) {
    pair_session_t sess;
    sess.client.uniqueID = std::move(unique_id);
    sess.async_insert_pin.salt = "ff5dc6eda99339a8a0793e216c4257c4";
    sess.async_insert_pin.address = "192.0.2.10";
    sess.last_phase = phase;
    return sess;
  }

  class PairingAbandonedSessionTest: public testing::Test {
  protected:
    void SetUp() override {
      expire_pair_sessions(std::chrono::steady_clock::time_point::max());
    }

    void TearDown() override {
      expire_pair_sessions(std::chrono::steady_clock::time_point::max());
    }
  };
}  // namespace

TEST(PairingDuplicateCertificateTest, FindsTheEntryWithTheSameCertificate) {
  const auto first = crypto::gen_creds("Test Client A", 2048);
  const auto second = crypto::gen_creds("Test Client B", 2048);
  std::vector<crypto::p_named_cert_t> devices {named_cert("a", first.x509), named_cert("b", second.x509)};

  EXPECT_EQ(find_named_cert_by_certificate(devices, first.x509), devices[0]);
  EXPECT_EQ(find_named_cert_by_certificate(devices, second.x509), devices[1]);

  // The same certificate re-encoded must still match: the comparison is on the X.509 identity, not the text.
  auto reparsed = crypto::x509(first.x509);
  EXPECT_EQ(find_named_cert_by_certificate(devices, crypto::pem(reparsed)), devices[0]);
}

TEST(PairingDuplicateCertificateTest, UnknownOrInvalidCertificateHasNoMatch) {
  const auto paired = crypto::gen_creds("Test Client A", 2048);
  const auto other = crypto::gen_creds("Test Client C", 2048);
  std::vector<crypto::p_named_cert_t> devices {named_cert("a", paired.x509)};

  EXPECT_EQ(find_named_cert_by_certificate(devices, other.x509), nullptr);
  EXPECT_EQ(find_named_cert_by_certificate(devices, "not a certificate"), nullptr);
  EXPECT_EQ(find_named_cert_by_certificate({}, paired.x509), nullptr);
}

TEST_F(PairingAbandonedSessionTest, InProgressSessionIsEvictedForARetry) {
  std::string pairing_id;
  ASSERT_EQ(insert_pair_session(session_in_phase("client", PAIR_PHASE::GETSERVERCERT), pairing_id), pair_session_insert_e::ADDED);

  std::string retry_id;
  ASSERT_EQ(insert_pair_session(session_in_phase("client", PAIR_PHASE::NONE), retry_id), pair_session_insert_e::ALREADY_EXISTS);

  EXPECT_TRUE(evict_abandoned_pair_session("client"));
  EXPECT_EQ(insert_pair_session(session_in_phase("client", PAIR_PHASE::NONE), retry_id), pair_session_insert_e::ADDED);
  EXPECT_NE(retry_id, pairing_id);
}

TEST_F(PairingAbandonedSessionTest, SessionWaitingForApprovalIsNotEvicted) {
  std::string pairing_id;
  ASSERT_EQ(insert_pair_session(session_in_phase("client", PAIR_PHASE::NONE), pairing_id), pair_session_insert_e::ADDED);

  EXPECT_FALSE(evict_abandoned_pair_session("client"));
  EXPECT_FALSE(evict_abandoned_pair_session("unknown"));

  const auto pending = get_pending_pairings();
  ASSERT_EQ(pending.size(), 1);
  EXPECT_EQ(pending.front().id, pairing_id);
}
