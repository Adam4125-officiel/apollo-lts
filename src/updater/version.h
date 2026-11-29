/**
 * @file src/updater/version.h
 * @brief apollo-lts: semantic version parsing and ordering for the auto-updater (docs/lts/FEATURE-auto-update.md).
 */
#pragma once

// standard includes
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace updater {
  /**
   * @brief A parsed semantic version. Build metadata (`+...`) is accepted by parse_semver() and ignored.
   */
  struct version_t {
    std::uint32_t major = 0;
    std::uint32_t minor = 0;
    std::uint32_t patch = 0;
    std::vector<std::string> prerelease;  ///< Dot-separated pre-release identifiers, empty for a release.
    std::string text;  ///< Canonical text without build metadata, e.g. "1.0.0-rc.2".

    [[nodiscard]] bool is_prerelease() const {
      return !prerelease.empty();
    }
  };

  /**
   * @brief Parse a SemVer 2.0 version ("1.0.0", "1.0.0-rc.2", "1.0.0-dev.0-gabc1234"). No leading "v".
   * @return The version, or nullopt if the text is not valid SemVer (or a number is out of range).
   */
  std::optional<version_t> parse_semver(std::string_view text);

  /**
   * @brief Compare two versions by SemVer precedence.
   * @return Negative if a < b, 0 if equal, positive if a > b.
   */
  int compare(const version_t &a, const version_t &b);

  /**
   * @brief Strictly parse a release version as published by this fork: "X.Y.Z" or "X.Y.Z-rc.N".
   *
   * This is the only version shape the updater accepts from the network or installs from. Anything else
   * (other pre-release tags, build metadata, leading zeros, whitespace) is rejected.
   */
  std::optional<version_t> parse_release_version(std::string_view text);

  /**
   * @brief Parse a release tag ("v" + parse_release_version()).
   */
  std::optional<version_t> parse_release_tag(std::string_view tag);

  /**
   * @brief Release channel a version belongs to: "rc" for pre-releases, "stable" otherwise.
   */
  std::string channel_of(const version_t &v);
}  // namespace updater
