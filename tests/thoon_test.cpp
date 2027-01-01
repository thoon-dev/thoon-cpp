#include "thoon/curl.hpp"
#include "thoon/qt.hpp"
#include "thoon/thoon.hpp"
#include "thoon/winsparkle.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>

#define REQUIRE(cond)                                                                         \
  do {                                                                                        \
    if (!(cond)) {                                                                            \
      std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": " << #cond << "\n";           \
      std::exit(1);                                                                           \
    }                                                                                         \
  } while (0)

#define REQUIRE_THROWS(expr)                                                                  \
  do {                                                                                        \
    bool threw_ = false;                                                                      \
    try {                                                                                     \
      (void)(expr);                                                                           \
    } catch (const std::exception&) {                                                         \
      threw_ = true;                                                                          \
    }                                                                                         \
    if (!threw_) {                                                                            \
      std::cerr << "FAIL " << __FILE__ << ":" << __LINE__ << ": expected throw: " << #expr    \
                << "\n";                                                                      \
      std::exit(1);                                                                           \
    }                                                                                         \
  } while (0)

int main() {
  // Streaming SHA-256 vectors + chunked boundary checks
  REQUIRE(thoon::sha256_hex("") ==
          "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  REQUIRE(thoon::sha256_hex("abc") ==
          "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  for (size_t len : {size_t{55}, size_t{56}, size_t{63}, size_t{64}, size_t{65}, size_t{128}, size_t{1000}}) {
    const std::string data(len, 'x');
    const std::string expected = thoon::sha256_hex(data);
    thoon::detail::Sha256 h;
    for (size_t i = 0; i < data.size(); i += 17) {
      h.update(std::string_view(data).substr(i, std::min(size_t{17}, data.size() - i)));
    }
    REQUIRE(h.finalize_hex() == expected);
  }

  // Recursive-descent JSON edge cases (escapes, \uXXXX, UTF-16 surrogates, null, nested "version")
  {
    const auto v = thoon::detail::json::parse(
        R"({"version":"1.2.3","notes":"Fixes \"version\": \"9.9.9\" \u003cscript\u003e \uD83D\uDE80","extra":null,"critical":true,"size":42,"arr":[1,false,"a\/b"]})");
    REQUIRE(v.get_string("version") == "1.2.3");
    REQUIRE(v.get_string("notes") == "Fixes \"version\": \"9.9.9\" <script> \xF0\x9F\x9A\x80");
    REQUIRE(v.get("extra") && v.get("extra")->is_null());
    REQUIRE(v.get_bool("critical") == true);
    REQUIRE(v.get_u64("size") == 42U);
    REQUIRE(v.get("arr") && v.get("arr")->as_array() && v.get("arr")->as_array()->size() == 3);
    REQUIRE_THROWS(thoon::detail::json::parse(R"({"a":1} trailing)"));
    REQUIRE_THROWS(thoon::detail::json::parse(R"({"a":"\uD800"})"));
    REQUIRE_THROWS(thoon::detail::json::parse(R"({"a":01})"));
  }

  // Safe URL validation
  REQUIRE(thoon::is_trusted_url("https://api.thoon.dev/r/1"));
  REQUIRE(thoon::is_trusted_url("http://localhost:8787/r/1"));
  REQUIRE(thoon::is_trusted_url("http://127.0.0.1:8080/r/1"));
  REQUIRE(thoon::is_trusted_url("http://[::1]:8080/r/1"));
  REQUIRE(!thoon::is_trusted_url("http://example.com/r/1"));
  REQUIRE(!thoon::is_trusted_url("https://user:pass@example.com/r/1"));
  REQUIRE(!thoon::is_trusted_url("file:///etc/passwd"));

  // Option validation & normalization
  {
    thoon::ClientOptions bad;
    bad.org = "  ";
    bad.project = "app";
    bad.current_version = "1.0.0";
    REQUIRE_THROWS(thoon::Client(bad, [](const thoon::HttpRequest&) -> thoon::HttpResponse { return {}; }));

    bad.org = "acme";
    bad.current_version = "  ";
    REQUIRE_THROWS(thoon::Client(bad, [](const thoon::HttpRequest&) -> thoon::HttpResponse { return {}; }));

    bad.current_version = "1.0.0";
    bad.base_url = "http://evil.example.com";
    REQUIRE_THROWS(thoon::Client(bad, [](const thoon::HttpRequest&) -> thoon::HttpResponse { return {}; }));
  }

  // Full flow: 200 (with sha256: prefix + X-Thoon-Offered + notes containing "version"), 304, atomic file download, report_start, report_crash, changelog
  const std::string payload = "cpp-binary";
  const std::string digest = thoon::sha256_hex(payload);
  std::vector<thoon::HttpRequest> seen;

  thoon::ClientOptions opts;
  opts.org = " acme ";
  opts.project = " studio ";
  opts.channel = "  ";  // defaults to "stable"
  opts.current_version = "1.3.0+7";
  opts.platform = "macos";  // normalizes to darwin
  opts.arch = "arm64";      // normalizes to aarch64
  opts.device_id = "dev-1";
  opts.license_key = "lic-1";

  thoon::Client client(opts, [&](const thoon::HttpRequest& req) -> thoon::HttpResponse {
    seen.push_back(req);
    if (req.url.find("/generic.json") != std::string::npos) {
      bool has_etag = false;
      for (const auto& [k, v] : req.headers) {
        if (thoon::detail::eq_ci(k, "If-None-Match") && v == "\"etag-1\"") {
          has_etag = true;
          break;
        }
      }
      if (has_etag) {
        return {304, {{"ETag", "\"etag-1\""}, {"X-Thoon-Offered", "0"}}, ""};
      }
      return {
          200,
          {{"ETag", "\"etag-1\""},
           {"X-Thoon-Min-Version", "1.2.0"},
           {"X-Thoon-Skew-Status", "behind"},
           {"X-Thoon-Offered", "1"}},
          R"({"releaseId":"rel_1","version":"1.4.0","notes":"Faster \"version\": \"9.9.9\"","critical":true,"assets":[{"id":"a1","platform":"darwin","arch":"aarch64","kind":"full","component":"main","fileName":"app.zip","sizeBytes":10,"sha256":"sha256:)" +
              digest + R"(","url":"https://api.thoon.dev/r/a1"}]})",
      };
    }
    if (req.url.find("/changelog.json") != std::string::npos) {
      return {200,
              {{"ETag", "\"cl:1\""}},
              R"({"project":"studio","channel":"stable","releases":[{"id":"r1","version":"1.4.0","channel":"stable","notes":null,"publishedAt":"2026-01-01T00:00:00Z","critical":false,"url":"http://evil.example.com/bad"}],"nextCursor":"cur_2"})"};
    }
    if (req.url.find("/r/a1") != std::string::npos) {
      return {200, {}, payload};
    }
    return {202, {}, R"({"accepted":true})"};
  });

  auto check = client.check_update();
  REQUIRE(check.status == thoon::UpdateStatus::Available);
  REQUIRE(seen.back().url.find("platform=darwin&arch=aarch64&currentVersion=1.3.0%2B7") != std::string::npos);
  REQUIRE(check.release && check.release->version == "1.4.0");
  REQUIRE(check.release->notes == "Faster \"version\": \"9.9.9\"");
  REQUIRE(check.release->critical);
  REQUIRE(check.skew && check.skew->min_version == "1.2.0" && check.skew->offered == true);
  REQUIRE(check.asset.has_value());

  const auto bytes = client.download_verified(*check.asset);
  REQUIRE(std::string(bytes.begin(), bytes.end()) == payload);
  REQUIRE(seen.back().headers.empty());  // No auth/device/cookie headers on asset download

  // Atomic file download
  const auto tmp_dest = std::filesystem::temp_directory_path() / "thoon_cpp_atomic_test.bin";
  client.download_verified_to_file(*check.asset, tmp_dest);
  {
    std::ifstream in(tmp_dest, std::ios::binary);
    std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    REQUIRE(content == payload);
  }
  std::error_code ec;
  std::filesystem::remove(tmp_dest, ec);

  // Missing checksum fails pre-flight
  auto unhashed = *check.asset;
  unhashed.sha256.clear();
  const size_t before_preflight = seen.size();
  REQUIRE_THROWS(client.download_verified(unhashed));
  REQUIRE(seen.size() == before_preflight);

  // 304 NotModified via cached ETag
  auto check304 = client.check_update();
  REQUIRE(check304.status == thoon::UpdateStatus::NotModified);
  REQUIRE(check304.etag == "\"etag-1\"");
  REQUIRE(check304.skew && check304.skew->offered == false);

  // Changelog with cursor & untrusted URL stripping
  auto cl = client.changelog({"1.3.0+rc 1", 10, "cur_1", ""});
  REQUIRE(cl.next_cursor == "cur_2");
  REQUIRE(cl.etag == "\"cl:1\"");
  REQUIRE(cl.releases.size() == 1);
  REQUIRE(!cl.releases[0].notes.has_value());
  REQUIRE(!cl.releases[0].url.has_value());
  REQUIRE(seen.back().url.find("since=1.3.0%2Brc%201&limit=10&cursor=cur_1") != std::string::npos);

  // Report start with rollback fields & report crash
  client.report_start({"launch", "1.4.0", "ota_rollback"});
  REQUIRE(seen.back().body.find("\"rollbackFromVersion\":\"1.4.0\"") != std::string::npos);
  client.report_crash({"segfault", "boom", "cpp:main:42", "", ""});

  // 204 UpToDate and 426 ManualUpdateRequired
  {
    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "1.0.0";
    thoon::Client c204(o, [](const thoon::HttpRequest&) -> thoon::HttpResponse { return {204, {}, ""}; });
    REQUIRE(c204.check_update().status == thoon::UpdateStatus::UpToDate);

    thoon::Client c426(o, [](const thoon::HttpRequest&) -> thoon::HttpResponse {
      return {426,
              {{"X-Thoon-Skew-Status", "manual_update_required"}},
              R"({"error":{"details":{"minimumVersion":"2.0.0","latestVersion":"2.1.0","notes":"Reinstall"}}})"};
    });
    auto r426 = c426.check_update();
    REQUIRE(r426.status == thoon::UpdateStatus::ManualUpdateRequired);
    REQUIRE(r426.manual_update && r426.manual_update->minimum_version == "2.0.0");
    REQUIRE(r426.manual_update->latest_version == "2.1.0");
    REQUIRE(r426.manual_update->notes == "Reinstall");
  }

  // Redirect safety: cross-origin strip, HTTPS->HTTP block, non-HTTP block
  {
    std::vector<thoon::HttpRequest> rseen;
    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "1.0.0";
    o.platform = "linux";
    o.arch = "x86_64";
    o.device_id = "dev-1";
    o.license_key = "lic-1";

    thoon::Client credir(o, [&](const thoon::HttpRequest& req) -> thoon::HttpResponse {
      rseen.push_back(req);
      if (rseen.size() == 1) {
        return {302, {{"Location", "https://cdn.example.com/feed.json"}}, ""};
      }
      return {204, {}, ""};
    });
    REQUIRE(credir.check_update().status == thoon::UpdateStatus::UpToDate);
    REQUIRE(rseen.size() == 2);
    REQUIRE(rseen[1].headers.empty() || !rseen[1].headers[0].first.empty());
    bool leaked = false;
    for (const auto& [k, v] : rseen[1].headers) {
      (void)v;
      if (k == "X-License-Key" || k == "X-Device-Id" || k == "Authorization" || k == "Cookie") {
        leaked = true;
      }
    }
    REQUIRE(!leaked);

    thoon::Client cdowngrade(o, [](const thoon::HttpRequest&) -> thoon::HttpResponse {
      return {302, {{"Location", "http://insecure.example.com/feed.json"}}, ""};
    });
    REQUIRE_THROWS(cdowngrade.check_update());

    thoon::Client cfile(o, [](const thoon::HttpRequest&) -> thoon::HttpResponse {
      return {302, {{"Location", "file:///etc/passwd"}}, ""};
    });
    REQUIRE_THROWS(cfile.check_update());
  }

  // select_asset alias normalization
  {
    std::vector<thoon::Asset> assets = {
        {"1", "darwin", "aarch64", "full", "default", "main", "mac.zip", std::nullopt, "abc", "https://cdn.example.com/mac.zip"},
        {"2", "windows", "x86_64", "full", "default", "main", "win.zip", std::nullopt, "def", "https://cdn.example.com/win.zip"},
    };
    auto m = thoon::select_asset(assets, "macos", "arm64");
    REQUIRE(m && m->file_name == "mac.zip");
    auto w = thoon::select_asset(assets, "win32", "x64");
    REQUIRE(w && w->file_name == "win.zip");
  }

  // WinSparkle bridge checks (encoding + no double-init on report_start failure)
  REQUIRE(thoon::winsparkle::appcast_url("acme corp", "my/app", "beta builds") ==
          "https://api.thoon.dev/u/acme%20corp/my%2Fapp/ch/beta%20builds/appcast-windows.xml");
  REQUIRE(thoon::winsparkle::appcast_url("acme", "studio", "beta", "https://api.thoon.dev/",
                                         "https://cdn.example.com/") ==
          "https://cdn.example.com/ch/beta/appcast-windows.xml");

  {
    int init_count = 0;
    std::string configured_url;
    bool first = true;
    thoon::Client flaky(opts, [&](const thoon::HttpRequest&) -> thoon::HttpResponse {
      if (first) {
        first = false;
        return {500, {}, "oops"};
      }
      return {202, {}, R"({"accepted":true})"};
    });
    thoon::winsparkle::DriverCallbacks driver;
    driver.set_appcast_url = [&](const char* url) { configured_url = url; };
    driver.init = [&]() { ++init_count; };
    thoon::winsparkle::Bridge bridge(flaky);
    REQUIRE_THROWS(bridge.on_startup(driver, "beta"));
    bridge.on_startup(driver, "beta");  // must not double-init
    REQUIRE(init_count == 1);
    REQUIRE(configured_url == "https://api.thoon.dev/u/acme/studio/ch/beta/appcast-windows.xml");
    bridge.on_shutdown(driver);
    REQUIRE(bridge.started() && bridge.stopped());
  }

  std::cout << "thoon_cpp_test: ok\n";
  return 0;
}
