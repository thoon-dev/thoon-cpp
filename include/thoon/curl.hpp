#pragma once

// Optional libcurl transport adapter for thoon::Client.
// Guarded so including this header without libcurl enabled is a safe no-op.
// Enable by compiling with -DTHOON_WITH_CURL and linking -lcurl.

#ifdef THOON_WITH_CURL

#include "thoon/thoon.hpp"

#include <curl/curl.h>
#include <cctype>
#include <stdexcept>
#include <string>

namespace thoon::curl {

namespace detail {

inline size_t write_body_cb(char* ptr, size_t size, size_t nmemb, void* userdata) {
  auto* body = static_cast<std::string*>(userdata);
  body->append(ptr, size * nmemb);
  return size * nmemb;
}

inline size_t write_header_cb(char* buffer, size_t size, size_t nitems, void* userdata) {
  const size_t total = size * nitems;
  auto* headers = static_cast<std::vector<std::pair<std::string, std::string>>*>(userdata);
  std::string line(buffer, total);
  auto colon = line.find(':');
  if (colon != std::string::npos) {
    std::string key = line.substr(0, colon);
    std::string val = line.substr(colon + 1);
    while (!val.empty() && std::isspace(static_cast<unsigned char>(val.front()))) val.erase(val.begin());
    while (!val.empty() && (val.back() == '\r' || val.back() == '\n' ||
                            std::isspace(static_cast<unsigned char>(val.back())))) {
      val.pop_back();
    }
    headers->emplace_back(std::move(key), std::move(val));
  }
  return total;
}

}  // namespace detail

inline HttpTransport make_transport(long timeout_seconds = 30) {
  return [timeout_seconds](const HttpRequest& req) -> HttpResponse {
    CURL* handle = curl_easy_init();
    if (!handle) {
      throw std::runtime_error("thoon/curl: failed to initialize curl handle");
    }

    HttpResponse out;
    struct curl_slist* header_list = nullptr;
    for (const auto& [k, v] : req.headers) {
      std::string line = k + ": " + v;
      header_list = curl_slist_append(header_list, line.c_str());
    }

    curl_easy_setopt(handle, CURLOPT_URL, req.url.c_str());
    curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(handle, CURLOPT_MAXREDIRS, 5L);
    curl_easy_setopt(handle, CURLOPT_TIMEOUT, timeout_seconds);
    curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, detail::write_body_cb);
    curl_easy_setopt(handle, CURLOPT_WRITEDATA, &out.body);
    curl_easy_setopt(handle, CURLOPT_HEADERFUNCTION, detail::write_header_cb);
    curl_easy_setopt(handle, CURLOPT_HEADERDATA, &out.headers);

    if (header_list) {
      curl_easy_setopt(handle, CURLOPT_HTTPHEADER, header_list);
    }
    if (req.method == "POST") {
      curl_easy_setopt(handle, CURLOPT_POST, 1L);
      curl_easy_setopt(handle, CURLOPT_POSTFIELDS, req.body.data());
      curl_easy_setopt(handle, CURLOPT_POSTFIELDSIZE, static_cast<long>(req.body.size()));
    } else if (req.method != "GET") {
      curl_easy_setopt(handle, CURLOPT_CUSTOMREQUEST, req.method.c_str());
      if (!req.body.empty()) {
        curl_easy_setopt(handle, CURLOPT_POSTFIELDS, req.body.data());
        curl_easy_setopt(handle, CURLOPT_POSTFIELDSIZE, static_cast<long>(req.body.size()));
      }
    }

    CURLcode code = curl_easy_perform(handle);
    long status = 0;
    curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &status);
    out.status = static_cast<int>(status);

    if (header_list) curl_slist_free_all(header_list);
    curl_easy_cleanup(handle);

    if (code != CURLE_OK) {
      throw std::runtime_error(std::string("thoon/curl: ") + curl_easy_strerror(code));
    }
    return out;
  };
}

}  // namespace thoon::curl

#endif  // THOON_WITH_CURL
