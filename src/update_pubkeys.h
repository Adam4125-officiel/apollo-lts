/**
 * @file src/update_pubkeys.h
 * @brief apollo-lts: Ed25519 public keys trusted by the auto-updater (raw 32-byte keys, lowercase hex).
 *
 * The updater accepts a release signed by either key. See docs/lts/FEATURE-auto-update.md
 * ("Signing & release pipeline", key rotation) before changing this file.
 */
#pragma once

namespace updater {
  /// Primary key: its private half is the `UPDATE_SIGNING_KEY` secret of the GitHub environment `release`.
  inline constexpr const char *UPDATE_PUBKEY_PRIMARY_HEX = "f9e2cd1c122194b5a0c16f19bb40100b7e0bb5439d6483ffb39557d4a6777378";

  /// Recovery key: its private half is held offline by the owner only (rotation releases).
  inline constexpr const char *UPDATE_PUBKEY_RECOVERY_HEX = "81bbe7885b6fa50dc0f2ceb673ebc9c8d1b9a9ac6539365dca5b78dcffd81272";
}  // namespace updater
