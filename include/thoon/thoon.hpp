#pragma once

// Minimal single-header C++17 SDK for Thoon (zero external dependencies).
// Plug in any HTTP client (Qt QNetworkAccessManager, libcurl, WinHTTP, JUCE, Unreal, Godot).

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <limits>
#include <locale>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#if defined(_WIN32)
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace thoon {

inline constexpr std::string_view kDefaultBaseUrl = "https://api.thoon.dev";
inline constexpr size_t kMaxRedirects = 5;
inline constexpr size_t kMaxJsonBytes = 1U << 20;
inline constexpr size_t kMaxEtagEntries = 64;
inline constexpr size_t kMaxCrashMessageBytes = 2048;
inline constexpr size_t kMaxCrashStackBytes = 16384;
inline constexpr int kDefaultMetadataTimeoutSec = 10;
inline constexpr int kDefaultTelemetryTimeoutSec = 5;

class Error : public std::runtime_error {
 public:
  explicit Error(const std::string& message,
                 int status = 0,
                 std::optional<int64_t> retry_after = std::nullopt)
      : std::runtime_error(message),
        status_code(status),
        retry_after_seconds(retry_after) {}

  int status_code = 0;
  std::optional<int64_t> retry_after_seconds;
};

namespace detail {
inline std::optional<int64_t> parse_retry_after(
    std::string_view raw,
    std::optional<int64_t> now_epoch_sec = std::nullopt);
}  // namespace detail

struct HttpRequest {
  std::string method;
  std::string url;
  std::vector<std::pair<std::string, std::string>> headers;
  std::string body;
  int timeout_seconds = -1;  // -1 = transport default (10s); 0 = unbounded (downloads); > 0 = explicit timeout.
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

  std::optional<int64_t> retry_after_seconds() const {
    const auto raw = header("Retry-After");
    if (!raw) return std::nullopt;
    return detail::parse_retry_after(*raw);
  }
};

using HttpTransport = std::function<HttpResponse(const HttpRequest&)>;

struct DistributionStatus {
  std::string ecosystem;
  std::string package_id;
  std::optional<std::string> version;
  std::string status = "unchecked";
  std::optional<int64_t> checked_at_ms;
};

struct RollbackDirective {
  bool recommended = false;
  std::string from_version;
  std::string to_version;
  std::string reason;
  bool critical = false;
};

struct LicenseVerifyResult {
  bool valid = false;
  std::string access_mode;
  std::optional<int64_t> max_published_at_ms;
  std::optional<std::string> subject;
  std::optional<std::string> error_code;
  std::optional<std::string> error_message;
};

struct Asset {
  std::string id;
  std::string platform;
  std::string arch;
  std::string kind;
  std::string variant;
  std::string component;
  std::string file_name;
  std::optional<uint64_t> size_bytes;
  std::string sha256;
  std::string url;
};

using ArtifactVerifier =
    std::function<bool(const std::vector<uint8_t>& bytes, const Asset& asset)>;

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
  int timeout_seconds = kDefaultMetadataTimeoutSec;
  ArtifactVerifier artifact_verifier;
};

struct FeedUrls {
  std::string base;
  std::string generic;
  std::string tauri;
  std::string electron;
  std::string sparkle;
  std::string appcast_windows;
  std::string changelog;
  std::string github_releases;
};

struct Skew {
  std::string min_version;
  std::string status;
  std::optional<bool> offered;
};

struct Release {
  std::optional<std::string> release_id;
  std::string version;
  std::optional<std::string> channel;
  std::optional<std::string> notes;
  std::optional<std::string> published_at;
  bool critical = false;
  std::vector<Asset> assets;
  std::vector<DistributionStatus> distributions;
  std::optional<RollbackDirective> rollback;
};

struct ManualUpdateDetails {
  std::optional<std::string> minimum_version;
  std::optional<std::string> latest_version;
  std::optional<std::string> notes;
};

enum class UpdateStatus { UpToDate, NotModified, Available, ManualUpdateRequired };

struct CheckUpdateOptions {
  std::string if_none_match;
  std::string variant;
  std::string component;
  std::string os_version;
};

struct UpdateCheck {
  UpdateStatus status = UpdateStatus::UpToDate;
  std::optional<Release> release;
  std::optional<Asset> asset;
  std::optional<std::string> etag;
  std::optional<Skew> skew;
  std::optional<ManualUpdateDetails> manual_update;
  std::vector<DistributionStatus> distributions;
  std::optional<RollbackDirective> rollback;
};

struct ChangelogOptions {
  std::string since;
  int limit = 0;  // 0 omits parameter; otherwise clamped to [1, 100].
  std::string cursor;
  std::string if_none_match;
};

struct ChangelogEntry {
  std::string id;
  std::string version;
  std::string channel;
  std::optional<std::string> notes;
  std::optional<std::string> published_at;
  bool critical = false;
  std::optional<std::string> url;
};

struct ChangelogPage {
  std::string project;
  std::string channel;
  std::vector<ChangelogEntry> releases;
  std::optional<std::string> next_cursor;
  std::optional<std::string> etag;
  bool not_modified = false;
};

struct ReportStartOptions {
  std::string campaign;
  std::string rollback_from_version;
  std::string reboot_reason;
  std::string install_source;
  std::string packaging_format;
  std::optional<bool> bypassed_pm;
  std::string libc;
  std::optional<bool> emulated_arch;
  std::optional<int64_t> update_duration_ms;
};

struct EnvOptions {
  std::optional<std::string> base_url;
  std::optional<std::string> channel;
  std::optional<std::string> license_key;
  std::optional<std::string> device_id;
  std::optional<std::string> campaign;
  bool no_update_check = false;
  bool ci = false;
  bool no_color = false;
};

enum class InstallSource {
  Homebrew,
  HomebrewCask,
  Winget,
  Scoop,
  Chocolatey,
  Cargo,
  Apt,
  Rpm,
  Aur,
  Flatpak,
  Snap,
  Nix,
  MacAppStore,
  MicrosoftStore,
  AppImage,
  Direct,
  Unknown,
};

struct UpdatePolicy {
  bool allow_critical_bypass = true;
  bool prefer_self_update = false;
  bool require_pm_availability = true;
};

enum class UpdatePlanKind {
  None,
  SelfUpdate,
  PackageManager,
  Manual,
  Rollback,
};

struct UpdatePlan {
  UpdatePlanKind kind = UpdatePlanKind::None;
  InstallSource source = InstallSource::Unknown;
  std::optional<std::string> version;
  std::optional<std::string> from_version;
  std::optional<std::string> to_version;
  std::optional<std::string> command;
  bool critical = false;
  bool bypassed_pm = false;
  bool available = false;
  std::string reason;
};

struct CrashReport {
  std::string error_type;
  std::string message;
  std::string signature;
  std::string stack;
  std::string format;
};

namespace detail {

inline std::string trim(std::string_view s) {
  size_t start = 0;
  while (start < s.size() && std::isspace(static_cast<unsigned char>(s[start]))) ++start;
  size_t end = s.size();
  while (end > start && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
  return std::string(s.substr(start, end - start));
}

inline std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
    return static_cast<char>(std::tolower(c));
  });
  return s;
}

inline bool eq_ci(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (std::tolower(static_cast<unsigned char>(a[i])) !=
        std::tolower(static_cast<unsigned char>(b[i]))) {
      return false;
    }
  }
  return true;
}

inline std::string strip_trailing_slash(std::string s) {
  while (!s.empty() && s.back() == '/') s.pop_back();
  return s;
}

inline std::optional<std::string> first_token_header(const HttpResponse& res,
                                                     std::string_view name) {
  const auto raw = res.header(name);
  if (!raw) return std::nullopt;
  const auto comma = raw->find(',');
  std::string tok = trim(comma == std::string::npos ? std::string_view(*raw)
                                                    : std::string_view(*raw).substr(0, comma));
  if (tok.empty()) return std::nullopt;
  return tok;
}

// Howard Hinnant's civil-to-days algorithm (days since 1970-01-01).
inline int64_t days_from_civil(int64_t y, unsigned m, unsigned d) noexcept {
  y -= (m <= 2) ? 1 : 0;
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const unsigned yoe = static_cast<unsigned>(y - era * 400);
  const unsigned doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const unsigned doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + static_cast<int64_t>(doe) - 719468;
}

inline std::optional<unsigned> parse_http_month(std::string_view mon) {
  static constexpr std::array<std::string_view, 12> kMonths = {
      "Jan", "Feb", "Mar", "Apr", "May", "Jun",
      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec",
  };
  for (size_t i = 0; i < kMonths.size(); ++i) {
    if (eq_ci(mon, kMonths[i])) return static_cast<unsigned>(i + 1);
  }
  return std::nullopt;
}

inline std::optional<int64_t> parse_http_date_epoch(std::string_view s) {
  // RFC 9110 IMF-fixdate: "Sun, 06 Nov 1994 08:49:37 GMT"
  // Split into whitespace-separated tokens.
  std::vector<std::string_view> toks;
  size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    const size_t start = i;
    while (i < s.size() && !std::isspace(static_cast<unsigned char>(s[i]))) ++i;
    if (i > start) toks.push_back(s.substr(start, i - start));
  }
  if (toks.size() != 6) return std::nullopt;
  if (!eq_ci(toks[5], "GMT") && !eq_ci(toks[5], "UTC")) return std::nullopt;

  auto parse_uint = [](std::string_view sv, size_t min_len, size_t max_len) -> std::optional<unsigned> {
    if (sv.size() < min_len || sv.size() > max_len) return std::nullopt;
    unsigned v = 0;
    for (char c : sv) {
      if (c < '0' || c > '9') return std::nullopt;
      v = v * 10 + static_cast<unsigned>(c - '0');
    }
    return v;
  };

  const auto day = parse_uint(toks[1], 1, 2);
  const auto month = parse_http_month(toks[2]);
  const auto year = parse_uint(toks[3], 4, 4);
  if (!day || !month || !year || *day < 1 || *day > 31 || *year < 1970) return std::nullopt;

  const std::string_view hms = toks[4];
  if (hms.size() != 8 || hms[2] != ':' || hms[5] != ':') return std::nullopt;
  const auto hour = parse_uint(hms.substr(0, 2), 2, 2);
  const auto min = parse_uint(hms.substr(3, 2), 2, 2);
  const auto sec = parse_uint(hms.substr(6, 2), 2, 2);
  if (!hour || !min || !sec || *hour > 23 || *min > 59 || *sec > 60) return std::nullopt;

  const int64_t days = days_from_civil(static_cast<int64_t>(*year), *month, *day);
  return days * 86400LL + static_cast<int64_t>(*hour) * 3600LL +
         static_cast<int64_t>(*min) * 60LL + static_cast<int64_t>(*sec);
}

inline std::optional<int64_t> parse_retry_after(std::string_view raw,
                                                std::optional<int64_t> now_epoch_sec) {
  std::string s = trim(raw);
  if (s.empty()) return std::nullopt;

  // Delta-seconds (RFC 9110 §10.2.3)
  bool all_digits = true;
  for (unsigned char c : s) {
    if (!std::isdigit(c)) {
      all_digits = false;
      break;
    }
  }
  if (all_digits) {
    int64_t val = 0;
    constexpr int64_t kMax = std::numeric_limits<int64_t>::max();
    for (char c : s) {
      const int64_t d = static_cast<int64_t>(c - '0');
      if (val > (kMax - d) / 10) return kMax;
      val = val * 10 + d;
    }
    return val;
  }

  // HTTP-date (RFC 9110 §5.6.7)
  const auto target = parse_http_date_epoch(s);
  if (!target) return std::nullopt;
  const int64_t now = now_epoch_sec.value_or(
      std::chrono::duration_cast<std::chrono::seconds>(
          std::chrono::system_clock::now().time_since_epoch())
          .count());
  const int64_t delta = *target - now;
  return delta > 0 ? delta : int64_t{0};
}

inline std::string truncate_utf8(std::string s, size_t max_bytes) {
  if (s.size() <= max_bytes) return s;
  size_t cut = max_bytes;
  // Avoid splitting a multi-byte UTF-8 character.
  while (cut > 0 && (static_cast<unsigned char>(s[cut]) & 0xC0) == 0x80) {
    --cut;
  }
  s.resize(cut);
  return s;
}

inline std::string scrub_pii(std::string_view input) {
  auto is_path_sep_or_term = [](unsigned char c) {
    return c == '/' || c == '\\' || std::isspace(c) || c == '"' || c == '\'' ||
           c == ':' || c == ';' || c == ',' || c == ')' || c == ']' || c == '}';
  };
  auto is_token_char = [](unsigned char c) {
    return !std::isspace(c) && c != '"' && c != '\'' && c != ',' && c != ';' &&
           c != ')' && c != ']';
  };
  auto is_email_local = [](unsigned char c) {
    return std::isalnum(c) || c == '.' || c == '_' || c == '%' || c == '+' || c == '-';
  };
  auto is_email_domain = [](unsigned char c) {
    return std::isalnum(c) || c == '.' || c == '-';
  };

  std::string out;
  out.reserve(input.size());
  size_t i = 0;
  while (i < input.size()) {
    // /Users/<user> or /home/<user>
    if (input.substr(i, 7) == "/Users/" || input.substr(i, 6) == "/home/") {
      const size_t prefix_len = (input[i + 1] == 'U') ? 7 : 6;
      const size_t seg_start = i + prefix_len;
      size_t seg_end = seg_start;
      while (seg_end < input.size() && !is_path_sep_or_term(static_cast<unsigned char>(input[seg_end]))) {
        ++seg_end;
      }
      if (seg_end > seg_start) {
        out.append(input.substr(i, prefix_len));
        out.append("<redacted>");
        i = seg_end;
        continue;
      }
    }

    // Windows home path: [A-Za-z]:\Users\<user>
    if (i + 9 <= input.size() &&
        std::isalpha(static_cast<unsigned char>(input[i])) &&
        input[i + 1] == ':' && input[i + 2] == '\\' &&
        eq_ci(input.substr(i + 3, 6), "Users\\")) {
      const size_t seg_start = i + 9;
      size_t seg_end = seg_start;
      while (seg_end < input.size() && !is_path_sep_or_term(static_cast<unsigned char>(input[seg_end]))) {
        ++seg_end;
      }
      if (seg_end > seg_start) {
        out.append(input.substr(i, 9));
        out.append("<redacted>");
        i = seg_end;
        continue;
      }
    }

    // Bearer <token>
    if (i + 7 <= input.size() && eq_ci(input.substr(i, 6), "Bearer") &&
        (i == 0 || !std::isalnum(static_cast<unsigned char>(input[i - 1]))) &&
        (input[i + 6] == ' ' || input[i + 6] == '\t')) {
      size_t tok_start = i + 6;
      while (tok_start < input.size() && (input[tok_start] == ' ' || input[tok_start] == '\t')) {
        ++tok_start;
      }
      size_t tok_end = tok_start;
      while (tok_end < input.size() && is_token_char(static_cast<unsigned char>(input[tok_end]))) {
        ++tok_end;
      }
      if (tok_end > tok_start) {
        out.append(input.substr(i, tok_start - i));
        out.append("<redacted>");
        i = tok_end;
        continue;
      }
    }

    // Email addresses: <local>@<domain>.<tld>
    if (input[i] == '@' && !out.empty()) {
      size_t local_start = out.size();
      while (local_start > 0 && is_email_local(static_cast<unsigned char>(out[local_start - 1]))) {
        --local_start;
      }
      size_t dom_end = i + 1;
      while (dom_end < input.size() && is_email_domain(static_cast<unsigned char>(input[dom_end]))) {
        ++dom_end;
      }
      const std::string_view domain = input.substr(i + 1, dom_end - (i + 1));
      const auto last_dot = domain.rfind('.');
      bool valid_tld = false;
      if (local_start < out.size() && last_dot != std::string_view::npos &&
          last_dot > 0 && domain.front() != '.' && domain.size() - last_dot - 1 >= 2) {
        const std::string_view tld = domain.substr(last_dot + 1);
        valid_tld = std::all_of(tld.begin(), tld.end(), [](unsigned char c) {
          return std::isalpha(c) != 0;
        });
      }
      if (valid_tld) {
        out.resize(local_start);
        out.append("<redacted-email>");
        i = dom_end;
        continue;
      }
    }

    out.push_back(input[i]);
    ++i;
  }
  return out;
}

inline uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }

// Streaming FIPS 180-4 SHA-256 (zero external dependencies, no full-payload copy).
class Sha256 {
 public:
  void update(const uint8_t* data, size_t len) {
    total_len_ += static_cast<uint64_t>(len);
    size_t offset = 0;
    if (buf_len_ > 0) {
      const size_t take = std::min(static_cast<size_t>(64) - buf_len_, len);
      std::copy(data, data + take, buf_.begin() + static_cast<std::ptrdiff_t>(buf_len_));
      buf_len_ += take;
      offset += take;
      if (buf_len_ == 64) {
        compress(buf_.data());
        buf_len_ = 0;
      }
    }
    while (offset + 64 <= len) {
      compress(data + offset);
      offset += 64;
    }
    if (offset < len) {
      const size_t rem = len - offset;
      std::copy(data + offset, data + len, buf_.begin());
      buf_len_ = rem;
    }
  }

  void update(std::string_view sv) {
    update(reinterpret_cast<const uint8_t*>(sv.data()), sv.size());
  }

  std::array<uint8_t, 32> finalize() {
    const uint64_t bit_len = total_len_ * 8ULL;
    buf_[buf_len_++] = 0x80;
    if (buf_len_ > 56) {
      std::fill(buf_.begin() + static_cast<std::ptrdiff_t>(buf_len_), buf_.end(), uint8_t{0});
      compress(buf_.data());
      buf_len_ = 0;
    }
    std::fill(buf_.begin() + static_cast<std::ptrdiff_t>(buf_len_), buf_.begin() + 56, uint8_t{0});
    for (int i = 0; i < 8; ++i) {
      buf_[56 + static_cast<size_t>(i)] = static_cast<uint8_t>((bit_len >> ((7 - i) * 8)) & 0xff);
    }
    compress(buf_.data());

    std::array<uint8_t, 32> digest{};
    for (size_t i = 0; i < 8; ++i) {
      digest[i * 4] = static_cast<uint8_t>((h_[i] >> 24) & 0xff);
      digest[i * 4 + 1] = static_cast<uint8_t>((h_[i] >> 16) & 0xff);
      digest[i * 4 + 2] = static_cast<uint8_t>((h_[i] >> 8) & 0xff);
      digest[i * 4 + 3] = static_cast<uint8_t>(h_[i] & 0xff);
    }
    return digest;
  }

  std::string finalize_hex() {
    static constexpr char hex[] = "0123456789abcdef";
    const auto d = finalize();
    std::string out;
    out.reserve(64);
    for (uint8_t b : d) {
      out.push_back(hex[b >> 4]);
      out.push_back(hex[b & 0xf]);
    }
    return out;
  }

 private:
  void compress(const uint8_t* block) {
    static constexpr std::array<uint32_t, 64> K = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4,
        0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe,
        0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f,
        0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7,
        0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc,
        0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b,
        0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116,
        0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7,
        0xc67178f2,
    };
    std::array<uint32_t, 64> w{};
    for (size_t i = 0; i < 16; ++i) {
      w[i] = (static_cast<uint32_t>(block[i * 4]) << 24) |
             (static_cast<uint32_t>(block[i * 4 + 1]) << 16) |
             (static_cast<uint32_t>(block[i * 4 + 2]) << 8) |
             static_cast<uint32_t>(block[i * 4 + 3]);
    }
    for (size_t i = 16; i < 64; ++i) {
      const uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h_[0], b = h_[1], c = h_[2], d = h_[3], e = h_[4], f = h_[5], g = h_[6],
             hh = h_[7];
    for (size_t i = 0; i < 64; ++i) {
      const uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
      const uint32_t ch = (e & f) ^ ((~e) & g);
      const uint32_t t1 = hh + s1 + ch + K[i] + w[i];
      const uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
      const uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
      const uint32_t t2 = s0 + maj;
      hh = g;
      g = f;
      f = e;
      e = d + t1;
      d = c;
      c = b;
      b = a;
      a = t1 + t2;
    }
    h_[0] += a;
    h_[1] += b;
    h_[2] += c;
    h_[3] += d;
    h_[4] += e;
    h_[5] += f;
    h_[6] += g;
    h_[7] += hh;
  }

  std::array<uint32_t, 8> h_ = {
      0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
      0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19,
  };
  std::array<uint8_t, 64> buf_{};
  size_t buf_len_ = 0;
  uint64_t total_len_ = 0;
};

inline std::string sha256_hex(std::string_view input) {
  Sha256 h;
  h.update(input);
  return h.finalize_hex();
}

inline std::string normalize_sha256(std::string_view raw) {
  std::string s = trim(raw);
  if (s.size() >= 7 && eq_ci(std::string_view(s).substr(0, 7), "sha256:")) {
    s.erase(0, 7);
  }
  if (s.size() != 64) {
    throw std::runtime_error("thoon: asset is missing a valid 64-character sha256 checksum");
  }
  for (unsigned char c : s) {
    if (!std::isxdigit(c)) {
      throw std::runtime_error("thoon: asset is missing a valid 64-character sha256 checksum");
    }
  }
  return lower(std::move(s));
}

/** Percent-encodes a path segment or query value. A "+" left as it is reads as a space. */
inline std::string url_encode(std::string_view text) {
  static constexpr char digits[] = "0123456789ABCDEF";
  std::string out;
  out.reserve(text.size());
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

struct UrlOrigin {
  std::string scheme;
  std::string host;
  uint16_t port = 0;

  bool operator==(const UrlOrigin& other) const {
    return scheme == other.scheme && host == other.host && port == other.port;
  }
  bool operator!=(const UrlOrigin& other) const { return !(*this == other); }
};

inline std::optional<UrlOrigin> parse_origin(std::string_view raw) {
  std::string s = trim(raw);
  const auto sep = s.find("://");
  if (sep == std::string::npos) return std::nullopt;
  std::string scheme = lower(s.substr(0, sep));
  if (scheme != "http" && scheme != "https") return std::nullopt;
  const auto rest = std::string_view(s).substr(sep + 3);
  const auto auth_end = rest.find_first_of("/?#");
  std::string_view auth = (auth_end == std::string_view::npos) ? rest : rest.substr(0, auth_end);
  if (auth.empty()) return std::nullopt;
  if (auth.find('@') != std::string_view::npos) return std::nullopt;
  std::string host;
  uint16_t port = 0;
  if (!auth.empty() && auth.front() == '[') {
    const auto close = auth.find(']');
    if (close == std::string_view::npos) return std::nullopt;
    host = lower(std::string(auth.substr(1, close - 1)));
    const auto tail = auth.substr(close + 1);
    if (!tail.empty()) {
      if (tail.front() != ':' || tail.size() == 1) return std::nullopt;
      unsigned long p = 0;
      for (char ch : tail.substr(1)) {
        if (!std::isdigit(static_cast<unsigned char>(ch))) return std::nullopt;
        p = p * 10 + static_cast<unsigned long>(ch - '0');
        if (p > 65535) return std::nullopt;
      }
      port = static_cast<uint16_t>(p);
    }
  } else if (const auto colon = auth.rfind(':'); colon != std::string_view::npos) {
    host = lower(std::string(auth.substr(0, colon)));
    const auto ps = auth.substr(colon + 1);
    if (ps.empty()) return std::nullopt;
    unsigned long p = 0;
    for (char ch : ps) {
      if (!std::isdigit(static_cast<unsigned char>(ch))) return std::nullopt;
      p = p * 10 + static_cast<unsigned long>(ch - '0');
      if (p > 65535) return std::nullopt;
    }
    port = static_cast<uint16_t>(p);
  } else {
    host = lower(std::string(auth));
  }
  if (host.empty()) return std::nullopt;
  if (port == 0) port = (scheme == "https") ? 443 : 80;
  return UrlOrigin{std::move(scheme), std::move(host), port};
}

inline bool is_trusted_url(std::string_view raw) {
  std::string s = trim(raw);
  const auto sep = s.find("://");
  if (sep == std::string::npos) return false;
  const std::string scheme = lower(s.substr(0, sep));
  const auto rest = std::string_view(s).substr(sep + 3);
  const auto auth_end = rest.find_first_of("/?#");
  const auto auth = (auth_end == std::string_view::npos) ? rest : rest.substr(0, auth_end);
  if (auth.empty() || auth.find('@') != std::string_view::npos) return false;
  if (scheme == "https") return true;
  if (scheme == "http") {
    const auto origin = parse_origin(s);
    if (!origin) return false;
    return origin->host == "localhost" || origin->host == "127.0.0.1" || origin->host == "::1";
  }
  return false;
}

inline std::string resolve_redirect_url(std::string_view base, std::string_view location) {
  std::string loc = trim(location);
  if (loc.empty()) throw std::runtime_error("thoon: empty redirect Location header");
  if (const auto sep = loc.find("://"); sep != std::string::npos) {
    const std::string scheme = lower(loc.substr(0, sep));
    if (scheme != "http" && scheme != "https") {
      throw std::runtime_error("thoon: redirect blocked (disallowed scheme: " + scheme + ")");
    }
    return loc;
  }
  if (const auto colon = loc.find(':'); colon != std::string::npos) {
    const auto prefix = std::string_view(loc).substr(0, colon);
    const bool looks_like_scheme =
        !prefix.empty() && prefix.find('/') == std::string_view::npos &&
        std::all_of(prefix.begin(), prefix.end(), [](unsigned char c) {
          return std::isalnum(c) || c == '+' || c == '-' || c == '.';
        });
    if (looks_like_scheme) {
      throw std::runtime_error("thoon: redirect blocked (disallowed scheme)");
    }
  }
  const auto sep = base.find("://");
  if (sep == std::string_view::npos) throw std::runtime_error("thoon: invalid base URL");
  const auto scheme = base.substr(0, sep);
  const auto rest = base.substr(sep + 3);
  const auto auth_end = rest.find_first_of("/?#");
  const auto origin = std::string(scheme) + "://" +
                      std::string(auth_end == std::string_view::npos ? rest : rest.substr(0, auth_end));
  if (loc.rfind("//", 0) == 0) {
    return std::string(scheme) + ":" + loc;
  }
  if (loc.front() == '/') {
    return origin + loc;
  }
  const auto path = (auth_end == std::string_view::npos) ? std::string_view("/") : rest.substr(auth_end);
  const auto pq = path.find_first_of("?#");
  const auto clean_path = (pq == std::string_view::npos) ? path : path.substr(0, pq);
  if (loc.front() == '?') {
    const auto base_path = clean_path.empty() ? std::string_view("/") : clean_path;
    return origin + std::string(base_path) + loc;
  }
  if (loc.front() == '#') {
    const auto hash = path.find('#');
    const auto no_frag = (hash == std::string_view::npos) ? path : path.substr(0, hash);
    const auto base_path = no_frag.empty() ? std::string_view("/") : no_frag;
    return origin + std::string(base_path) + loc;
  }
  const auto slash = clean_path.rfind('/');
  const auto dir = (slash == std::string_view::npos) ? std::string_view("/") : clean_path.substr(0, slash + 1);
  return origin + std::string(dir) + loc;
}

inline void strip_sensitive_headers(std::vector<std::pair<std::string, std::string>>& headers) {
  headers.erase(std::remove_if(headers.begin(), headers.end(), [](const auto& kv) {
                  return eq_ci(kv.first, "Authorization") || eq_ci(kv.first, "X-License-Key") ||
                         eq_ci(kv.first, "X-Device-Id") || eq_ci(kv.first, "Cookie");
                }),
                headers.end());
}

inline std::string normalize_platform(std::string_view platform) {
  const std::string p = lower(trim(platform));
  if (p == "macos" || p == "osx" || p == "mac" || p == "darwin") return "darwin";
  if (p == "win32" || p == "win64" || p == "win" || p == "windows") return "windows";
  if (p == "linux" || p == "ios" || p == "android") return p;
  return p;
}

inline std::string normalize_arch(std::string_view arch) {
  const std::string a = lower(trim(arch));
  if (a == "arm64" || a == "arm64e" || a == "aarch64") return "aarch64";
  if (a == "x64" || a == "amd64" || a == "x86-64" || a == "x86_64") return "x86_64";
  if (a == "ia32" || a == "i386" || a == "i686" || a == "386" || a == "x86") return "x86";
  if (a == "arm" || a == "armv7l" || a == "armv7") return "armv7";
  if (a == "universal") return "universal";
  return a;
}

// Minimal recursive-descent RFC 8259 JSON parser (zero external dependencies).
namespace json {

struct Value {
  using Array = std::vector<Value>;
  using Object = std::map<std::string, Value>;

  std::variant<std::nullptr_t, bool, uint64_t, double, std::string, Array, Object> data = nullptr;

  bool is_null() const { return std::holds_alternative<std::nullptr_t>(data); }
  const std::string* as_string() const { return std::get_if<std::string>(&data); }
  const bool* as_bool() const { return std::get_if<bool>(&data); }
  const double* as_number() const { return std::get_if<double>(&data); }
  const uint64_t* as_u64() const { return std::get_if<uint64_t>(&data); }
  const Array* as_array() const { return std::get_if<Array>(&data); }
  const Object* as_object() const { return std::get_if<Object>(&data); }

  const Value* get(const std::string& key) const {
    const auto* obj = as_object();
    if (!obj) return nullptr;
    const auto it = obj->find(key);
    return (it == obj->end()) ? nullptr : &it->second;
  }

  std::optional<std::string> get_string(const std::string& key) const {
    const auto* v = get(key);
    if (!v) return std::nullopt;
    const auto* s = v->as_string();
    return s ? std::optional<std::string>(*s) : std::nullopt;
  }

  std::optional<bool> get_bool(const std::string& key) const {
    const auto* v = get(key);
    if (!v) return std::nullopt;
    const auto* b = v->as_bool();
    return b ? std::optional<bool>(*b) : std::nullopt;
  }

  std::optional<uint64_t> get_u64(const std::string& key) const {
    const auto* v = get(key);
    if (!v) return std::nullopt;
    if (const auto* u = v->as_u64()) return *u;
    const auto* n = v->as_number();
    // 0x1p64 == 2^64 == 18446744073709551616.0 (exact in IEEE-754 double).
    if (!n || !std::isfinite(*n) || *n < 0.0 || *n >= 0x1p64 || std::floor(*n) != *n) {
      return std::nullopt;
    }
    return static_cast<uint64_t>(*n);
  }
};

class Parser {
 public:
  explicit Parser(std::string_view input) : s_(input) {}

  Value parse() {
    skip_ws();
    Value v = parse_value(0);
    skip_ws();
    if (pos_ != s_.size()) throw std::runtime_error("thoon: unexpected trailing JSON token");
    return v;
  }

 private:
  static constexpr size_t kMaxDepth = 64;

  void skip_ws() {
    while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\r' || s_[pos_] == '\n')) {
      ++pos_;
    }
  }

  void expect(std::string_view tok) {
    if (s_.substr(pos_, tok.size()) != tok) {
      throw std::runtime_error("thoon: unexpected JSON token");
    }
    pos_ += tok.size();
  }

  static void append_utf8(std::string& out, uint32_t cp) {
    if (cp <= 0x7F) {
      out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FF) {
      out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0xFFFF) {
      out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp <= 0x10FFFF) {
      out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
      out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
      throw std::runtime_error("thoon: invalid unicode code point");
    }
  }

  uint16_t parse_hex4() {
    if (pos_ + 4 > s_.size()) throw std::runtime_error("thoon: short \\u escape");
    uint16_t val = 0;
    for (int i = 0; i < 4; ++i) {
      const char c = s_[pos_++];
      uint16_t d = 0;
      if (c >= '0' && c <= '9') d = static_cast<uint16_t>(c - '0');
      else if (c >= 'a' && c <= 'f') d = static_cast<uint16_t>(c - 'a' + 10);
      else if (c >= 'A' && c <= 'F') d = static_cast<uint16_t>(c - 'A' + 10);
      else throw std::runtime_error("thoon: invalid hex digit in \\u escape");
      val = static_cast<uint16_t>((val << 4) | d);
    }
    return val;
  }

  std::string parse_string() {
    expect("\"");
    std::string out;
    while (pos_ < s_.size()) {
      const unsigned char c = static_cast<unsigned char>(s_[pos_++]);
      if (c == '"') return out;
      if (c == '\\') {
        if (pos_ >= s_.size()) throw std::runtime_error("thoon: unterminated JSON escape");
        const char esc = s_[pos_++];
        switch (esc) {
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          case '/': out.push_back('/'); break;
          case 'b': out.push_back('\b'); break;
          case 'f': out.push_back('\f'); break;
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          case 'u': {
            const uint16_t code = parse_hex4();
            if (code >= 0xD800 && code <= 0xDBFF) {
              if (s_.substr(pos_, 2) != "\\u") {
                throw std::runtime_error("thoon: missing low surrogate");
              }
              pos_ += 2;
              const uint16_t low = parse_hex4();
              if (low < 0xDC00 || low > 0xDFFF) {
                throw std::runtime_error("thoon: invalid low surrogate");
              }
              const uint32_t cp =
                  0x10000U + ((static_cast<uint32_t>(code - 0xD800U) << 10) |
                              static_cast<uint32_t>(low - 0xDC00U));
              append_utf8(out, cp);
            } else if (code >= 0xDC00 && code <= 0xDFFF) {
              throw std::runtime_error("thoon: unexpected low surrogate");
            } else {
              append_utf8(out, code);
            }
            break;
          }
          default: throw std::runtime_error("thoon: invalid JSON escape sequence");
        }
      } else if (c < 0x20) {
        throw std::runtime_error("thoon: unescaped control character in JSON string");
      } else {
        out.push_back(static_cast<char>(c));
      }
    }
    throw std::runtime_error("thoon: unterminated JSON string");
  }

  Value parse_number() {
    const size_t start = pos_;
    const bool negative = (pos_ < s_.size() && s_[pos_] == '-');
    if (negative) ++pos_;
    if (pos_ >= s_.size()) throw std::runtime_error("thoon: invalid JSON number");
    if (s_[pos_] == '0') {
      ++pos_;
    } else if (s_[pos_] >= '1' && s_[pos_] <= '9') {
      while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
    } else {
      throw std::runtime_error("thoon: invalid JSON number");
    }
    bool is_float = false;
    if (pos_ < s_.size() && s_[pos_] == '.') {
      is_float = true;
      ++pos_;
      const size_t frac = pos_;
      while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
      if (pos_ == frac) throw std::runtime_error("thoon: invalid JSON number fraction");
    }
    if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
      is_float = true;
      ++pos_;
      if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
      const size_t exp = pos_;
      while (pos_ < s_.size() && s_[pos_] >= '0' && s_[pos_] <= '9') ++pos_;
      if (pos_ == exp) throw std::runtime_error("thoon: invalid JSON number exponent");
    }
    const std::string_view raw = s_.substr(start, pos_ - start);
    if (!negative && !is_float) {
      uint64_t uval = 0;
      bool overflow = false;
      constexpr uint64_t kMax = std::numeric_limits<uint64_t>::max();
      for (char c : raw) {
        const uint64_t d = static_cast<uint64_t>(c - '0');
        if (uval > (kMax - d) / 10) {
          overflow = true;
          break;
        }
        uval = uval * 10 + d;
      }
      if (!overflow) return Value{uval};
    }
    std::istringstream iss{std::string(raw)};
    iss.imbue(std::locale::classic());
    double val = 0.0;
    iss >> val;
    if (!std::isfinite(val) || (iss.fail() && val != 0.0) || !iss.eof()) {
      throw std::runtime_error("thoon: JSON number out of range");
    }
    return Value{val};
  }

  Value parse_array(size_t depth) {
    if (depth > kMaxDepth) throw std::runtime_error("thoon: JSON nesting depth exceeded");
    expect("[");
    skip_ws();
    Value::Array arr;
    if (pos_ < s_.size() && s_[pos_] == ']') {
      ++pos_;
      return Value{std::move(arr)};
    }
    for (;;) {
      arr.push_back(parse_value(depth));
      skip_ws();
      if (pos_ >= s_.size()) throw std::runtime_error("thoon: unterminated JSON array");
      if (s_[pos_] == ',') {
        ++pos_;
        continue;
      }
      if (s_[pos_] == ']') {
        ++pos_;
        return Value{std::move(arr)};
      }
      throw std::runtime_error("thoon: expected ',' or ']' in JSON array");
    }
  }

  Value parse_object(size_t depth) {
    if (depth > kMaxDepth) throw std::runtime_error("thoon: JSON nesting depth exceeded");
    expect("{");
    skip_ws();
    Value::Object obj;
    if (pos_ < s_.size() && s_[pos_] == '}') {
      ++pos_;
      return Value{std::move(obj)};
    }
    for (;;) {
      skip_ws();
      if (pos_ >= s_.size() || s_[pos_] != '"') {
        throw std::runtime_error("thoon: expected string key in JSON object");
      }
      std::string key = parse_string();
      skip_ws();
      expect(":");
      Value val = parse_value(depth);
      obj.insert_or_assign(std::move(key), std::move(val));
      skip_ws();
      if (pos_ >= s_.size()) throw std::runtime_error("thoon: unterminated JSON object");
      if (s_[pos_] == ',') {
        ++pos_;
        continue;
      }
      if (s_[pos_] == '}') {
        ++pos_;
        return Value{std::move(obj)};
      }
      throw std::runtime_error("thoon: expected ',' or '}' in JSON object");
    }
  }

  Value parse_value(size_t depth) {
    if (depth > kMaxDepth) throw std::runtime_error("thoon: JSON nesting depth exceeded");
    skip_ws();
    if (pos_ >= s_.size()) throw std::runtime_error("thoon: unexpected end of JSON");
    const char c = s_[pos_];
    if (c == 'n') {
      expect("null");
      return Value{nullptr};
    }
    if (c == 't') {
      expect("true");
      return Value{true};
    }
    if (c == 'f') {
      expect("false");
      return Value{false};
    }
    if (c == '"') return Value{parse_string()};
    if (c == '[') return parse_array(depth + 1);
    if (c == '{') return parse_object(depth + 1);
    if (c == '-' || (c >= '0' && c <= '9')) return parse_number();
    throw std::runtime_error("thoon: unexpected character in JSON");
  }

  std::string_view s_;
  size_t pos_ = 0;
};

inline Value parse(std::string_view input) { return Parser(input).parse(); }

}  // namespace json

inline std::optional<RollbackDirective> parse_rollback_directive(const json::Value* val) {
  if (!val || !val->as_object()) return std::nullopt;
  if (val->get_bool("recommended") != true) return std::nullopt;
  const auto from_ver = val->get_string("fromVersion");
  const auto to_ver = val->get_string("toVersion");
  if (!from_ver || from_ver->empty() || !to_ver || to_ver->empty()) return std::nullopt;
  const auto raw_reason = val->get_string("reason").value_or("");
  if (raw_reason != "halted" && raw_reason != "yanked") return std::nullopt;
  return RollbackDirective{true, *from_ver, *to_ver, raw_reason,
                           val->get_bool("critical").value_or(false)};
}

inline Release parse_release(std::string_view text) {
  const auto root = json::parse(text);
  const auto version = root.get_string("version");
  if (!version) throw std::runtime_error("thoon: missing version in feed");

  Release rel;
  rel.release_id = root.get_string("releaseId");
  rel.version = *version;
  rel.channel = root.get_string("channel");
  rel.notes = root.get_string("notes");
  rel.published_at = root.get_string("publishedAt");
  rel.critical = root.get_bool("critical").value_or(false);

  if (const auto* arr_val = root.get("assets")) {
    if (const auto* arr = arr_val->as_array()) {
      for (const auto& item : *arr) {
        const auto url = item.get_string("url");
        if (!url || !is_trusted_url(*url)) continue;
        rel.assets.push_back(Asset{
            item.get_string("id").value_or(""),
            item.get_string("platform").value_or("any"),
            item.get_string("arch").value_or("universal"),
            item.get_string("kind").value_or("full"),
            item.get_string("variant").value_or("default"),
            item.get_string("component").value_or("main"),
            item.get_string("fileName").value_or(""),
            item.get_u64("sizeBytes"),
            item.get_string("sha256").value_or(""),
            *url,
        });
      }
    }
  }
  if (const auto* dist_val = root.get("distributions")) {
    if (const auto* arr = dist_val->as_array()) {
      for (const auto& item : *arr) {
        const auto eco = item.get_string("ecosystem");
        const auto pkg = item.get_string("packageId");
        if (!eco || eco->empty() || !pkg || pkg->empty()) continue;
        std::optional<int64_t> checked_at_ms;
        if (const auto u = item.get_u64("checkedAtMs")) {
          if (*u <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) {
            checked_at_ms = static_cast<int64_t>(*u);
          }
        }
        rel.distributions.push_back(DistributionStatus{
            *eco,
            *pkg,
            item.get_string("version"),
            item.get_string("status").value_or("unchecked"),
            checked_at_ms,
        });
      }
    }
  }
  rel.rollback = parse_rollback_directive(root.get("rollback"));
  return rel;
}

inline ManualUpdateDetails parse_manual_update(std::string_view text) {
  ManualUpdateDetails out;
  try {
    const auto root = json::parse(text);
    const auto* err = root.get("error");
    const auto* details = err ? err->get("details") : nullptr;
    if (!details) return out;
    out.minimum_version = details->get_string("minimumVersion");
    out.latest_version = details->get_string("latestVersion");
    out.notes = details->get_string("notes");
  } catch (const std::exception&) {
    // Malformed 426 bodies leave details empty.
  }
  return out;
}

inline ChangelogPage parse_changelog(std::string_view text) {
  const auto root = json::parse(text);
  ChangelogPage page;
  page.project = root.get_string("project").value_or("");
  page.channel = root.get_string("channel").value_or("");
  page.next_cursor = root.get_string("nextCursor");
  if (const auto* arr_val = root.get("releases")) {
    if (const auto* arr = arr_val->as_array()) {
      for (const auto& item : *arr) {
        const auto version = item.get_string("version");
        if (!version) continue;
        auto url = item.get_string("url");
        if (url && !is_trusted_url(*url)) url.reset();
        page.releases.push_back(ChangelogEntry{
            item.get_string("id").value_or(""),
            *version,
            item.get_string("channel").value_or(""),
            item.get_string("notes"),
            item.get_string("publishedAt"),
            item.get_bool("critical").value_or(false),
            std::move(url),
        });
      }
    }
  }
  return page;
}

inline std::string random_hex_suffix() {
  static constexpr char kHex[] = "0123456789abcdef";
  std::random_device rd;
  std::string out;
  out.reserve(32);
  for (int i = 0; i < 4; ++i) {
    const uint32_t v = rd();
    for (int shift = 28; shift >= 0; shift -= 4) {
      out.push_back(kHex[(v >> shift) & 0xf]);
    }
  }
  return out;
}

inline void write_exclusive_temp_file(const std::filesystem::path& parent,
                                      const std::vector<uint8_t>& bytes,
                                      std::filesystem::path& created_path) {
  for (int attempt = 0; attempt < 8; ++attempt) {
    const auto candidate = parent / (".thoon-tmp-" + random_hex_suffix());
#if defined(_WIN32)
    int fd = -1;
    const errno_t open_err = ::_wsopen_s(&fd, candidate.c_str(),
                                         _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY,
                                         _SH_DENYRW,
                                         _S_IREAD | _S_IWRITE);
    if (open_err != 0 || fd < 0) {
      if (open_err == EEXIST) continue;
      throw std::runtime_error("thoon: failed to create exclusive temp file");
    }
    created_path = candidate;
    bool closed = false;
    try {
      size_t written = 0;
      while (written < bytes.size()) {
        const unsigned int chunk = static_cast<unsigned int>(
            std::min<size_t>(bytes.size() - written, 1U << 20));
        const int n = ::_write(fd, bytes.data() + written, chunk);
        if (n < 0) {
          throw std::runtime_error("thoon: failed to write temp file");
        }
        written += static_cast<size_t>(n);
      }
      closed = true;
      if (::_close(fd) != 0) {
        throw std::runtime_error("thoon: failed to close temp file");
      }
      return;
    } catch (...) {
      if (!closed) (void)::_close(fd);
      throw;
    }
#else
    int flags = O_CREAT | O_EXCL | O_WRONLY;
#ifdef O_NOFOLLOW
    flags |= O_NOFOLLOW;
#endif
#ifdef O_CLOEXEC
    flags |= O_CLOEXEC;
#endif
    const int fd = ::open(candidate.c_str(), flags, 0600);
    if (fd < 0) {
      if (errno == EEXIST) continue;
      throw std::runtime_error("thoon: failed to create exclusive temp file");
    }
    created_path = candidate;
    bool closed = false;
    try {
      size_t written = 0;
      while (written < bytes.size()) {
        const ssize_t n = ::write(fd, bytes.data() + written, bytes.size() - written);
        if (n < 0) {
          if (errno == EINTR) continue;
          throw std::runtime_error("thoon: failed to write temp file");
        }
        written += static_cast<size_t>(n);
      }
      closed = true;
      if (::close(fd) != 0) {
        throw std::runtime_error("thoon: failed to close temp file");
      }
      return;
    } catch (...) {
      if (!closed) (void)::close(fd);
      throw;
    }
#endif
  }
  throw std::runtime_error("thoon: failed to allocate unique temp file");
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
inline bool is_trusted_url(std::string_view url) { return detail::is_trusted_url(url); }

inline std::optional<std::string> env_option(const char* name) {
  if (!name || !*name) return std::nullopt;
  const char* raw = std::getenv(name);
  if (!raw) return std::nullopt;
  std::string val = detail::trim(raw);
  if (val.empty()) return std::nullopt;
  return val;
}

inline bool is_env_truthy(const char* name) {
  const auto val = env_option(name);
  if (!val) return false;
  const std::string low = detail::lower(*val);
  return low == "1" || low == "true" || low == "yes" || low == "on";
}

inline bool is_update_check_disabled() {
  return is_env_truthy("THOON_NO_UPDATE_CHECK");
}

inline EnvOptions resolve_env_options() {
  EnvOptions out;
  out.base_url = env_option("THOON_BASE_URL");
  out.channel = env_option("THOON_CHANNEL");
  out.license_key = env_option("THOON_LICENSE_KEY");
  out.device_id = env_option("THOON_DEVICE_ID");
  out.campaign = env_option("THOON_CAMPAIGN");
  out.no_update_check = is_update_check_disabled();
  out.ci = is_env_truthy("CI");
  const char* no_color = std::getenv("NO_COLOR");
  out.no_color = (no_color != nullptr && *no_color != '\0');
  return out;
}

inline std::string_view install_source_name(InstallSource source) {
  switch (source) {
    case InstallSource::Homebrew: return "homebrew";
    case InstallSource::HomebrewCask: return "homebrew-cask";
    case InstallSource::Winget: return "winget";
    case InstallSource::Scoop: return "scoop";
    case InstallSource::Chocolatey: return "chocolatey";
    case InstallSource::Cargo: return "cargo";
    case InstallSource::Apt: return "apt";
    case InstallSource::Rpm: return "rpm";
    case InstallSource::Aur: return "aur";
    case InstallSource::Flatpak: return "flatpak";
    case InstallSource::Snap: return "snap";
    case InstallSource::Nix: return "nix";
    case InstallSource::MacAppStore: return "mac-app-store";
    case InstallSource::MicrosoftStore: return "microsoft-store";
    case InstallSource::AppImage: return "appimage";
    case InstallSource::Direct: return "direct";
    case InstallSource::Unknown: return "unknown";
  }
  return "unknown";
}

inline bool is_read_only_pm(InstallSource source) {
  switch (source) {
    case InstallSource::Nix:
    case InstallSource::Flatpak:
    case InstallSource::Snap:
    case InstallSource::MacAppStore:
    case InstallSource::MicrosoftStore:
      return true;
    default:
      return false;
  }
}

inline bool is_package_manager(InstallSource source) {
  return source != InstallSource::Direct &&
         source != InstallSource::AppImage &&
         source != InstallSource::Unknown;
}

inline std::optional<std::string> pm_upgrade_command(InstallSource source,
                                                     std::string_view package_id) {
  const std::string pkg = detail::trim(package_id);
  if (pkg.empty()) return std::nullopt;
  switch (source) {
    case InstallSource::Homebrew: return "brew upgrade " + pkg;
    case InstallSource::HomebrewCask: return "brew upgrade --cask " + pkg;
    case InstallSource::Winget: return "winget upgrade --id " + pkg;
    case InstallSource::Scoop: return "scoop update " + pkg;
    case InstallSource::Chocolatey: return "choco upgrade " + pkg + " -y";
    case InstallSource::Cargo: return "cargo install " + pkg;
    case InstallSource::Apt: return "sudo apt update && sudo apt install --only-upgrade " + pkg;
    case InstallSource::Rpm: return "sudo dnf upgrade " + pkg;
    case InstallSource::Aur: return "yay -S " + pkg;
    case InstallSource::Flatpak: return "flatpak update " + pkg;
    case InstallSource::Snap: return "sudo snap refresh " + pkg;
    case InstallSource::Nix: return "nix profile upgrade " + pkg;
    case InstallSource::MacAppStore: return "mas upgrade " + pkg;
    case InstallSource::MicrosoftStore:
    case InstallSource::AppImage:
    case InstallSource::Direct:
    case InstallSource::Unknown:
      return std::nullopt;
  }
  return std::nullopt;
}

inline bool matches_ecosystem(InstallSource source, std::string_view ecosystem) {
  const std::string eco = detail::lower(detail::trim(ecosystem));
  switch (source) {
    case InstallSource::Homebrew:
    case InstallSource::HomebrewCask:
      return eco == "homebrew" || eco == "brew" || eco == "homebrew-cask" || eco == "brew-cask";
    case InstallSource::Winget: return eco == "winget";
    case InstallSource::Scoop: return eco == "scoop";
    case InstallSource::Chocolatey: return eco == "chocolatey" || eco == "choco";
    case InstallSource::Cargo: return eco == "cargo" || eco == "crates.io" || eco == "crates";
    case InstallSource::Apt: return eco == "apt" || eco == "deb" || eco == "debian" || eco == "ubuntu";
    case InstallSource::Rpm: return eco == "rpm" || eco == "dnf" || eco == "yum" || eco == "fedora";
    case InstallSource::Aur: return eco == "aur" || eco == "arch" || eco == "pacman";
    case InstallSource::Flatpak: return eco == "flatpak";
    case InstallSource::Snap: return eco == "snap";
    case InstallSource::Nix: return eco == "nix";
    case InstallSource::MacAppStore: return eco == "mac-app-store" || eco == "mas" || eco == "appstore";
    case InstallSource::MicrosoftStore: return eco == "microsoft-store" || eco == "msstore";
    case InstallSource::AppImage: return eco == "appimage";
    case InstallSource::Direct: return eco == "direct";
    case InstallSource::Unknown: return false;
  }
  return false;
}

inline InstallSource detect_install_source(const std::string& exe_path) {
  if (detail::trim(exe_path).empty()) return InstallSource::Unknown;
  std::string normalized = exe_path;
  std::replace(normalized.begin(), normalized.end(), '\\', '/');
  normalized = detail::lower(std::move(normalized));

  if (normalized.rfind("/nix/store/", 0) == 0 ||
      normalized.find("/.nix-profile/") != std::string::npos) {
    return InstallSource::Nix;
  }
  if (normalized.rfind("/app/", 0) == 0 && normalized.rfind("/applications/", 0) != 0) {
    return InstallSource::Flatpak;
  }
  if (normalized.rfind("/snap/", 0) == 0) {
    return InstallSource::Snap;
  }
  if (normalized.find("/caskroom/") != std::string::npos) {
    return InstallSource::HomebrewCask;
  }
  if (normalized.find("/cellar/") != std::string::npos ||
      normalized.find("/homebrew/") != std::string::npos ||
      normalized.find("/linuxbrew/") != std::string::npos) {
    return InstallSource::Homebrew;
  }
  if (normalized.find("/windowsapps/") != std::string::npos) {
    return InstallSource::MicrosoftStore;
  }
  if (normalized.find("/microsoft/winget/") != std::string::npos) {
    return InstallSource::Winget;
  }
  if (normalized.find("/scoop/apps/") != std::string::npos ||
      normalized.find("/scoop/shims/") != std::string::npos) {
    return InstallSource::Scoop;
  }
  if (normalized.find("/chocolatey/") != std::string::npos) {
    return InstallSource::Chocolatey;
  }
  if (normalized.find("/.cargo/bin/") != std::string::npos) {
    return InstallSource::Cargo;
  }
  if (normalized.size() >= 9 &&
      normalized.compare(normalized.size() - 9, 9, ".appimage") == 0) {
    return InstallSource::AppImage;
  }
  if (normalized.find("/contents/_masreceipt/") != std::string::npos) {
    return InstallSource::MacAppStore;
  }
  if (normalized.rfind("/usr/bin/", 0) == 0 || normalized.rfind("/usr/sbin/", 0) == 0) {
    std::error_code ec;
    if (std::filesystem::exists("/var/lib/dpkg/status", ec)) return InstallSource::Apt;
    if (std::filesystem::exists("/var/lib/pacman", ec)) return InstallSource::Aur;
    if (std::filesystem::exists("/var/lib/rpm", ec)) return InstallSource::Rpm;
  }
  return InstallSource::Direct;
}

namespace detail {
inline const DistributionStatus* find_distribution(
    const std::vector<DistributionStatus>& distributions,
    InstallSource source,
    std::string_view package_id) {
  const std::string pkg = trim(package_id);
  if (!pkg.empty()) {
    for (const auto& d : distributions) {
      if (matches_ecosystem(source, d.ecosystem) && eq_ci(d.package_id, pkg)) {
        return &d;
      }
    }
  }
  for (const auto& d : distributions) {
    if (matches_ecosystem(source, d.ecosystem)) {
      return &d;
    }
  }
  return nullptr;
}

inline bool is_distribution_available(const DistributionStatus& dist,
                                      std::string_view target_version) {
  const std::string st = lower(trim(dist.status));
  const bool ok = st == "available" || st == "published" || st == "ok" ||
                  st == "ready" || st == "up_to_date" || st == "synced";
  if (!ok) return false;
  return !dist.version.has_value() || trim(*dist.version) == target_version;
}
}  // namespace detail

inline UpdatePlan plan_update(const UpdateCheck& check,
                              InstallSource source,
                              std::string_view package_id = "",
                              const UpdatePolicy& policy = {}) {
  UpdatePlan plan;
  plan.source = source;

  if (check.status == UpdateStatus::UpToDate || check.status == UpdateStatus::NotModified) {
    plan.kind = UpdatePlanKind::None;
    return plan;
  }

  if (check.status == UpdateStatus::ManualUpdateRequired) {
    const auto latest = check.manual_update ? check.manual_update->latest_version : std::nullopt;
    const std::string notes = (check.manual_update && check.manual_update->notes &&
                               !check.manual_update->notes->empty())
                                  ? *check.manual_update->notes
                                  : "";
    if (is_package_manager(source) && !is_read_only_pm(source) && latest) {
      if (auto cmd = pm_upgrade_command(source, package_id)) {
        plan.kind = UpdatePlanKind::PackageManager;
        plan.version = latest;
        plan.command = std::move(cmd);
        plan.available = true;
        plan.reason = notes.empty() ? "manual update required via package manager" : notes;
        return plan;
      }
    }
    plan.kind = UpdatePlanKind::Manual;
    plan.version = latest;
    plan.reason = notes.empty() ? "manual update required" : notes;
    return plan;
  }

  if (!check.release) {
    plan.kind = UpdatePlanKind::None;
    return plan;
  }
  const auto& rel = *check.release;
  const auto& dists = !rel.distributions.empty() ? rel.distributions : check.distributions;

  if (is_read_only_pm(source)) {
    const auto* dist = detail::find_distribution(dists, source, package_id);
    plan.kind = UpdatePlanKind::PackageManager;
    plan.version = rel.version;
    plan.command = pm_upgrade_command(source, package_id);
    plan.available = (dist == nullptr) || detail::is_distribution_available(*dist, rel.version);
    plan.reason = std::string(install_source_name(source)) +
                  " installs are read-only; self-update disabled";
    return plan;
  }

  if (!is_package_manager(source) || policy.prefer_self_update) {
    plan.kind = UpdatePlanKind::SelfUpdate;
    plan.version = rel.version;
    plan.critical = rel.critical;
    plan.bypassed_pm = is_package_manager(source) && policy.prefer_self_update;
    plan.reason = "direct self-update";
    return plan;
  }

  if (rel.critical && policy.allow_critical_bypass) {
    plan.kind = UpdatePlanKind::SelfUpdate;
    plan.version = rel.version;
    plan.critical = true;
    plan.bypassed_pm = true;
    plan.reason = "critical release bypassed " + std::string(install_source_name(source)) +
                  " package manager";
    return plan;
  }

  const auto* dist = detail::find_distribution(dists, source, package_id);
  const bool available = dist ? detail::is_distribution_available(*dist, rel.version)
                              : !policy.require_pm_availability;
  plan.kind = UpdatePlanKind::PackageManager;
  plan.version = rel.version;
  plan.command = pm_upgrade_command(source, package_id);
  plan.available = available;
  plan.reason = available
                    ? ("update available via " + std::string(install_source_name(source)))
                    : ("waiting for " + std::string(install_source_name(source)) +
                       " package to publish " + rel.version);
  return plan;
}

inline UpdatePlan plan_rollback(const std::optional<RollbackDirective>& directive,
                                InstallSource source,
                                std::string_view package_id = "") {
  UpdatePlan plan;
  plan.source = source;
  if (!directive || !directive->recommended) {
    plan.kind = UpdatePlanKind::None;
    return plan;
  }
  if (is_read_only_pm(source)) {
    const auto cmd = pm_upgrade_command(source, package_id);
    plan.kind = UpdatePlanKind::Manual;
    plan.version = directive->to_version;
    plan.to_version = directive->to_version;
    plan.reason = std::string(install_source_name(source)) +
                  " is read-only; roll back manually to " + directive->to_version +
                  " (" + directive->reason + ")" +
                  (cmd ? (" via `" + *cmd + "`") : "");
    return plan;
  }
  plan.kind = UpdatePlanKind::Rollback;
  plan.from_version = directive->from_version;
  plan.to_version = directive->to_version;
  plan.version = directive->to_version;
  plan.critical = directive->critical;
  plan.reason = directive->reason;
  if (is_package_manager(source)) {
    plan.command = pm_upgrade_command(source, package_id);
  }
  return plan;
}

inline std::optional<Asset> select_asset(const std::vector<Asset>& assets,
                                         std::string_view platform,
                                         std::string_view arch) {
  const std::string target_platform = detail::normalize_platform(platform);
  const std::string target_arch = detail::normalize_arch(arch);
  auto pick = [&](std::string_view component) -> std::optional<Asset> {
    for (const auto& a : assets) {
      const std::string ap = detail::normalize_platform(a.platform);
      if (a.kind == "full" && a.component == component &&
          (ap == target_platform || ap == "any") &&
          detail::normalize_arch(a.arch) == target_arch) {
        return a;
      }
    }
    for (const auto& a : assets) {
      const std::string ap = detail::normalize_platform(a.platform);
      if (a.kind == "full" && a.component == component &&
          (ap == target_platform || ap == "any") &&
          detail::normalize_arch(a.arch) == "universal") {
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
      : opts_(std::move(options)),
        transport_(std::move(transport)),
        state_(std::make_shared<State>()) {
    opts_.org = detail::trim(opts_.org);
    opts_.project = detail::trim(opts_.project);
    opts_.current_version = detail::trim(opts_.current_version);
    if (opts_.org.empty() || opts_.project.empty()) {
      throw std::invalid_argument("thoon: org and project are required");
    }
    if (opts_.current_version.empty()) {
      throw std::invalid_argument("thoon: current_version is required");
    }
    opts_.channel = detail::trim(opts_.channel);
    if (opts_.channel.empty()) opts_.channel = "stable";

    opts_.base_url = detail::strip_trailing_slash(detail::trim(opts_.base_url));
    if (opts_.base_url.empty()) opts_.base_url = std::string(kDefaultBaseUrl);
    if (!detail::is_trusted_url(opts_.base_url)) {
      throw std::invalid_argument("thoon: untrusted base_url: " + opts_.base_url);
    }

    opts_.feed_base_url = detail::strip_trailing_slash(detail::trim(opts_.feed_base_url));
    if (!opts_.feed_base_url.empty() && !detail::is_trusted_url(opts_.feed_base_url)) {
      throw std::invalid_argument("thoon: untrusted feed_base_url: " + opts_.feed_base_url);
    }

    opts_.platform = opts_.platform.empty() ? default_platform()
                                            : detail::normalize_platform(opts_.platform);
    opts_.arch = opts_.arch.empty() ? default_arch() : detail::normalize_arch(opts_.arch);
    if (opts_.timeout_seconds <= 0) opts_.timeout_seconds = kDefaultMetadataTimeoutSec;
    state_->license_key = detail::trim(opts_.license_key);
  }

  const ClientOptions& options() const { return opts_; }

  void set_license_key(std::optional<std::string> key) {
    std::lock_guard<std::mutex> lock(state_->mu);
    state_->license_key = key ? detail::trim(*key) : std::string{};
    state_->etags.entries.clear();
    state_->etags.order.clear();
  }

  LicenseVerifyResult verify_license(std::optional<std::string> key = std::nullopt) const {
    std::string effective_key;
    if (key.has_value()) {
      effective_key = detail::trim(*key);
    } else {
      std::lock_guard<std::mutex> lock(state_->mu);
      effective_key = state_->license_key;
    }

    HttpRequest req;
    req.method = "POST";
    req.url = project_feed_root() + "/access/verify";
    req.timeout_seconds = opts_.timeout_seconds;
    add_headers(req, false);
    if (!effective_key.empty()) {
      req.headers.emplace_back("X-License-Key", effective_key);
    }
    req.headers.emplace_back("Content-Type", "application/json");
    req.body = "{\"key\":\"" + detail::json_escape(effective_key) + "\"}";

    HttpResponse res = execute_with_redirects(std::move(req));
    if (res.status != 200 && res.status != 401 && res.status != 403 &&
        (res.status < 200 || res.status >= 300)) {
      throw Error("thoon: license verification failed with HTTP " + std::to_string(res.status),
                  res.status,
                  (res.status == 429 || res.status == 503) ? res.retry_after_seconds()
                                                           : std::nullopt);
    }
    if (res.body.size() > kMaxJsonBytes) {
      throw std::runtime_error("thoon: license verification response exceeds 1 MiB limit");
    }

    const bool ok = res.status >= 200 && res.status < 300;
    LicenseVerifyResult out;
    try {
      const auto root = detail::json::parse(res.body);
      out.valid = root.get_bool("valid").value_or(false);
      out.access_mode = root.get_string("accessMode").value_or(ok ? "unknown" : "denied");
      if (const auto u = root.get_u64("maxPublishedAtMs")) {
        if (*u <= static_cast<uint64_t>(std::numeric_limits<int64_t>::max())) {
          out.max_published_at_ms = static_cast<int64_t>(*u);
        }
      }
      out.subject = root.get_string("subject");
      if (const auto* err = root.get("error")) {
        out.error_code = err->get_string("code");
        out.error_message = err->get_string("message");
      }
      return out;
    } catch (const std::exception&) {
      if (!ok) {
        out.valid = false;
        out.access_mode = "denied";
        out.error_code = "HTTP_" + std::to_string(res.status);
        out.error_message = "License verification answered " + std::to_string(res.status);
        return out;
      }
      throw;
    }
  }

  FeedUrls urls(std::string_view channel = "") const {
    const std::string base = feed_base(channel);
    return FeedUrls{
        base,
        base + "/generic.json",
        base + "/latest.json",
        base + "/electron",
        base + "/appcast.xml",
        base + "/appcast-windows.xml",
        base + "/changelog.json",
        base + "/github-releases.json",
    };
  }

  UpdateCheck check_update(const CheckUpdateOptions& opts = {}) const {
    std::string url = feed_base("") + "/generic.json?platform=" +
                      detail::url_encode(opts_.platform) +
                      "&arch=" + detail::url_encode(opts_.arch) +
                      "&currentVersion=" + detail::url_encode(opts_.current_version);
    if (auto v = detail::trim(opts.variant); !v.empty()) url += "&variant=" + detail::url_encode(v);
    if (auto c = detail::trim(opts.component); !c.empty()) url += "&component=" + detail::url_encode(c);
    if (auto os = detail::trim(opts.os_version); !os.empty()) url += "&osVersion=" + detail::url_encode(os);

    const std::string req_url = url;
    HttpRequest req;
    req.method = "GET";
    req.url = std::move(url);
    req.timeout_seconds = opts_.timeout_seconds;
    add_headers(req, true);
    req.headers.emplace_back("X-Thoon-Client-Version", opts_.current_version);

    std::string etag = detail::trim(opts.if_none_match);
    if (etag.empty()) {
      std::lock_guard<std::mutex> lock(state_->mu);
      etag = state_->etags.get(req_url);
    }
    if (!etag.empty()) req.headers.emplace_back("If-None-Match", etag);

    HttpResponse res = execute_with_redirects(std::move(req));

    UpdateCheck result;
    result.skew = read_skew(res);
    result.rollback = read_rollback_header(res);
    std::optional<std::string> resp_etag;
    if (auto raw_etag = res.header("ETag")) {
      std::string trimmed = detail::trim(*raw_etag);
      if (!trimmed.empty()) resp_etag = std::move(trimmed);
    }

    if (res.status == 204) {
      result.status = UpdateStatus::UpToDate;
      return result;
    }
    if (res.status == 304) {
      result.status = UpdateStatus::NotModified;
      if (resp_etag) {
        std::lock_guard<std::mutex> lock(state_->mu);
        state_->etags.put(req_url, *resp_etag);
      }
      result.etag = resp_etag.has_value() ? resp_etag
                                          : (etag.empty() ? std::nullopt : std::optional<std::string>(etag));
      return result;
    }
    if (res.status == 426) {
      result.status = UpdateStatus::ManualUpdateRequired;
      if (res.body.size() <= kMaxJsonBytes) {
        result.manual_update = detail::parse_manual_update(res.body);
      }
      return result;
    }
    if (res.status < 200 || res.status >= 300) {
      throw Error("thoon: update check failed with HTTP " + std::to_string(res.status),
                  res.status,
                  (res.status == 429 || res.status == 503) ? res.retry_after_seconds()
                                                           : std::nullopt);
    }
    if (res.body.size() > kMaxJsonBytes) {
      throw std::runtime_error("thoon: feed response exceeds 1 MiB limit");
    }
    Release rel = detail::parse_release(res.body);
    if (!rel.rollback && result.rollback) {
      rel.rollback = result.rollback;
    } else if (rel.rollback) {
      result.rollback = rel.rollback;
    }
    result.distributions = rel.distributions;
    if (resp_etag) {
      std::lock_guard<std::mutex> lock(state_->mu);
      state_->etags.put(req_url, *resp_etag);
    }
    result.status = UpdateStatus::Available;
    result.etag = resp_etag;
    result.asset = select_asset(rel.assets, opts_.platform, opts_.arch);
    result.release = std::move(rel);
    return result;
  }

  ChangelogPage changelog(const ChangelogOptions& opts = {}) const {
    std::string query;
    auto add_param = [&](std::string_view k, std::string_view v) {
      query += query.empty() ? "?" : "&";
      query += k;
      query += "=";
      query += detail::url_encode(v);
    };
    if (auto s = detail::trim(opts.since); !s.empty()) add_param("since", s);
    if (opts.limit > 0) {
      const int clamped = std::min(opts.limit, 100);
      add_param("limit", std::to_string(clamped));
    }
    if (auto c = detail::trim(opts.cursor); !c.empty()) add_param("cursor", c);

    const std::string req_url = feed_base("") + "/changelog.json" + query;
    HttpRequest req;
    req.method = "GET";
    req.url = req_url;
    req.timeout_seconds = opts_.timeout_seconds;
    add_headers(req, true);

    std::string etag = detail::trim(opts.if_none_match);
    if (etag.empty()) {
      std::lock_guard<std::mutex> lock(state_->mu);
      etag = state_->etags.get(req_url);
    }
    if (!etag.empty()) req.headers.emplace_back("If-None-Match", etag);

    HttpResponse res = execute_with_redirects(std::move(req));
    std::optional<std::string> resp_etag;
    if (auto raw_etag = res.header("ETag")) {
      std::string trimmed = detail::trim(*raw_etag);
      if (!trimmed.empty()) resp_etag = std::move(trimmed);
    }

    if (res.status == 304) {
      ChangelogPage page;
      page.project = opts_.project;
      page.channel = opts_.channel;
      page.not_modified = true;
      if (resp_etag) {
        std::lock_guard<std::mutex> lock(state_->mu);
        state_->etags.put(req_url, *resp_etag);
      }
      page.etag = resp_etag.has_value() ? resp_etag
                                        : (etag.empty() ? std::nullopt : std::optional<std::string>(etag));
      return page;
    }
    if (res.status != 200) {
      throw Error("thoon: changelog failed with HTTP " + std::to_string(res.status),
                  res.status,
                  (res.status == 429 || res.status == 503) ? res.retry_after_seconds()
                                                           : std::nullopt);
    }
    if (res.body.size() > kMaxJsonBytes) {
      throw std::runtime_error("thoon: changelog response exceeds 1 MiB limit");
    }
    ChangelogPage page = detail::parse_changelog(res.body);
    if (resp_etag) {
      std::lock_guard<std::mutex> lock(state_->mu);
      state_->etags.put(req_url, *resp_etag);
    }
    page.etag = resp_etag;
    return page;
  }

  std::vector<uint8_t> download_verified(const Asset& asset) const {
    const std::string expected = detail::normalize_sha256(asset.sha256);
    if (!detail::is_trusted_url(asset.url)) {
      throw std::runtime_error("thoon: untrusted asset URL: " + asset.url);
    }
    HttpRequest req;
    req.method = "GET";
    // Without auth/device/cookie headers, as the file can be on another server.
    req.url = asset.url;
    req.timeout_seconds = 0;
    HttpResponse res = execute_with_redirects(std::move(req));
    if (res.status < 200 || res.status >= 300) {
      throw Error("thoon: download failed with HTTP " + std::to_string(res.status),
                  res.status,
                  (res.status == 429 || res.status == 503) ? res.retry_after_seconds()
                                                           : std::nullopt);
    }
    const std::string actual = detail::sha256_hex(res.body);
    if (!detail::eq_ci(actual, expected)) {
      throw std::runtime_error("thoon: sha256 mismatch: expected " + expected + ", got " + actual);
    }
    std::vector<uint8_t> bytes(res.body.begin(), res.body.end());
    if (opts_.artifact_verifier && !opts_.artifact_verifier(bytes, asset)) {
      throw std::runtime_error("thoon: artifact verification rejected asset");
    }
    return bytes;
  }

  // Downloads asset to an exclusive randomized temp file in target_path's directory,
  // verifies SHA-256, and atomically renames into target_path. Removes temp file on any error.
  void download_verified_to_file(const Asset& asset,
                                 const std::filesystem::path& target_path) const {
    const auto bytes = download_verified(asset);
    const auto parent = target_path.has_parent_path() ? target_path.parent_path()
                                                      : std::filesystem::path(".");
    if (!parent.empty()) {
      std::filesystem::create_directories(parent);
    }
    std::filesystem::path tmp_path;
    try {
      detail::write_exclusive_temp_file(parent, bytes, tmp_path);
      std::filesystem::rename(tmp_path, target_path);
    } catch (...) {
      if (!tmp_path.empty()) {
        std::error_code ec;
        std::filesystem::remove(tmp_path, ec);
      }
      throw;
    }
  }

  void report_start(const ReportStartOptions& opts = {}) const {
    {
      std::lock_guard<std::mutex> lock(state_->mu);
      if (state_->telemetry_disabled) return;
    }
    std::string body = "{\"version\":\"" + detail::json_escape(opts_.current_version) +
                       "\",\"channel\":\"" + detail::json_escape(opts_.channel) +
                       "\",\"platform\":\"" + detail::json_escape(opts_.platform) +
                       "\",\"arch\":\"" + detail::json_escape(opts_.arch) + "\"";
    if (auto c = detail::trim(opts.campaign); !c.empty()) {
      body += ",\"campaign\":\"" + detail::json_escape(c) + "\"";
    }
    if (auto r = detail::trim(opts.rollback_from_version); !r.empty()) {
      body += ",\"rollbackFromVersion\":\"" + detail::json_escape(r) + "\"";
    }
    if (auto reason = detail::trim(opts.reboot_reason); !reason.empty()) {
      body += ",\"rebootReason\":\"" + detail::json_escape(reason) + "\"";
    }
    if (auto src = detail::trim(opts.install_source); !src.empty()) {
      body += ",\"installSource\":\"" + detail::json_escape(src) + "\"";
    }
    if (auto fmt = detail::trim(opts.packaging_format); !fmt.empty()) {
      body += ",\"packagingFormat\":\"" + detail::json_escape(fmt) + "\"";
    }
    if (opts.bypassed_pm.has_value()) {
      body += ",\"bypassedPm\":";
      body += (*opts.bypassed_pm ? "true" : "false");
    }
    if (auto libc = detail::trim(opts.libc); !libc.empty()) {
      body += ",\"libc\":\"" + detail::json_escape(libc) + "\"";
    }
    if (opts.emulated_arch.has_value()) {
      body += ",\"emulatedArch\":";
      body += (*opts.emulated_arch ? "true" : "false");
    }
    if (opts.update_duration_ms.has_value()) {
      body += ",\"updateDurationMs\":" + std::to_string(*opts.update_duration_ms);
    }
    body += "}";
    (void)post_report("boot-ok", std::move(body));
  }

  void report_crash(const CrashReport& report) const {
    {
      std::lock_guard<std::mutex> lock(state_->mu);
      if (state_->telemetry_disabled) return;
    }
    const std::string clean_msg =
        detail::truncate_utf8(detail::scrub_pii(report.message), kMaxCrashMessageBytes);
    const std::string clean_stack =
        detail::truncate_utf8(detail::scrub_pii(report.stack), kMaxCrashStackBytes);
    std::string body = "{\"version\":\"" + detail::json_escape(opts_.current_version) +
                       "\",\"channel\":\"" + detail::json_escape(opts_.channel) +
                       "\",\"platform\":\"" + detail::json_escape(opts_.platform) +
                       "\",\"arch\":\"" + detail::json_escape(opts_.arch) +
                       "\",\"errorType\":\"" + detail::json_escape(report.error_type) +
                       "\",\"message\":\"" + detail::json_escape(clean_msg) + "\"";
    if (!report.signature.empty()) {
      body += ",\"signature\":\"" + detail::json_escape(report.signature) + "\"";
    }
    if (!clean_stack.empty()) {
      body += ",\"stack\":\"" + detail::json_escape(clean_stack) + "\"";
    }
    if (!report.format.empty()) {
      body += ",\"format\":\"" + detail::json_escape(report.format) + "\"";
    }
    body += "}";
    (void)post_report("", std::move(body));
  }

 private:
  struct EtagCache {
    std::map<std::string, std::string> entries;
    std::vector<std::string> order;

    std::string get(const std::string& url) const {
      const auto it = entries.find(url);
      return it == entries.end() ? std::string{} : it->second;
    }

    void put(const std::string& url, std::string etag) {
      etag = detail::trim(etag);
      if (etag.empty()) return;
      auto it = entries.find(url);
      if (it != entries.end()) {
        it->second = std::move(etag);
        return;
      }
      if (entries.size() >= kMaxEtagEntries && !order.empty()) {
        entries.erase(order.front());
        order.erase(order.begin());
      }
      order.push_back(url);
      entries.emplace(url, std::move(etag));
    }
  };

  struct State {
    std::mutex mu;
    EtagCache etags;
    std::string license_key;
    bool telemetry_disabled = false;
  };

  std::string project_feed_root() const {
    if (!opts_.feed_base_url.empty()) {
      return opts_.feed_base_url;
    }
    return opts_.base_url + "/u/" + detail::url_encode(opts_.org) + "/" +
           detail::url_encode(opts_.project);
  }

  std::string feed_base(std::string_view channel) const {
    const std::string ch_trimmed = detail::trim(channel);
    const std::string_view ch = ch_trimmed.empty() ? std::string_view(opts_.channel) : ch_trimmed;
    return project_feed_root() + "/ch/" + detail::url_encode(ch);
  }

  std::optional<RollbackDirective> read_rollback_header(const HttpResponse& res) const {
    auto to_ver = detail::first_token_header(res, "X-Thoon-Rollback-To");
    if (!to_ver) return std::nullopt;
    return RollbackDirective{true, opts_.current_version, *to_ver, "halted", false};
  }

  static std::optional<Skew> read_skew(const HttpResponse& res) {
    auto min_ver = detail::first_token_header(res, "X-Thoon-Min-Version");
    auto status = detail::first_token_header(res, "X-Thoon-Skew-Status");
    auto offered_raw = detail::first_token_header(res, "X-Thoon-Offered");
    std::optional<bool> offered;
    if (offered_raw) {
      if (*offered_raw == "1") offered = true;
      else if (*offered_raw == "0") offered = false;
    }
    if (!min_ver && !status && !offered) return std::nullopt;
    return Skew{min_ver.value_or(""), status.value_or(""), offered};
  }

  void add_headers(HttpRequest& req, bool include_license) const {
    if (!opts_.device_id.empty()) req.headers.emplace_back("X-Device-Id", opts_.device_id);
    if (include_license) {
      std::string key;
      {
        std::lock_guard<std::mutex> lock(state_->mu);
        key = state_->license_key;
      }
      if (!key.empty()) req.headers.emplace_back("X-License-Key", std::move(key));
    }
  }

  HttpResponse execute_with_redirects(HttpRequest req) const {
    for (size_t hop = 0; hop <= kMaxRedirects; ++hop) {
      HttpResponse res = transport_(req);
      if (res.status != 301 && res.status != 302 && res.status != 303 &&
          res.status != 307 && res.status != 308) {
        return res;
      }
      const auto location = res.header("Location");
      if (!location) return res;

      const std::string next_url = detail::resolve_redirect_url(req.url, *location);
      if (!detail::is_trusted_url(next_url)) {
        throw std::runtime_error("thoon: redirect blocked (untrusted URL)");
      }
      const auto cur_origin = detail::parse_origin(req.url);
      const auto next_origin = detail::parse_origin(next_url);
      if (!cur_origin || !next_origin) {
        throw std::runtime_error("thoon: redirect blocked (invalid origin)");
      }
      if (cur_origin->scheme == "https" && next_origin->scheme == "http") {
        throw std::runtime_error("thoon: redirect blocked (HTTPS to HTTP downgrade)");
      }
      if (*cur_origin != *next_origin) {
        detail::strip_sensitive_headers(req.headers);
      }
      if ((res.status == 301 || res.status == 302 || res.status == 303) &&
          detail::eq_ci(req.method, "POST")) {
        req.method = "GET";
        req.body.clear();
        req.headers.erase(
            std::remove_if(req.headers.begin(), req.headers.end(), [](const auto& kv) {
              return detail::eq_ci(kv.first, "Content-Type") ||
                     detail::eq_ci(kv.first, "Content-Length");
            }),
            req.headers.end());
      }
      req.url = next_url;
    }
    throw std::runtime_error("thoon: exceeded maximum redirect limit");
  }

  HttpResponse post_report(std::string_view suffix, std::string body) const {
    HttpRequest req;
    req.method = "POST";
    req.url = opts_.base_url + "/c/" + detail::url_encode(opts_.project);
    if (!suffix.empty()) {
      req.url += "/";
      req.url += suffix;
    }
    req.url += "?org=" + detail::url_encode(opts_.org);
    req.timeout_seconds = std::min(opts_.timeout_seconds, kDefaultTelemetryTimeoutSec);
    add_headers(req, false);
    req.headers.emplace_back("Content-Type", "application/json");
    req.body = std::move(body);
    HttpResponse res = execute_with_redirects(std::move(req));
    if (res.status < 200 || res.status >= 300) {
      throw Error("thoon: report failed with HTTP " + std::to_string(res.status),
                  res.status,
                  (res.status == 429 || res.status == 503) ? res.retry_after_seconds()
                                                           : std::nullopt);
    }
    if (res.status == 204) {
      std::lock_guard<std::mutex> lock(state_->mu);
      state_->telemetry_disabled = true;
    } else if (res.status == 202 && !res.body.empty()) {
      try {
        const auto v = detail::json::parse(res.body);
        if (v.get_bool("accepted") == false && v.get_string("reason") == "zero_telemetry") {
          std::lock_guard<std::mutex> lock(state_->mu);
          state_->telemetry_disabled = true;
        }
      } catch (const std::exception&) {
      }
    }
    return res;
  }

  ClientOptions opts_;
  HttpTransport transport_;
  std::shared_ptr<State> state_;
};

}  // namespace thoon
