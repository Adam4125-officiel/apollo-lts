/**
 * @file src/updater/http.cpp
 * @brief apollo-lts: minimal HTTPS client for the auto-updater (libcurl).
 */
// standard includes
#include <atomic>
#include <fstream>
#include <memory>
#include <system_error>

// lib includes
#include <curl/curl.h>

// local includes
#include "http.h"

namespace updater::http {
  namespace {
    std::atomic<bool> cancelled {false};

    int progress_cb(void *, curl_off_t, curl_off_t, curl_off_t, curl_off_t) {
      return cancelled ? 1 : 0;  // non-zero aborts the transfer
    }

    struct sink_t {
      std::string *body = nullptr;
      std::ofstream *file = nullptr;
      std::uint64_t written = 0;
      std::uint64_t max_bytes = 0;
      bool too_big = false;
      bool write_failed = false;
    };

    size_t write_cb(char *ptr, size_t size, size_t nmemb, void *userdata) {
      auto *sink = static_cast<sink_t *>(userdata);
      const auto n = static_cast<std::uint64_t>(size) * nmemb;
      if (sink->written + n > sink->max_bytes) {
        sink->too_big = true;
        return 0;  // abort the transfer
      }
      if (sink->body) {
        sink->body->append(ptr, static_cast<std::size_t>(n));
      } else if (sink->file) {
        sink->file->write(ptr, static_cast<std::streamsize>(n));
        if (!*sink->file) {
          sink->write_failed = true;
          return 0;
        }
      }
      sink->written += n;
      return static_cast<size_t>(n);
    }

    struct curl_deleter {
      void operator()(CURL *c) const {
        curl_easy_cleanup(c);
      }
    };

    struct slist_deleter {
      void operator()(curl_slist *l) const {
        curl_slist_free_all(l);
      }
    };

    result_t perform(const std::string &url, sink_t &sink, bool github_api, long timeout_s) {
      result_t r;
      if (cancelled) {
        r.error = "cancelled";
        return r;
      }
      std::unique_ptr<CURL, curl_deleter> curl {curl_easy_init()};
      if (!curl) {
        r.error = "curl init failed";
        return r;
      }
      std::unique_ptr<curl_slist, slist_deleter> headers;
      if (github_api) {
        curl_slist *h = curl_slist_append(nullptr, "Accept: application/vnd.github+json");
        h = curl_slist_append(h, "X-GitHub-Api-Version: 2022-11-28");
        headers.reset(h);
      }
      auto *c = curl.get();
      curl_easy_setopt(c, CURLOPT_URL, url.c_str());
      curl_easy_setopt(c, CURLOPT_PROTOCOLS_STR, "https");
      curl_easy_setopt(c, CURLOPT_REDIR_PROTOCOLS_STR, "https");
      curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
      curl_easy_setopt(c, CURLOPT_MAXREDIRS, 5L);
      curl_easy_setopt(c, CURLOPT_SSLVERSION, CURL_SSLVERSION_TLSv1_2);
      curl_easy_setopt(c, CURLOPT_SSL_VERIFYPEER, 1L);
      curl_easy_setopt(c, CURLOPT_SSL_VERIFYHOST, 2L);
#ifdef _WIN32
      curl_easy_setopt(c, CURLOPT_SSL_OPTIONS, CURLSSLOPT_NATIVE_CA);
#endif
      curl_easy_setopt(c, CURLOPT_USERAGENT, "apollo-lts-updater");
      curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 20L);
      curl_easy_setopt(c, CURLOPT_TIMEOUT, timeout_s);
      curl_easy_setopt(c, CURLOPT_LOW_SPEED_LIMIT, 1024L);
      curl_easy_setopt(c, CURLOPT_LOW_SPEED_TIME, 60L);
      curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
      curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
      curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, progress_cb);
      curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, write_cb);
      curl_easy_setopt(c, CURLOPT_WRITEDATA, &sink);
      if (headers) {
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers.get());
      }

      const CURLcode rc = curl_easy_perform(c);
      curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &r.status);
      if (sink.too_big) {
        r.error = "response larger than allowed";
      } else if (sink.write_failed) {
        r.error = "could not write the downloaded file";
      } else if (rc != CURLE_OK) {
        r.error = curl_easy_strerror(rc);
      } else if (r.status != 200) {
        r.error = "HTTP " + std::to_string(r.status);
      } else {
        r.ok = true;
      }
      return r;
    }
  }  // namespace

  void cancel_all() {
    cancelled = true;
  }

  result_t get(const std::string &url, std::uint64_t max_bytes, bool github_api) {
    std::string body;
    sink_t sink;
    sink.body = &body;
    sink.max_bytes = max_bytes;
    auto r = perform(url, sink, github_api, 120L);
    if (r.ok) {
      r.body = std::move(body);
    }
    return r;
  }

  result_t download(const std::string &url, const std::filesystem::path &dest, std::uint64_t max_bytes) {
    result_t r;
    {
      std::ofstream out(dest, std::ios::binary | std::ios::trunc);
      if (!out) {
        r.error = "cannot create " + dest.filename().string();
        return r;
      }
      sink_t sink;
      sink.file = &out;
      sink.max_bytes = max_bytes;
      r = perform(url, sink, false, 1800L);
      out.close();
      if (r.ok && !out) {
        r.ok = false;
        r.error = "could not write the downloaded file";
      }
    }
    if (!r.ok) {
      std::error_code ec;
      std::filesystem::remove(dest, ec);
    }
    return r;
  }
}  // namespace updater::http
