/**
 * @file src/updater/http.h
 * @brief apollo-lts: minimal HTTPS client for the auto-updater (libcurl).
 */
#pragma once

// standard includes
#include <cstdint>
#include <filesystem>
#include <string>

namespace updater::http {
  struct result_t {
    bool ok = false;  ///< Transfer succeeded with HTTP 200 and within the size limit.
    long status = 0;  ///< HTTP status (0 if no response).
    std::string body;  ///< Response body (get() only).
    std::string error;  ///< Short description when !ok.
  };

  /**
   * @brief GET a URL into memory. https only (redirects too), TLS verified with the system CA store.
   * @param url The URL.
   * @param max_bytes Abort if the body is larger.
   * @param github_api Send the GitHub REST API Accept header.
   */
  result_t get(const std::string &url, std::uint64_t max_bytes, bool github_api = false);

  /// Abort running and future transfers (used on shutdown so a slow download can't block it).
  void cancel_all();

  /// Download a URL to a file (same rules as get()). The file is truncated first and removed on failure.
  result_t download(const std::string &url, const std::filesystem::path &dest, std::uint64_t max_bytes);
}  // namespace updater::http
