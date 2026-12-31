#include "thoon/curl.hpp"
#include "thoon/qt.hpp"
#include "thoon/thoon.hpp"
#include "thoon/winsparkle.hpp"

#include <cassert>
#include <iostream>
#include <vector>

int main() {
  assert(thoon::sha256_hex("") ==
         "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  assert(thoon::sha256_hex("abc") ==
         "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");

  const std::string payload = "cpp-binary";
  const std::string digest = thoon::sha256_hex(payload);
  std::vector<thoon::HttpRequest> seen;

  thoon::ClientOptions opts;
  opts.org = "acme";
  opts.project = "studio";
  opts.channel = "stable";
  opts.current_version = "1.3.0+7";
  opts.platform = "darwin";
  opts.arch = "aarch64";
  opts.device_id = "dev-1";

  thoon::Client client(opts, [&](const thoon::HttpRequest& req) -> thoon::HttpResponse {
    seen.push_back(req);
    if (req.url.find("/generic.json") != std::string::npos) {
      return {
          200,
          {{"X-Thoon-Min-Version", "1.2.0"}, {"X-Thoon-Skew-Status", "behind"}},
          R"({"version":"1.4.0","notes":"Faster","assets":[{"platform":"darwin","arch":"aarch64","kind":"full","component":"main","fileName":"app.zip","sha256":")" +
              digest + R"(","url":"https://api.thoon.dev/r/a1"}]})",
      };
    }
    if (req.url.find("/r/a1") != std::string::npos) {
      return {200, {}, payload};
    }
    return {202, {}, R"({"accepted":true})"};
  });

  auto check = client.check_update();
  assert(check.status == thoon::UpdateStatus::Available);
  assert(seen.back().url.find("currentVersion=1.3.0%2B7") != std::string::npos);
  assert(check.release && check.release->version == "1.4.0");
  assert(check.skew && check.skew->min_version == "1.2.0");
  assert(check.asset.has_value());
  assert(client.download_verified(*check.asset) == payload);
  assert(seen.back().headers.empty());  // The file can be on another server
  auto unhashed = *check.asset;
  unhashed.sha256.clear();
  bool refused = false;
  try {
    client.download_verified(unhashed);
  } catch (const std::runtime_error&) {
    refused = true;
  }
  assert(refused);
  client.report_start();
  client.report_crash({"segfault", "boom", "cpp:main:42"});

  // WinSparkle bridge checks
  assert(thoon::winsparkle::appcast_url("acme", "studio", "stable") ==
         "https://api.thoon.dev/u/acme/studio/ch/stable/appcast-windows.xml");
  assert(thoon::winsparkle::appcast_url("acme", "studio", "beta", "https://api.thoon.dev/",
                                        "https://cdn.example.com/") ==
         "https://cdn.example.com/ch/beta/appcast-windows.xml");

  std::string configured_url;
  bool initialized = false;
  bool checked = false;
  bool cleaned_up = false;

  thoon::winsparkle::DriverCallbacks driver;
  driver.set_appcast_url = [&](const char* url) { configured_url = url; };
  driver.init = [&]() { initialized = true; };
  driver.check_update_without_ui = [&]() { checked = true; };
  driver.cleanup = [&]() { cleaned_up = true; };

  thoon::winsparkle::Bridge bridge(client, opts);
  bridge.on_startup(driver, "beta");
  bridge.on_startup(driver, "beta");  // idempotent
  bridge.check_for_updates(driver);
  bridge.report_error("winsparkle_error", "signature failed", "updater");
  bridge.on_shutdown(driver);

  assert(configured_url == "https://api.thoon.dev/u/acme/studio/ch/beta/appcast-windows.xml");
  assert(initialized && checked && cleaned_up);
  assert(bridge.started() && bridge.stopped());

  assert(seen.size() == 6);
  assert(seen[2].url.find("/c/studio/boot-ok?org=acme") != std::string::npos);
  assert(seen[3].url.find("/c/studio?org=acme") != std::string::npos);
  assert(seen[4].url.find("/c/studio/boot-ok?org=acme") != std::string::npos);
  assert(seen[5].body.find("winsparkle:updater") != std::string::npos);
  std::cout << "thoon_cpp_test: ok\n";
  return 0;
}
