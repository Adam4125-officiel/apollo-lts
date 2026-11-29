/**
 * @file tests/unit/test_crypto_client_auth.cpp
 * @brief Test that crypto::cert_chain_t only accepts the exact paired client certificate.
 *
 * apollo-lts: adapted from Sunshine commit 4d768847 (tests/unit/test_crypto.cpp and
 * tests/certificate_test_utils.h) to Apollo's cert_chain_t API (named certificates).
 */
#include "../tests_common.h"

// lib includes
#include <openssl/x509v3.h>

// local includes
#include <src/crypto.h>

namespace {
  crypto::creds_t generate_ca_credentials() {
    auto credentials = crypto::gen_creds("Test Client CA", 2048);
    auto certificate = crypto::x509(credentials.x509);
    auto private_key = crypto::pkey(credentials.pkey);

    util::safe_ptr<BASIC_CONSTRAINTS, BASIC_CONSTRAINTS_free> constraints {BASIC_CONSTRAINTS_new()};
    constraints->ca = 1;
    X509_add1_ext_i2d(certificate.get(), NID_basic_constraints, constraints.get(), 1, X509V3_ADD_DEFAULT);
    X509_sign(certificate.get(), private_key.get(), EVP_sha256());
    credentials.x509 = crypto::pem(certificate);
    return credentials;
  }

  crypto::creds_t generate_derived_leaf(const crypto::creds_t &issuer_credentials) {
    auto credentials = crypto::gen_creds("Test Derived Client", 2048);
    auto certificate = crypto::x509(credentials.x509);
    auto issuer_certificate = crypto::x509(issuer_credentials.x509);
    auto issuer_private_key = crypto::pkey(issuer_credentials.pkey);

    X509_set_issuer_name(certificate.get(), X509_get_subject_name(issuer_certificate.get()));
    X509_sign(certificate.get(), issuer_private_key.get(), EVP_sha256());
    credentials.x509 = crypto::pem(certificate);
    return credentials;
  }
}  // namespace

TEST(CryptoClientAuthTest, CertificateChainRequiresExactPairedIdentity) {
  const auto issuer_credentials = generate_ca_credentials();
  const auto derived_credentials = generate_derived_leaf(issuer_credentials);
  auto paired_certificate = crypto::x509(issuer_credentials.x509);
  auto derived_certificate = crypto::x509(derived_credentials.x509);

  auto named_cert = std::make_shared<crypto::named_cert_t>();
  named_cert->name = "paired";
  named_cert->cert = issuer_credentials.x509;

  crypto::cert_chain_t certificate_chain;
  certificate_chain.add(named_cert);

  crypto::p_named_cert_t matched;
  EXPECT_EQ(certificate_chain.verify(paired_certificate.get(), matched), nullptr);
  EXPECT_EQ(matched, named_cert);

  crypto::p_named_cert_t derived_match;
  EXPECT_NE(certificate_chain.verify(derived_certificate.get(), derived_match), nullptr);
  EXPECT_EQ(derived_match, nullptr);
}

TEST(CryptoClientAuthTest, UnpairedCertificateIsRejected) {
  const auto paired_credentials = crypto::gen_creds("Paired Client", 2048);
  const auto other_credentials = crypto::gen_creds("Other Client", 2048);
  auto other_certificate = crypto::x509(other_credentials.x509);

  auto named_cert = std::make_shared<crypto::named_cert_t>();
  named_cert->cert = paired_credentials.x509;

  crypto::cert_chain_t certificate_chain;
  certificate_chain.add(named_cert);

  crypto::p_named_cert_t matched;
  EXPECT_NE(certificate_chain.verify(other_certificate.get(), matched), nullptr);
  EXPECT_EQ(matched, nullptr);
}
