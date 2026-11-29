/**
 * @file src/updater/signature.cpp
 * @brief apollo-lts: release signature verification (Ed25519 via OpenSSL EVP) for the auto-updater.
 */
// standard includes
#include <fstream>
#include <memory>

// lib includes
#include <openssl/evp.h>

// local includes
#include "signature.h"
#include "src/update_pubkeys.h"

namespace updater {
  namespace {
    int hex_value(char c) {
      if (c >= '0' && c <= '9') {
        return c - '0';
      }
      if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
      }
      if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
      }
      return -1;
    }

    std::string to_hex(const unsigned char *data, std::size_t len) {
      static constexpr char digits[] = "0123456789abcdef";
      std::string out;
      out.reserve(len * 2);
      for (std::size_t i = 0; i < len; ++i) {
        out.push_back(digits[data[i] >> 4]);
        out.push_back(digits[data[i] & 0xF]);
      }
      return out;
    }

    bool is_lower_hex(std::string_view s, std::size_t len) {
      if (s.size() != len) {
        return false;
      }
      for (char c : s) {
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) {
          return false;
        }
      }
      return true;
    }

    struct md_ctx_deleter {
      void operator()(EVP_MD_CTX *ctx) const {
        EVP_MD_CTX_free(ctx);
      }
    };

    struct pkey_deleter {
      void operator()(EVP_PKEY *key) const {
        EVP_PKEY_free(key);
      }
    };
  }  // namespace

  std::string build_signed_message(std::string_view sha256_hex, std::string_view version, std::string_view channel) {
    std::string msg = "apollo-lts-update-sig-v1\n";
    msg += "sha256=";
    msg += sha256_hex;
    msg += "\nversion=";
    msg += version;
    msg += "\nchannel=";
    msg += channel;
    msg += "\n";
    return msg;
  }

  template<std::size_t N>
  std::optional<std::array<std::uint8_t, N>> decode_hex(std::string_view hex) {
    if (hex.size() != N * 2) {
      return std::nullopt;
    }
    std::array<std::uint8_t, N> out {};
    for (std::size_t i = 0; i < N; ++i) {
      int hi = hex_value(hex[2 * i]);
      int lo = hex_value(hex[2 * i + 1]);
      if (hi < 0 || lo < 0) {
        return std::nullopt;
      }
      out[i] = static_cast<std::uint8_t>((hi << 4) | lo);
    }
    return out;
  }

  template std::optional<std::array<std::uint8_t, 32>> decode_hex<32>(std::string_view);
  template std::optional<std::array<std::uint8_t, 64>> decode_hex<64>(std::string_view);

  std::optional<signature_t> parse_signature_file(std::string_view content) {
    if (content.ends_with("\r\n")) {
      content.remove_suffix(2);
    } else if (content.ends_with("\n")) {
      content.remove_suffix(1);
    }
    if (!is_lower_hex(content, 128)) {
      return std::nullopt;
    }
    return decode_hex<64>(content);
  }

  std::vector<pubkey_t> embedded_pubkeys() {
    auto primary = decode_hex<32>(UPDATE_PUBKEY_PRIMARY_HEX);
    auto recovery = decode_hex<32>(UPDATE_PUBKEY_RECOVERY_HEX);
    if (!primary || !recovery) {
      return {};
    }
    return {*primary, *recovery};
  }

  bool verify_ed25519(const pubkey_t &key, std::string_view message, const signature_t &sig) {
    std::unique_ptr<EVP_PKEY, pkey_deleter> pkey {EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, nullptr, key.data(), key.size())};
    if (!pkey) {
      return false;
    }
    std::unique_ptr<EVP_MD_CTX, md_ctx_deleter> ctx {EVP_MD_CTX_new()};
    if (!ctx) {
      return false;
    }
    // Ed25519 is used without a digest (pure EdDSA): md must be NULL.
    if (EVP_DigestVerifyInit(ctx.get(), nullptr, nullptr, nullptr, pkey.get()) != 1) {
      return false;
    }
    const int rc = EVP_DigestVerify(ctx.get(), sig.data(), sig.size(), reinterpret_cast<const unsigned char *>(message.data()), message.size());
    return rc == 1;
  }

  verify_result_t verify_release(std::string_view sha256_hex, std::string_view version, std::string_view channel, std::string_view sig_file_content, const std::vector<pubkey_t> &trusted) {
    verify_result_t result;
    if (!is_lower_hex(sha256_hex, 64)) {
      result.error = "invalid installer hash";
      return result;
    }
    if (version.empty() || (channel != "stable" && channel != "rc")) {
      result.error = "invalid version or channel";
      return result;
    }
    if (trusted.empty()) {
      result.error = "no trusted keys";
      return result;
    }
    auto sig = parse_signature_file(sig_file_content);
    if (!sig) {
      result.error = "malformed signature file";
      return result;
    }
    const auto message = build_signed_message(sha256_hex, version, channel);
    for (std::size_t i = 0; i < trusted.size(); ++i) {
      if (verify_ed25519(trusted[i], message, *sig)) {
        result.ok = true;
        result.key_index = static_cast<int>(i);
        return result;
      }
    }
    result.error = "signature does not match any trusted key for this installer, version and channel";
    return result;
  }

  std::string sha256_hex(std::string_view data) {
    unsigned char md[EVP_MAX_MD_SIZE];
    unsigned int len = 0;
    if (EVP_Digest(data.data(), data.size(), md, &len, EVP_sha256(), nullptr) != 1) {
      return {};
    }
    return to_hex(md, len);
  }

  std::optional<std::string> sha256_file_hex(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
      return std::nullopt;
    }
    std::unique_ptr<EVP_MD_CTX, md_ctx_deleter> ctx {EVP_MD_CTX_new()};
    if (!ctx || EVP_DigestInit_ex(ctx.get(), EVP_sha256(), nullptr) != 1) {
      return std::nullopt;
    }
    std::vector<char> buf(1 << 16);
    while (in) {
      in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
      const auto n = in.gcount();
      if (n > 0 && EVP_DigestUpdate(ctx.get(), buf.data(), static_cast<std::size_t>(n)) != 1) {
        return std::nullopt;
      }
    }
    if (in.bad()) {
      return std::nullopt;
    }
    unsigned char md[EVP_MAX_MD_SIZE];
    unsigned int len = 0;
    if (EVP_DigestFinal_ex(ctx.get(), md, &len) != 1) {
      return std::nullopt;
    }
    return to_hex(md, len);
  }

  std::optional<std::string> find_sha256sum(std::string_view sums_content, std::string_view file_name) {
    std::optional<std::string> found;
    std::size_t start = 0;
    while (start < sums_content.size()) {
      auto end = sums_content.find('\n', start);
      auto line = sums_content.substr(start, end == std::string_view::npos ? std::string_view::npos : end - start);
      start = end == std::string_view::npos ? sums_content.size() : end + 1;
      if (line.ends_with('\r')) {
        line.remove_suffix(1);
      }
      if (line.size() < 66) {
        continue;
      }
      auto hex = line.substr(0, 64);
      if (line[64] != ' ' || (line[65] != ' ' && line[65] != '*')) {
        continue;
      }
      if (line.substr(66) != file_name) {
        continue;
      }
      std::string lower;
      for (char c : hex) {
        if (hex_value(c) < 0) {
          return std::nullopt;
        }
        lower.push_back(static_cast<char>(c >= 'A' && c <= 'F' ? c - 'A' + 'a' : c));
      }
      if (found) {
        return std::nullopt;  // listed twice: ambiguous
      }
      found = lower;
    }
    return found;
  }
}  // namespace updater
