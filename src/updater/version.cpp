/**
 * @file src/updater/version.cpp
 * @brief apollo-lts: semantic version parsing and ordering for the auto-updater.
 */
// standard includes
#include <algorithm>
#include <charconv>

// local includes
#include "version.h"

namespace updater {
  namespace {
    bool is_digits(std::string_view s) {
      return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) {
        return c >= '0' && c <= '9';
      });
    }

    bool is_ident_char(char c) {
      return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-';
    }

    /// A numeric component: digits only, no leading zero (except "0"), fits in 32 bits.
    std::optional<std::uint32_t> parse_number(std::string_view s) {
      if (!is_digits(s) || (s.size() > 1 && s[0] == '0') || s.size() > 9) {
        return std::nullopt;
      }
      std::uint32_t value = 0;
      auto [ptr, ec] = std::from_chars(s.data(), s.data() + s.size(), value);
      if (ec != std::errc {} || ptr != s.data() + s.size()) {
        return std::nullopt;
      }
      return value;
    }

    std::vector<std::string_view> split(std::string_view s, char sep) {
      std::vector<std::string_view> parts;
      std::size_t start = 0;
      while (true) {
        auto pos = s.find(sep, start);
        parts.push_back(s.substr(start, pos == std::string_view::npos ? std::string_view::npos : pos - start));
        if (pos == std::string_view::npos) {
          break;
        }
        start = pos + 1;
      }
      return parts;
    }

    int compare_identifier(const std::string &a, const std::string &b) {
      const bool a_num = is_digits(a);
      const bool b_num = is_digits(b);
      if (a_num && b_num) {
        // Compare numerically without overflow: longer (no leading zeros) is bigger.
        if (a.size() != b.size()) {
          return a.size() < b.size() ? -1 : 1;
        }
        return a.compare(b) < 0 ? -1 : (a == b ? 0 : 1);
      }
      if (a_num != b_num) {
        return a_num ? -1 : 1;  // numeric identifiers have lower precedence
      }
      const int c = a.compare(b);
      return c < 0 ? -1 : (c == 0 ? 0 : 1);
    }
  }  // namespace

  std::optional<version_t> parse_semver(std::string_view text) {
    if (text.empty() || text.size() > 128) {
      return std::nullopt;
    }
    if (auto plus = text.find('+'); plus != std::string_view::npos) {
      auto build = text.substr(plus + 1);
      for (auto id : split(build, '.')) {
        if (id.empty() || !std::all_of(id.begin(), id.end(), is_ident_char)) {
          return std::nullopt;
        }
      }
      text = text.substr(0, plus);
    }

    std::string_view core = text;
    std::string_view pre;
    if (auto dash = text.find('-'); dash != std::string_view::npos) {
      core = text.substr(0, dash);
      pre = text.substr(dash + 1);
      if (pre.empty()) {
        return std::nullopt;
      }
    }

    auto nums = split(core, '.');
    if (nums.size() != 3) {
      return std::nullopt;
    }
    version_t v;
    auto major = parse_number(nums[0]);
    auto minor = parse_number(nums[1]);
    auto patch = parse_number(nums[2]);
    if (!major || !minor || !patch) {
      return std::nullopt;
    }
    v.major = *major;
    v.minor = *minor;
    v.patch = *patch;

    if (!pre.empty()) {
      for (auto id : split(pre, '.')) {
        if (id.empty() || !std::all_of(id.begin(), id.end(), is_ident_char)) {
          return std::nullopt;
        }
        if (is_digits(id) && id.size() > 1 && id[0] == '0') {
          return std::nullopt;
        }
        v.prerelease.emplace_back(id);
      }
    }
    v.text = std::string(text);
    return v;
  }

  int compare(const version_t &a, const version_t &b) {
    if (a.major != b.major) {
      return a.major < b.major ? -1 : 1;
    }
    if (a.minor != b.minor) {
      return a.minor < b.minor ? -1 : 1;
    }
    if (a.patch != b.patch) {
      return a.patch < b.patch ? -1 : 1;
    }
    if (a.prerelease.empty() || b.prerelease.empty()) {
      if (a.prerelease.empty() == b.prerelease.empty()) {
        return 0;
      }
      return a.prerelease.empty() ? 1 : -1;  // a release is newer than its pre-releases
    }
    const auto n = (std::min)(a.prerelease.size(), b.prerelease.size());
    for (std::size_t i = 0; i < n; ++i) {
      if (int c = compare_identifier(a.prerelease[i], b.prerelease[i]); c != 0) {
        return c;
      }
    }
    if (a.prerelease.size() == b.prerelease.size()) {
      return 0;
    }
    return a.prerelease.size() < b.prerelease.size() ? -1 : 1;
  }

  std::optional<version_t> parse_release_version(std::string_view text) {
    if (text.find('+') != std::string_view::npos) {
      return std::nullopt;
    }
    auto v = parse_semver(text);
    if (!v) {
      return std::nullopt;
    }
    if (v->prerelease.empty()) {
      return v;
    }
    if (v->prerelease.size() == 2 && v->prerelease[0] == "rc" && parse_number(v->prerelease[1])) {
      return v;
    }
    return std::nullopt;
  }

  std::optional<version_t> parse_release_tag(std::string_view tag) {
    if (tag.size() < 2 || tag[0] != 'v') {
      return std::nullopt;
    }
    return parse_release_version(tag.substr(1));
  }

  std::string channel_of(const version_t &v) {
    return v.is_prerelease() ? "rc" : "stable";
  }
}  // namespace updater
