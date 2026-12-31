#pragma once

// Minimal single-header C++17 SDK for Thoon (zero external dependencies).
// Plug in any HTTP client (Qt QNetworkAccessManager, libcurl, WinHTTP, JUCE, Unreal, Godot).

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace thoon {

inline constexpr std::string_view kDefaultBaseUrl = "https://api.thoon.dev";

struct HttpRequest {
  std::string method;
  std::string url;
  std::vector<std::pair<std::string, std::string>> headers;
  std::string body;
};

struct HttpResponse {
  int status = 0;
  std::vector<std::pair<std::string, std::string>> headers;
  std::string body;

  std::optional<std::string> header(std::string_view name) const {
    auto eq_ci = [](std::string_view a, std::string_view b) {
      if (a.size() != b.size()) return false;
      for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
          return false;
        }
      }
      return true;
    };
    for (const auto& [k, v] : headers) {
      if (eq_ci(k, name)) return v;
    }
    return std::nullopt;
  }
};

using HttpTransport = std::function<HttpResponse(const HttpRequest&)>;

struct ClientOptions {
  std::string org;
  std::string project;
  std::string channel = "stable";
  std::string current_version;
  std::string platform;
  std::string arch;
  std::string device_id;
  std::string license_key;
  std::string base_url = std::string(kDefaultBaseUrl);
  std::string feed_base_url;
};

struct Skew {
  std::string min_version;
  std::string status;
};

struct Asset {
  std::string platform;
  std::string arch;
  std::string kind;
  std::string component;
  std::string file_name;
  std::string sha256;
  std::string url;
};

struct Release {
  std::string version;
  std::string notes;
  std::vector<Asset> assets;
};

enum class UpdateStatus { UpToDate, Available, ManualUpdateRequired };

struct UpdateCheck {
  UpdateStatus status = UpdateStatus::UpToDate;
  std::optional<Release> release;
  std::optional<Asset> asset;
  std::optional<Skew> skew;
};

struct CrashReport {
  std::string error_type;
  std::string message;
  std::string signature;
};

namespace detail {

inline uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }

inline std::string sha256_hex(std::string_view input) {
  static constexpr std::array<uint32_t, 64> K = {
      0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
      0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
      0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
      0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
      0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
      0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
      0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
      0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
  };
  std::array<uint32_t, 8> h = {
      0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
      0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
  };

  std::vector<uint8_t> msg(input.begin(), input.end());
  uint64_t bit_len = static_cast<uint64_t>(msg.size()) * 8ULL;
  msg.push_back(0x80);
  while ((msg.size() % 64) != 56) msg.push_back(0);
  for (int i = 7; i >= 0; --i) msg.push_back(static_cast<uint8_t>((bit_len >> (i * 8)) & 0xff));

  std::array<uint32_t, 64> w{};
  for (size_t offset = 0; offset < msg.size(); offset += 64) {
    for (size_t i = 0; i < 16; ++i) {
      w[i] = (static_cast<uint32_t>(msg[offset + i * 4]) << 24) |
             (static_cast<uint32_t>(msg[offset + i * 4 + 1]) << 16) |
             (static_cast<uint32_t>(msg[offset + i * 4 + 2]) << 8) |
             static_cast<uint32_t>(msg[offset + i * 4 + 3]);
    }
    for (size_t i = 16; i < 64; ++i) {
      uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (size_t i = 0; i < 64; ++i) {
      uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
      uint32_t ch = (e & f) ^ ((~e) & g);
      uint32_t t1 = hh + s1 + ch + K[i] + w[i];
      uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
      uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      uint32_t t2 = s0 + maj;
      hh = g;
      g = f;
      f = e;
      e = d + t1;
      d = c;
      c = b;
      b = a;
      a = t1 + t2;
    }
    h[0] += a;
    h[1] += b;
    h[2] += c;
    h[3] += d;
    h[4] += e;
    h[5] += f;
    h[6] += g;
    h[7] += hh;
  }

  static constexpr char hex[] = "0123456789abcdef";
  std::string out;
  out.reserve(64);
  for (uint32_t word : h) {
    for (int shift = 28; shift >= 0; shift -= 4) out.push_back(hex[(word >> shift) & 0xf]);
  }
  return out;
}

/** Percent-encodes a path segment or query value. A "+" left as it is reads as a space. */
inline std::string url_encode(std::string_view text) {
  static constexpr char digits[] = "0123456789ABCDEF";
  std::string out;
  for (unsigned char c : text) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
        c == '.' || c == '_' || c == '~') {
      out += static_cast<char>(c);
    } else {
      out += '%';
      out += digits[c >> 4];
      out += digits[c & 15];
    }
  }
  return out;
}

inline std::string json_escape(std::string_view input) {
  std::string out;
  out.reserve(input.size());
  for (unsigned char c : input) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          std::snprintf(buf, sizeof(buf), "\\u%04x", c);
          out += buf;
        } else {
          out.push_back(static_cast<char>(c));
        }
    }
  }
  return out;
}

inline std::optional<std::string> extract_json_string(std::string_view obj, std::string_view key) {
  std::string needle = "\"";
  needle += key;
  needle += "\"";
  size_t pos = obj.find(needle);
  if (pos == std::string_view::npos) return std::nullopt;
  pos += needle.size();
  while (pos < obj.size() && std::isspace(static_cast<unsigned char>(obj[pos]))) ++pos;
  if (pos >= obj.size() || obj[pos] != ':') return std::nullopt;
  ++pos;
  while (pos < obj.size() && std::isspace(static_cast<unsigned char>(obj[pos]))) ++pos;
  if (pos >= obj.size() || obj[pos] != '"') return std::nullopt;
  ++pos;
  std::string out;
  while (pos < obj.size()) {
    char c = obj[pos++];
    if (c == '"') return out;
    if (c == '\\' && pos < obj.size()) {
      char esc = obj[pos++];
      switch (esc) {
        case '"': out.push_back('"'); break;
        case '\\': out.push_back('\\'); break;
        case 'n': out.push_back('\n'); break;
        case 'r': out.push_back('\r'); break;
        case 't': out.push_back('\t'); break;
        default: out.push_back(esc); break;
      }
    } else {
      out.push_back(c);
    }
  }
  return std::nullopt;
}

inline std::string strip_trailing_slash(std::string s) {
  while (!s.empty() && s.back() == '/') s.pop_back();
  return s;
}

inline std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

inline Release parse_release(std::string_view json) {
  auto version = extract_json_string(json, "version");
  if (!version) throw std::runtime_error("thoon: missing version in feed");
  Release rel;
  rel.version = *version;
  rel.notes = extract_json_string(json, "notes").value_or("");

  size_t pos = json.find("\"assets\"");
  if (pos == std::string_view::npos) return rel;
  size_t arr = json.find('[', pos);
  if (arr == std::string_view::npos) return rel;
  size_t depth = 0;
  size_t obj_start = std::string_view::npos;
  bool in_str = false;
  bool escaped = false;
  for (size_t i = arr + 1; i < json.size(); ++i) {
    char c = json[i];
    if (in_str) {
      if (escaped) escaped = false;
      else if (c == '\\') escaped = true;
      else if (c == '"') in_str = false;
      continue;
    }
    if (c == '"') in_str = true;
    else if (c == '{') {
      if (depth == 0) obj_start = i;
      ++depth;
    } else if (c == '}') {
      if (depth > 0) --depth;
      if (depth == 0 && obj_start != std::string_view::npos) {
        std::string_view obj = json.substr(obj_start, i - obj_start + 1);
        if (auto url = extract_json_string(obj, "url")) {
          rel.assets.push_back(Asset{
              extract_json_string(obj, "platform").value_or("any"),
              extract_json_string(obj, "arch").value_or("universal"),
              extract_json_string(obj, "kind").value_or("full"),
              extract_json_string(obj, "component").value_or("main"),
              extract_json_string(obj, "fileName").value_or(""),
              extract_json_string(obj, "sha256").value_or(""),
              *url,
          });
        }
        obj_start = std::string_view::npos;
      }
    } else if (c == ']' && depth == 0) {
      break;
    }
  }
  return rel;
}

}  // namespace detail

inline std::string default_platform() {
#if defined(__APPLE__)
  return "darwin";
#elif defined(_WIN32)
  return "windows";
#elif defined(__linux__)
  return "linux";
#else
  return "any";
#endif
}

inline std::string default_arch() {
#if defined(__aarch64__) || defined(_M_ARM64)
  return "aarch64";
#elif defined(__x86_64__) || defined(_M_X64)
  return "x86_64";
#elif defined(__i386__) || defined(_M_IX86)
  return "x86";
#else
  return "universal";
#endif
}

inline std::string sha256_hex(std::string_view data) { return detail::sha256_hex(data); }

inline std::optional<Asset> select_asset(const std::vector<Asset>& assets,
                                         std::string_view platform,
                                         std::string_view arch) {
  auto pick = [&](std::string_view component) -> std::optional<Asset> {
    for (const auto& a : assets) {
      if (a.kind == "full" && a.component == component &&
          (a.platform == platform || a.platform == "any") && a.arch == arch) {
        return a;
      }
    }
    for (const auto& a : assets) {
      if (a.kind == "full" && a.component == component &&
          (a.platform == platform || a.platform == "any") && a.arch == "universal") {
        return a;
      }
    }
    return std::nullopt;
  };
  if (auto main_asset = pick("main")) return main_asset;
  return pick("cli");
}

class Client {
 public:
  Client(ClientOptions options, HttpTransport transport)
      : opts_(std::move(options)), transport_(std::move(transport)) {
    if (opts_.org.empty() || opts_.project.empty()) {
      throw std::invalid_argument("thoon: org and project are required");
    }
    if (opts_.base_url.empty()) opts_.base_url = std::string(kDefaultBaseUrl);
    opts_.base_url = detail::strip_trailing_slash(opts_.base_url);
    opts_.feed_base_url = detail::strip_trailing_slash(opts_.feed_base_url);
    if (opts_.platform.empty()) opts_.platform = default_platform();
    if (opts_.arch.empty()) opts_.arch = default_arch();
  }

  UpdateCheck check_update() const {
    HttpRequest req;
    req.method = "GET";
    req.url = feed_base() + "/generic.json?platform=" + detail::url_encode(opts_.platform) +
              "&arch=" + detail::url_encode(opts_.arch) +
              "&currentVersion=" + detail::url_encode(opts_.current_version);
    add_headers(req, true);
    HttpResponse res = transport_(req);

    UpdateCheck result;
    if (auto min_ver = res.header("X-Thoon-Min-Version")) {
      result.skew = Skew{*min_ver, res.header("X-Thoon-Skew-Status").value_or("")};
    }
    if (res.status == 204) {
      result.status = UpdateStatus::UpToDate;
      return result;
    }
    if (res.status == 426) {
      result.status = UpdateStatus::ManualUpdateRequired;
      return result;
    }
    if (res.status < 200 || res.status >= 300) {
      throw std::runtime_error("thoon: update check failed with HTTP " + std::to_string(res.status));
    }
    Release rel = detail::parse_release(res.body);
    result.status = UpdateStatus::Available;
    result.asset = select_asset(rel.assets, opts_.platform, opts_.arch);
    result.release = std::move(rel);
    return result;
  }

  std::string download_verified(const Asset& asset) const {
    if (asset.sha256.empty()) {
      throw std::runtime_error("thoon: the release has no sha256 for this file");
    }
    HttpRequest req;
    req.method = "GET";
    // Without the device ID and license key, as the file can be on another server
    req.url = asset.url;
    HttpResponse res = transport_(req);
    if (res.status < 200 || res.status >= 300) {
      throw std::runtime_error("thoon: download failed with HTTP " + std::to_string(res.status));
    }
    if (detail::lower(detail::sha256_hex(res.body)) != detail::lower(asset.sha256)) {
      throw std::runtime_error("thoon: sha256 mismatch");
    }
    return res.body;
  }

  void report_start() const {
    std::string body = "{\"version\":\"" + detail::json_escape(opts_.current_version) +
                       "\",\"channel\":\"" + detail::json_escape(opts_.channel) +
                       "\",\"platform\":\"" + detail::json_escape(opts_.platform) +
                       "\",\"arch\":\"" + detail::json_escape(opts_.arch) + "\"}";
    post_report("boot-ok", body);
  }

  void report_crash(const CrashReport& report) const {
    std::string body = "{\"version\":\"" + detail::json_escape(opts_.current_version) +
                       "\",\"channel\":\"" + detail::json_escape(opts_.channel) +
                       "\",\"platform\":\"" + detail::json_escape(opts_.platform) +
                       "\",\"arch\":\"" + detail::json_escape(opts_.arch) +
                       "\",\"errorType\":\"" + detail::json_escape(report.error_type) +
                       "\",\"message\":\"" + detail::json_escape(report.message) +
                       "\",\"signature\":\"" + detail::json_escape(report.signature) + "\"}";
    post_report("", body);
  }

 private:
  std::string feed_base() const {
    if (!opts_.feed_base_url.empty()) return opts_.feed_base_url + "/ch/" + detail::url_encode(opts_.channel);
    return opts_.base_url + "/u/" + detail::url_encode(opts_.org) + "/" +
           detail::url_encode(opts_.project) + "/ch/" + detail::url_encode(opts_.channel);
  }

  void add_headers(HttpRequest& req, bool include_license) const {
    if (!opts_.device_id.empty()) req.headers.emplace_back("X-Device-Id", opts_.device_id);
    if (include_license && !opts_.license_key.empty()) {
      req.headers.emplace_back("X-License-Key", opts_.license_key);
    }
  }

  void post_report(std::string_view suffix, std::string body) const {
    HttpRequest req;
    req.method = "POST";
    req.url = opts_.base_url + "/c/" + detail::url_encode(opts_.project);
    if (!suffix.empty()) {
      req.url += "/";
      req.url += suffix;
    }
    req.url += "?org=" + detail::url_encode(opts_.org);
    add_headers(req, false);
    req.headers.emplace_back("Content-Type", "application/json");
    req.body = std::move(body);
    HttpResponse res = transport_(req);
    if (res.status < 200 || res.status >= 300) {
      throw std::runtime_error("thoon: report failed with HTTP " + std::to_string(res.status));
    }
  }

  ClientOptions opts_;
  HttpTransport transport_;
};

}  // namespace thoon
