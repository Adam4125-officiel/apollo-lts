/**
 * @file src/updater/signature.h
 * @brief apollo-lts: release signature verification (Ed25519 via OpenSSL EVP) for the auto-updater.
 *
 * Signed message (exact ASCII bytes, each line ends with "\n"):
 *
 *     apollo-lts-update-sig-v1
 *     sha256=<64 lowercase hex chars of SHA-256(Apollo.exe)>
 *     version=<X.Y.Z or X.Y.Z-rc.N, without "v">
 *     channel=<stable|rc>
 *
 * `Apollo.exe.sig` holds the 64-byte Ed25519 signature as 128 lowercase hex chars, optionally followed by one
 * newline. See docs/lts/FEATURE-auto-update.md.
 */
#pragma once

// standard includes
#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace updater {
  using pubkey_t = std::array<std::uint8_t, 32>;
  using signature_t = std::array<std::uint8_t, 64>;

  /// Build the exact message that is signed for a release.
  std::string build_signed_message(std::string_view sha256_hex, std::string_view version, std::string_view channel);

  /// Decode exactly `N` bytes of lowercase or uppercase hex (no separators).
  template<std::size_t N>
  std::optional<std::array<std::uint8_t, N>> decode_hex(std::string_view hex);

  /// Parse the content of an `Apollo.exe.sig` file (strict: 128 hex chars, optional trailing "\n" or "\r\n").
  std::optional<signature_t> parse_signature_file(std::string_view content);

  /// The trusted keys embedded at build time (primary first, then recovery). Empty if a key fails to decode.
  std::vector<pubkey_t> embedded_pubkeys();

  /// Verify one Ed25519 signature. Only an OpenSSL result of exactly 1 counts as valid.
  bool verify_ed25519(const pubkey_t &key, std::string_view message, const signature_t &sig);

  struct verify_result_t {
    bool ok = false;
    int key_index = -1;  ///< Index into the trusted key list that verified the signature.
    std::string error;
  };

  /**
   * @brief Verify a release signature against a list of trusted keys.
   * @param sha256_hex SHA-256 of the installer, computed locally (lowercase hex).
   * @param version The version the release claims (validated by the caller).
   * @param channel The channel derived from that version.
   * @param sig_file_content Raw content of the downloaded `.sig` file.
   * @param trusted The trusted keys; any one of them may have signed.
   */
  verify_result_t verify_release(std::string_view sha256_hex, std::string_view version, std::string_view channel, std::string_view sig_file_content, const std::vector<pubkey_t> &trusted);

  /// SHA-256 of a byte string, lowercase hex.
  std::string sha256_hex(std::string_view data);

  /// SHA-256 of a file, lowercase hex, or nullopt on read error.
  std::optional<std::string> sha256_file_hex(const std::filesystem::path &path);

  /**
   * @brief Find the hash for `file_name` in a `SHA256SUMS.txt` produced by `sha256sum` ("<hex>  <name>" or
   * "<hex> *<name>"). Returns the lowercase hex, or nullopt if absent, malformed or listed twice.
   */
  std::optional<std::string> find_sha256sum(std::string_view sums_content, std::string_view file_name);
}  // namespace updater
