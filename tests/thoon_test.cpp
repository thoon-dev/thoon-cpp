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
  {
    thoon::ReportStartOptions start_opts;
    start_opts.campaign = "launch";
    start_opts.rollback_from_version = "1.4.0";
    start_opts.reboot_reason = "ota_rollback";
    client.report_start(start_opts);
  }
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

  // Timeout semantics: default -1 on HttpRequest, 0 for downloads, positive for metadata
  {
    thoon::HttpRequest def_req;
    REQUIRE(def_req.timeout_seconds == -1);
    int check_timeout = -1;
    int dl_timeout = -1;
    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "1.0.0";
    thoon::Client c(o, [&](const thoon::HttpRequest& req) -> thoon::HttpResponse {
      if (req.url.find("/generic.json") != std::string::npos) {
        check_timeout = req.timeout_seconds;
        return {204, {}, ""};
      }
      dl_timeout = req.timeout_seconds;
      return {200, {}, payload};
    });
    (void)c.check_update();
    REQUIRE(check_timeout == thoon::kDefaultMetadataTimeoutSec);
    thoon::Asset a;
    a.sha256 = digest;
    a.url = "https://cdn.example.com/app.bin";
    (void)c.download_verified(a);
    REQUIRE(dl_timeout == 0);
  }

  // Redirect hop limit: 5 hops succeed, 6 hops throw
  {
    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "1.0.0";

    size_t hops5 = 0;
    thoon::Client c5(o, [&](const thoon::HttpRequest&) -> thoon::HttpResponse {
      if (hops5 < 5) {
        ++hops5;
        return {302, {{"Location", "https://api.thoon.dev/hop/" + std::to_string(hops5)}}, ""};
      }
      return {204, {}, ""};
    });
    REQUIRE(c5.check_update().status == thoon::UpdateStatus::UpToDate);
    REQUIRE(hops5 == 5);

    size_t hops6 = 0;
    thoon::Client c6(o, [&](const thoon::HttpRequest&) -> thoon::HttpResponse {
      ++hops6;
      return {302, {{"Location", "https://api.thoon.dev/hop/" + std::to_string(hops6)}}, ""};
    });
    REQUIRE_THROWS(c6.check_update());
  }

  // Relative redirect resolution: ?q=1, /a, a, //h
  {
    REQUIRE(thoon::detail::resolve_redirect_url("https://api.thoon.dev/u/acme/app/generic.json?old=1",
                                                "?q=1") ==
            "https://api.thoon.dev/u/acme/app/generic.json?q=1");
    REQUIRE(thoon::detail::resolve_redirect_url("https://api.thoon.dev/u/acme/app/generic.json?old=1",
                                                "/a") == "https://api.thoon.dev/a");
    REQUIRE(thoon::detail::resolve_redirect_url("https://api.thoon.dev/u/acme/app/generic.json?old=1",
                                                "a") == "https://api.thoon.dev/u/acme/app/a");
    REQUIRE(thoon::detail::resolve_redirect_url("https://api.thoon.dev/u/acme/app/generic.json",
                                                "//cdn.example.com/feed.json") ==
            "https://cdn.example.com/feed.json");
  }

  // Untrusted redirect targets: http://evil (even from http://localhost) and user:pass@
  {
    REQUIRE(!thoon::detail::parse_origin("https://user:pass@api.thoon.dev/x").has_value());

    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "1.0.0";
    o.base_url = "http://localhost:8787";

    thoon::Client cevil(o, [](const thoon::HttpRequest&) -> thoon::HttpResponse {
      return {302, {{"Location", "http://evil.example.com/feed.json"}}, ""};
    });
    REQUIRE_THROWS(cevil.check_update());

    thoon::Client cuserinfo(o, [](const thoon::HttpRequest&) -> thoon::HttpResponse {
      return {302, {{"Location", "https://user:pass@api.thoon.dev/feed.json"}}, ""};
    });
    REQUIRE_THROWS(cuserinfo.check_update());
  }

  // 301/302/303 vs 307/308 POST redirect method & body handling
  {
    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "1.0.0";

    for (int code : {301, 302, 303}) {
      std::vector<thoon::HttpRequest> reqs;
      thoon::Client c(o, [&](const thoon::HttpRequest& req) -> thoon::HttpResponse {
        reqs.push_back(req);
        if (reqs.size() == 1) {
          return {code, {{"Location", "https://api.thoon.dev/redirected"}}, ""};
        }
        return {202, {}, R"({"accepted":true})"};
      });
      c.report_start();
      REQUIRE(reqs.size() == 2);
      REQUIRE(reqs[0].method == "POST");
      REQUIRE(reqs[1].method == "GET");
      REQUIRE(reqs[1].body.empty());
      for (const auto& [k, v] : reqs[1].headers) {
        (void)v;
        REQUIRE(!thoon::detail::eq_ci(k, "Content-Type"));
        REQUIRE(!thoon::detail::eq_ci(k, "Content-Length"));
      }
    }

    for (int code : {307, 308}) {
      std::vector<thoon::HttpRequest> reqs;
      thoon::Client c(o, [&](const thoon::HttpRequest& req) -> thoon::HttpResponse {
        reqs.push_back(req);
        if (reqs.size() == 1) {
          return {code, {{"Location", "https://api.thoon.dev/redirected"}}, ""};
        }
        return {202, {}, R"({"accepted":true})"};
      });
      c.report_start();
      REQUIRE(reqs.size() == 2);
      REQUIRE(reqs[0].method == "POST");
      REQUIRE(reqs[1].method == "POST");
      REQUIRE(reqs[1].body == reqs[0].body);
    }
  }

  // Symmetric zero-telemetry auto-disable on 202 and 204 for both report_start and report_crash
  {
    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "1.0.0";

    // 202 zero_telemetry on report_start disables subsequent report_start & report_crash
    {
      int calls = 0;
      thoon::Client c(o, [&](const thoon::HttpRequest&) -> thoon::HttpResponse {
        ++calls;
        return {202, {}, R"({"accepted":false,"reason":"zero_telemetry"})"};
      });
      c.report_start();
      c.report_start();
      c.report_crash({"err", "msg", "", "", ""});
      REQUIRE(calls == 1);
    }
    // 204 on report_start disables subsequent calls
    {
      int calls = 0;
      thoon::Client c(o, [&](const thoon::HttpRequest&) -> thoon::HttpResponse {
        ++calls;
        return {204, {}, ""};
      });
      c.report_start();
      c.report_crash({"err", "msg", "", "", ""});
      REQUIRE(calls == 1);
    }
    // 202 zero_telemetry on report_crash disables subsequent calls
    {
      int calls = 0;
      thoon::Client c(o, [&](const thoon::HttpRequest&) -> thoon::HttpResponse {
        ++calls;
        return {202, {}, R"({"accepted":false,"reason":"zero_telemetry"})"};
      });
      c.report_crash({"err", "msg", "", "", ""});
      c.report_start();
      REQUIRE(calls == 1);
    }
    // 204 on report_crash disables subsequent calls
    {
      int calls = 0;
      thoon::Client c(o, [&](const thoon::HttpRequest&) -> thoon::HttpResponse {
        ++calls;
        return {204, {}, ""};
      });
      c.report_crash({"err", "msg", "", "", ""});
      c.report_start();
      REQUIRE(calls == 1);
    }
  }

  // Changelog 304 & multi-page ETag isolation
  {
    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "1.0.0";
    std::vector<thoon::HttpRequest> cl_reqs;
    thoon::Client c(o, [&](const thoon::HttpRequest& req) -> thoon::HttpResponse {
      cl_reqs.push_back(req);
      std::string inm;
      for (const auto& [k, v] : req.headers) {
        if (thoon::detail::eq_ci(k, "If-None-Match")) inm = v;
      }
      if (req.url.find("cursor=p2") != std::string::npos) {
        if (inm == "\"cl-p2\"") return {304, {{"ETag", " \"cl-p2\" "}}, ""};
        return {200,
                {{"ETag", " \"cl-p2\" "}},
                R"({"project":"app","channel":"stable","releases":[{"id":"r2","version":"1.1.0","channel":"stable"}]})"};
      }
      if (inm == "\"cl-p1\"") return {304, {}, ""};
      return {200,
              {{"ETag", " \"cl-p1\" "}},
              R"({"project":"app","channel":"stable","releases":[{"id":"r1","version":"1.2.0","channel":"stable"}],"nextCursor":"p2"})"};
    });

    auto p1 = c.changelog();
    REQUIRE(!p1.not_modified && p1.etag == "\"cl-p1\"" && p1.next_cursor == "p2");

    // Page 2 must NOT send page 1's ETag
    auto p2 = c.changelog({"", 0, "p2", ""});
    REQUIRE(!p2.not_modified && p2.etag == "\"cl-p2\"");
    for (const auto& [k, v] : cl_reqs.back().headers) {
      (void)v;
      REQUIRE(!thoon::detail::eq_ci(k, "If-None-Match"));
    }

    // Re-fetching page 1 and page 2 hits 304 with their respective ETags
    auto p1_304 = c.changelog();
    REQUIRE(p1_304.not_modified && p1_304.etag == "\"cl-p1\"");
    auto p2_304 = c.changelog({"", 0, "p2", ""});
    REQUIRE(p2_304.not_modified && p2_304.etag == "\"cl-p2\"");
  }

  // Checksum mismatch + temp-file cleanup + parent directory creation
  {
    const auto base_dir = std::filesystem::temp_directory_path() / "thoon_cpp_cleanup_test";
    std::error_code cleanup_ec;
    std::filesystem::remove_all(base_dir, cleanup_ec);

    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "1.0.0";

    // Mismatch leaves no temp files
    thoon::Client cbad(o, [](const thoon::HttpRequest&) -> thoon::HttpResponse {
      return {200, {}, "corrupted-bytes"};
    });
    thoon::Asset a;
    a.sha256 = digest;
    a.url = "https://cdn.example.com/app.bin";
    REQUIRE_THROWS(cbad.download_verified_to_file(a, base_dir / "nested" / "app.bin"));
    REQUIRE(!std::filesystem::exists(base_dir / "nested" / "app.bin"));

    // Valid download creates missing parent dirs and cleans up temp file
    thoon::Client cgood(o, [&](const thoon::HttpRequest&) -> thoon::HttpResponse {
      return {200, {}, payload};
    });
    const auto nested_dest = base_dir / "nested" / "dir" / "app.bin";
    cgood.download_verified_to_file(a, nested_dest);
    REQUIRE(std::filesystem::exists(nested_dest));
    for (const auto& entry : std::filesystem::directory_iterator(nested_dest.parent_path())) {
      REQUIRE(entry.path().filename().string().rfind(".thoon-tmp-", 0) != 0);
    }

    // Rename failure (target is a non-empty directory) cleans up temp file
    const auto non_empty_dir = base_dir / "non_empty_target";
    std::filesystem::create_directories(non_empty_dir);
    {
      std::ofstream f(non_empty_dir / "keep.txt");
      f << "x";
    }
    REQUIRE_THROWS(cgood.download_verified_to_file(a, non_empty_dir));
    for (const auto& entry : std::filesystem::directory_iterator(base_dir)) {
      REQUIRE(entry.path().filename().string().rfind(".thoon-tmp-", 0) != 0);
    }

    std::filesystem::remove_all(base_dir, cleanup_ec);
  }

  // >1 MiB JSON rejection
  {
    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "1.0.0";
    const std::string huge(thoon::kMaxJsonBytes + 1, ' ');
    thoon::Client chuge(o, [&](const thoon::HttpRequest&) -> thoon::HttpResponse {
      return {200, {}, huge};
    });
    REQUIRE_THROWS(chuge.check_update());
    REQUIRE_THROWS(chuge.changelog());
  }

  // 429 Retry-After (delta-seconds & HTTP-date)
  {
    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "1.0.0";

    // Delta-seconds
    thoon::Client c429_delta(o, [](const thoon::HttpRequest&) -> thoon::HttpResponse {
      return {429, {{"Retry-After", " 120 "}}, ""};
    });
    bool caught_delta = false;
    try {
      (void)c429_delta.check_update();
    } catch (const thoon::Error& e) {
      caught_delta = true;
      REQUIRE(e.status_code == 429);
      REQUIRE(e.retry_after_seconds.has_value() && *e.retry_after_seconds == 120);
    }
    REQUIRE(caught_delta);

    // RFC 9110 HTTP-date (deterministic unit check + live client check)
    const auto fixed_delta =
        thoon::detail::parse_retry_after("Sun, 06 Nov 1994 08:49:37 GMT", 784111700LL);
    REQUIRE(fixed_delta.has_value() && *fixed_delta == 77);
    const auto past_delta =
        thoon::detail::parse_retry_after("Sun, 06 Nov 1994 08:49:37 GMT", 784112000LL);
    REQUIRE(past_delta.has_value() && *past_delta == 0);

    thoon::Client c429_date(o, [](const thoon::HttpRequest&) -> thoon::HttpResponse {
      return {429, {{"Retry-After", "Wed, 21 Oct 2099 07:28:00 GMT"}}, ""};
    });
    bool caught_date = false;
    try {
      (void)c429_date.changelog();
    } catch (const thoon::Error& e) {
      caught_date = true;
      REQUIRE(e.status_code == 429);
      REQUIRE(e.retry_after_seconds.has_value() && *e.retry_after_seconds > 0);
    }
    REQUIRE(caught_date);
  }

  // Comma-folded skew headers (RFC 9110)
  {
    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "1.0.0";
    thoon::Client cskew(o, [](const thoon::HttpRequest&) -> thoon::HttpResponse {
      return {204,
              {{"X-Thoon-Min-Version", " 1.2.0 , 1.2.0 "},
               {"X-Thoon-Skew-Status", " behind , behind "},
               {"X-Thoon-Offered", " 1 , 0 "}},
              ""};
    });
    auto r = cskew.check_update();
    REQUIRE(r.skew.has_value());
    REQUIRE(r.skew->min_version == "1.2.0");
    REQUIRE(r.skew->status == "behind");
    REQUIRE(r.skew->offered == true);
  }

  // PII scrubbing & size caps in report_crash
  {
    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "1.0.0";
    std::string sent_body;
    thoon::Client ccrash(o, [&](const thoon::HttpRequest& req) -> thoon::HttpResponse {
      sent_body = req.body;
      return {202, {}, R"({"accepted":true})"};
    });

    thoon::CrashReport r;
    r.error_type = "RuntimeError";
    r.message = "Failed at /Users/alice/app.cpp and /home/bob/run.sh and C:\\Users\\carol\\app.exe "
                "auth Bearer eyJhbGciOiJIUzI1NiJ9.abc.def contact alice@example.com " +
                std::string(3000, 'm');
    r.stack = "at /Users/alice/main.cpp:10\n" + std::string(20000, 's');
    ccrash.report_crash(r);

    REQUIRE(sent_body.find("alice") == std::string::npos);
    REQUIRE(sent_body.find("bob") == std::string::npos);
    REQUIRE(sent_body.find("carol") == std::string::npos);
    REQUIRE(sent_body.find("eyJhbGci") == std::string::npos);
    REQUIRE(sent_body.find("example.com") == std::string::npos);
    REQUIRE(sent_body.find("/Users/<redacted>/app.cpp") != std::string::npos);
    REQUIRE(sent_body.find("/home/<redacted>/run.sh") != std::string::npos);
    REQUIRE(sent_body.find("Bearer <redacted>") != std::string::npos);
    REQUIRE(sent_body.find("<redacted-email>") != std::string::npos);

    const auto parsed = thoon::detail::json::parse(sent_body);
    const auto msg = parsed.get_string("message");
    const auto stack = parsed.get_string("stack");
    REQUIRE(msg.has_value() && msg->size() <= thoon::kMaxCrashMessageBytes);
    REQUIRE(stack.has_value() && stack->size() <= thoon::kMaxCrashStackBytes);
  }

  // JSON nesting depth > 64 & number overflow safety (no UB on uint64_t conversion)
  {
    const std::string ok_depth = std::string(64, '[') + std::string(64, ']');
    (void)thoon::detail::json::parse(ok_depth);
    const std::string too_deep = std::string(65, '[') + std::string(65, ']');
    REQUIRE_THROWS(thoon::detail::json::parse(too_deep));

    REQUIRE_THROWS(thoon::detail::json::parse(R"({"n":1e309})"));
    const auto nums = thoon::detail::json::parse(
        R"({"max":18446744073709551615,"over":18446744073709551616,"huge":1e30,"neg":-1,"frac":1.5})");
    REQUIRE(nums.get_u64("max") == std::numeric_limits<uint64_t>::max());
    REQUIRE(!nums.get_u64("over").has_value());
    REQUIRE(!nums.get_u64("huge").has_value());
    REQUIRE(!nums.get_u64("neg").has_value());
    REQUIRE(!nums.get_u64("frac").has_value());
  }

  // Wave 3C: distributions, rollback + X-Thoon-Rollback-To header, verify_license,
  // set_license_key (clears ETag cache), artifact_verifier, InstallSource + plan_update/plan_rollback,
  // env_option / is_update_check_disabled, enriched ReportStartOptions.
  {
    int step = 0;
    bool allow_artifact = false;
    std::string last_inm;
    std::string last_license;
    std::string last_start_body;
    thoon::ClientOptions o;
    o.org = "acme";
    o.project = "app";
    o.current_version = "2.0.0";
    o.license_key = "init-key";
    o.artifact_verifier = [&](const std::vector<uint8_t>&, const thoon::Asset&) {
      return allow_artifact;
    };

    thoon::Client c(o, [&](const thoon::HttpRequest& req) -> thoon::HttpResponse {
      last_inm.clear();
      last_license.clear();
      for (const auto& [k, v] : req.headers) {
        if (thoon::detail::eq_ci(k, "If-None-Match")) last_inm = v;
        if (thoon::detail::eq_ci(k, "X-License-Key")) last_license = v;
      }
      if (req.url.find("/generic.json") != std::string::npos) {
        ++step;
        if (step == 1) {
          return {200,
                  {{"ETag", "\"w3-1\""}},
                  R"({"version":"2.1.0","critical":false,"assets":[],"distributions":[{"ecosystem":"homebrew","packageId":"acme/app","version":"2.1.0","status":"synced","checkedAtMs":1700000000000}],"rollback":{"recommended":true,"fromVersion":"2.1.0","toVersion":"1.9.0","reason":"halted","critical":true}})"};
        }
        return {204, {{"X-Thoon-Rollback-To", "1.8.0"}}, ""};
      }
      if (req.url.find("/access/verify") != std::string::npos) {
        if (req.body.find("good-key") != std::string::npos) {
          return {200,
                  {},
                  R"({"valid":true,"accessMode":"licensed","maxPublishedAtMs":999,"subject":"alice"})"};
        }
        return {403,
                {},
                R"({"valid":false,"accessMode":"denied","error":{"code":"EXPIRED","message":"Expired"}})"};
      }
      if (req.url.find("/r/sig") != std::string::npos) {
        return {200, {}, payload};
      }
      if (req.url.find("/boot-ok") != std::string::npos) {
        last_start_body = req.body;
        return {202, {}, R"({"accepted":true})"};
      }
      return {204, {}, ""};
    });

    auto r1 = c.check_update();
    REQUIRE(r1.status == thoon::UpdateStatus::Available);
    REQUIRE(r1.distributions.size() == 1);
    REQUIRE(r1.distributions[0].ecosystem == "homebrew");
    REQUIRE(r1.distributions[0].status == "synced");
    REQUIRE(r1.rollback.has_value());
    REQUIRE(r1.rollback->recommended);
    REQUIRE(r1.rollback->to_version == "1.9.0");
    REQUIRE(r1.rollback->reason == "halted");
    REQUIRE(r1.rollback->critical);

    // set_license_key clears ETag cache
    c.set_license_key("good-key");
    auto r2 = c.check_update();
    REQUIRE(last_inm.empty());
    REQUIRE(last_license == "good-key");
    REQUIRE(r2.status == thoon::UpdateStatus::UpToDate);
    REQUIRE(r2.rollback.has_value());
    REQUIRE(r2.rollback->to_version == "1.8.0");
    REQUIRE(r2.rollback->from_version == "2.0.0");

    // verify_license
    auto v_ok = c.verify_license("good-key");
    REQUIRE(v_ok.valid);
    REQUIRE(v_ok.access_mode == "licensed");
    REQUIRE(v_ok.max_published_at_ms == 999);
    REQUIRE(v_ok.subject == "alice");

    auto v_bad = c.verify_license("bad-key");
    REQUIRE(!v_bad.valid);
    REQUIRE(v_bad.access_mode == "denied");
    REQUIRE(v_bad.error_code == "EXPIRED");

    // artifact_verifier rejects then accepts
    thoon::Asset sig_asset;
    sig_asset.id = "sig";
    sig_asset.sha256 = digest;
    sig_asset.url = "https://cdn.example.com/r/sig";
    REQUIRE_THROWS(c.download_verified(sig_asset));
    allow_artifact = true;
    const auto verified = c.download_verified(sig_asset);
    REQUIRE(std::string(verified.begin(), verified.end()) == payload);

    // InstallSource detection & planning guardrails
    REQUIRE(thoon::detect_install_source("/opt/homebrew/Cellar/app/1.0/bin/app") ==
            thoon::InstallSource::Homebrew);
    REQUIRE(thoon::detect_install_source("/opt/homebrew/Caskroom/app/1.0/App.app") ==
            thoon::InstallSource::HomebrewCask);
    REQUIRE(thoon::detect_install_source("/nix/store/abc-app/bin/app") == thoon::InstallSource::Nix);
    REQUIRE(thoon::detect_install_source("/app/bin/my-app") == thoon::InstallSource::Flatpak);
    REQUIRE(thoon::detect_install_source("/snap/my-app/1/bin/my-app") == thoon::InstallSource::Snap);
    REQUIRE(thoon::detect_install_source(
                "C:\\Users\\u\\AppData\\Local\\Microsoft\\WinGet\\Packages\\a\\a.exe") ==
            thoon::InstallSource::Winget);
    REQUIRE(thoon::detect_install_source("/opt/my-app/my-app") == thoon::InstallSource::Direct);

    REQUIRE(thoon::is_read_only_pm(thoon::InstallSource::Nix));
    REQUIRE(thoon::is_read_only_pm(thoon::InstallSource::Flatpak));
    REQUIRE(!thoon::is_read_only_pm(thoon::InstallSource::Homebrew));
    REQUIRE(thoon::pm_upgrade_command(thoon::InstallSource::Homebrew, "acme/tap/app") ==
            "brew upgrade acme/tap/app");

    thoon::UpdatePolicy policy;
    auto p_synced = thoon::plan_update(r1, thoon::InstallSource::Homebrew, "acme/app", policy);
    REQUIRE(p_synced.kind == thoon::UpdatePlanKind::PackageManager);
    REQUIRE(p_synced.available);

    thoon::UpdateCheck lagging_check = r1;
    lagging_check.release->distributions[0].status = "lagging";
    auto p_lagging =
        thoon::plan_update(lagging_check, thoon::InstallSource::Homebrew, "acme/app", policy);
    REQUIRE(p_lagging.kind == thoon::UpdatePlanKind::PackageManager);
    REQUIRE(!p_lagging.available);

    thoon::UpdateCheck critical_check = lagging_check;
    critical_check.release->critical = true;
    auto p_bypass =
        thoon::plan_update(critical_check, thoon::InstallSource::Homebrew, "acme/app", policy);
    REQUIRE(p_bypass.kind == thoon::UpdatePlanKind::SelfUpdate);
    REQUIRE(p_bypass.bypassed_pm);

    auto p_ro = thoon::plan_update(critical_check, thoon::InstallSource::Nix, "nixpkgs#app", policy);
    REQUIRE(p_ro.kind == thoon::UpdatePlanKind::PackageManager);

    auto rb_direct = thoon::plan_rollback(r1.rollback, thoon::InstallSource::Direct);
    REQUIRE(rb_direct.kind == thoon::UpdatePlanKind::Rollback);
    REQUIRE(rb_direct.to_version == "1.9.0");

    auto rb_ro = thoon::plan_rollback(r1.rollback, thoon::InstallSource::Flatpak, "dev.acme.App");
    REQUIRE(rb_ro.kind == thoon::UpdatePlanKind::Manual);

    // Enriched ReportStartOptions
    thoon::ReportStartOptions rs;
    rs.install_source = "homebrew";
    rs.packaging_format = "tar.gz";
    rs.bypassed_pm = true;
    rs.libc = "glibc";
    rs.emulated_arch = false;
    rs.update_duration_ms = 420;
    c.report_start(rs);
    REQUIRE(last_start_body.find("\"installSource\":\"homebrew\"") != std::string::npos);
    REQUIRE(last_start_body.find("\"packagingFormat\":\"tar.gz\"") != std::string::npos);
    REQUIRE(last_start_body.find("\"bypassedPm\":true") != std::string::npos);
    REQUIRE(last_start_body.find("\"libc\":\"glibc\"") != std::string::npos);
    REQUIRE(last_start_body.find("\"emulatedArch\":false") != std::string::npos);
    REQUIRE(last_start_body.find("\"updateDurationMs\":420") != std::string::npos);

    // Env helpers (smoke test without mutating global env)
    (void)thoon::env_option("THOON_BASE_URL");
    (void)thoon::is_update_check_disabled();
    (void)thoon::resolve_env_options();
  }

  std::cout << "thoon_cpp_test: ok\n";
  return 0;
}
