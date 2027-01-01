#pragma once

// Optional libcurl transport adapter for thoon::Client.
// Guarded so including this header without libcurl enabled is a safe no-op.
// Enable by compiling with -DTHOON_WITH_CURL and linking -lcurl.

#ifdef THOON_WITH_CURL

#include "thoon/thoon.hpp"

#include <curl/curl.h>
#include <cctype>
#include <memory>
#include <stdexcept>
#include <string>

namespace thoon::curl {

namespace detail {

struct CurlDeleter {
  void operator()(CURL* p) const noexcept {
    if (p) curl_easy_cleanup(p);
  }
};

struct SlistDeleter {
  void operator()(curl_slist* p) const noexcept {
    if (p) curl_slist_free_all(p);
  }
};

inline size_t write_body_cb(char* ptr, size_t size, size_t nmemb, void* userdata) {
  try {
    const size_t total = size * nmemb;
    auto* body = static_cast<std::string*>(userdata);
    body->append(ptr, total);
    return total;
  } catch (...) {
    return 0;
  }
}

inline size_t write_header_cb(char* buffer, size_t size, size_t nitems, void* userdata) {
  try {
    const size_t total = size * nitems;
    auto* headers = static_cast<std::vector<std::pair<std::string, std::string>>*>(userdata);
    std::string line(buffer, total);
    const auto colon = line.find(':');
    if (colon != std::string::npos) {
      std::string key = line.substr(0, colon);
      std::string val = line.substr(colon + 1);
      while (!val.empty() && std::isspace(static_cast<unsigned char>(val.front()))) {
        val.erase(val.begin());
      }
      while (!val.empty() && (val.back() == '\r' || val.back() == '\n' ||
                              std::isspace(static_cast<unsigned char>(val.back())))) {
        val.pop_back();
      }
      headers->emplace_back(std::move(key), std::move(val));
    }
    return total;
  } catch (...) {
    return 0;
  }
}

inline HttpResponse execute_once(const HttpRequest& req, long timeout_seconds) {
  std::unique_ptr<CURL, CurlDeleter> handle(curl_easy_init());
  if (!handle) {
    throw std::runtime_error("thoon/curl: failed to initialize curl handle");
  }

  std::unique_ptr<curl_slist, SlistDeleter> header_list;
  for (const auto& [k, v] : req.headers) {
    std::string line = k + ": " + v;
    curl_slist* updated = curl_slist_append(header_list.get(), line.c_str());
    if (!updated) {
      throw std::runtime_error("thoon/curl: curl_slist_append failed");
    }
    header_list.release();
    header_list.reset(updated);
  }

  HttpResponse out;
  curl_easy_setopt(handle.get(), CURLOPT_URL, req.url.c_str());
  // Redirects are handled manually below so we enforce scheme, downgrade, and header stripping.
  curl_easy_setopt(handle.get(), CURLOPT_FOLLOWLOCATION, 0L);
  curl_easy_setopt(handle.get(), CURLOPT_NOSIGNAL, 1L);
  curl_easy_setopt(handle.get(), CURLOPT_CONNECTTIMEOUT, 10L);
  if (timeout_seconds > 0) {
    curl_easy_setopt(handle.get(), CURLOPT_TIMEOUT, timeout_seconds);
  }
  curl_easy_setopt(handle.get(), CURLOPT_WRITEFUNCTION, write_body_cb);
  curl_easy_setopt(handle.get(), CURLOPT_WRITEDATA, &out.body);
  curl_easy_setopt(handle.get(), CURLOPT_HEADERFUNCTION, write_header_cb);
  curl_easy_setopt(handle.get(), CURLOPT_HEADERDATA, &out.headers);

  if (header_list) {
    curl_easy_setopt(handle.get(), CURLOPT_HTTPHEADER, header_list.get());
  }
  if (req.method == "POST") {
    curl_easy_setopt(handle.get(), CURLOPT_POST, 1L);
    curl_easy_setopt(handle.get(), CURLOPT_POSTFIELDS, req.body.data());
    curl_easy_setopt(handle.get(), CURLOPT_POSTFIELDSIZE_LARGE,
                     static_cast<curl_off_t>(req.body.size()));
  } else if (req.method != "GET") {
    curl_easy_setopt(handle.get(), CURLOPT_CUSTOMREQUEST, req.method.c_str());
    if (!req.body.empty()) {
      curl_easy_setopt(handle.get(), CURLOPT_POSTFIELDS, req.body.data());
      curl_easy_setopt(handle.get(), CURLOPT_POSTFIELDSIZE_LARGE,
                       static_cast<curl_off_t>(req.body.size()));
    }
  }

  const CURLcode code = curl_easy_perform(handle.get());
  long status = 0;
  curl_easy_getinfo(handle.get(), CURLINFO_RESPONSE_CODE, &status);
  out.status = static_cast<int>(status);

  if (code != CURLE_OK) {
    throw std::runtime_error(std::string("thoon/curl: ") + curl_easy_strerror(code));
  }
  return out;
}

}  // namespace detail

inline HttpTransport make_transport(long default_timeout_seconds = 10) {
  return [default_timeout_seconds](HttpRequest req) -> HttpResponse {
    const long timeout = req.timeout_seconds < 0 ? default_timeout_seconds
                                                 : static_cast<long>(req.timeout_seconds);
    for (size_t hop = 0; hop <= kMaxRedirects; ++hop) {
      HttpResponse res = detail::execute_once(req, timeout);
      if (res.status != 301 && res.status != 302 && res.status != 303 &&
          res.status != 307 && res.status != 308) {
        return res;
      }
      const auto location = res.header("Location");
      if (!location) return res;

      const std::string next_url = thoon::detail::resolve_redirect_url(req.url, *location);
      if (!thoon::detail::is_trusted_url(next_url)) {
        throw std::runtime_error("thoon/curl: redirect blocked (untrusted URL)");
      }
      const auto cur_origin = thoon::detail::parse_origin(req.url);
      const auto next_origin = thoon::detail::parse_origin(next_url);
      if (!cur_origin || !next_origin) {
        throw std::runtime_error("thoon/curl: redirect blocked (invalid origin)");
      }
      if (cur_origin->scheme == "https" && next_origin->scheme == "http") {
        throw std::runtime_error("thoon/curl: redirect blocked (HTTPS to HTTP downgrade)");
      }
      if (*cur_origin != *next_origin) {
        thoon::detail::strip_sensitive_headers(req.headers);
      }
      if ((res.status == 301 || res.status == 302 || res.status == 303) &&
          thoon::detail::eq_ci(req.method, "POST")) {
        req.method = "GET";
        req.body.clear();
        req.headers.erase(
            std::remove_if(req.headers.begin(), req.headers.end(), [](const auto& kv) {
              return thoon::detail::eq_ci(kv.first, "Content-Type") ||
                     thoon::detail::eq_ci(kv.first, "Content-Length");
            }),
            req.headers.end());
      }
      req.url = next_url;
    }
    throw std::runtime_error("thoon/curl: exceeded maximum redirect limit");
  };
}

}  // namespace thoon::curl

#endif  // THOON_WITH_CURL
