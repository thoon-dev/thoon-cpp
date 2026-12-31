#pragma once

// WinSparkle companion bridge for Thoon (appcast-windows.xml URL + Crash Guard lifecycle).
// Zero external dependencies; always compilable without WinSparkle headers.

#include "thoon/thoon.hpp"

#include <string>
#include <string_view>

namespace thoon::winsparkle {

/// Builds the Thoon WinSparkle `appcast-windows.xml` feed URL for a project and channel.
inline std::string appcast_url(std::string_view org,
                               std::string_view project,
                               std::string_view channel = "stable",
                               std::string_view base_url = kDefaultBaseUrl,
                               std::string_view feed_base_url = "") {
  if (!feed_base_url.empty()) {
    return detail::strip_trailing_slash(std::string(feed_base_url)) + "/ch/" +
           std::string(channel) + "/appcast-windows.xml";
  }
  return detail::strip_trailing_slash(std::string(base_url)) + "/u/" + std::string(org) + "/" +
         std::string(project) + "/ch/" + std::string(channel) + "/appcast-windows.xml";
}

/// Optional callback hooks matching WinSparkle's C lifecycle (`win_sparkle_init`,
/// `win_sparkle_set_appcast_url`, `win_sparkle_check_update_without_ui`, `win_sparkle_cleanup`).
struct DriverCallbacks {
  std::function<void(const char* url)> set_appcast_url;
  std::function<void()> init;
  std::function<void()> check_update_without_ui;
  std::function<void()> cleanup;
};

/// Coordinates WinSparkle feed configuration and Thoon Crash Guard lifecycle reporting.
class Bridge {
 public:
  Bridge(const Client& client, ClientOptions options)
      : client_(client), opts_(std::move(options)) {}

  std::string appcast_url(std::string_view channel = "") const {
    const std::string_view ch = channel.empty() ? std::string_view(opts_.channel) : channel;
    return thoon::winsparkle::appcast_url(
        opts_.org, opts_.project, ch, opts_.base_url, opts_.feed_base_url);
  }

  /// Configures the WinSparkle feed URL, initializes WinSparkle if provided, and sends `boot-ok`.
  void on_startup(const DriverCallbacks& driver = {}, std::string_view channel = "") {
    if (started_) return;
    const std::string feed = appcast_url(channel);
    if (driver.set_appcast_url) driver.set_appcast_url(feed.c_str());
    if (driver.init) driver.init();
    client_.report_start();
    started_ = true;
  }

  /// Triggers a background update check via WinSparkle callback if registered.
  void check_for_updates(const DriverCallbacks& driver) const {
    if (driver.check_update_without_ui) driver.check_update_without_ui();
  }

  /// Cleans up WinSparkle and marks the bridge as stopped.
  void on_shutdown(const DriverCallbacks& driver = {}) {
    if (driver.cleanup) driver.cleanup();
    stopped_ = true;
  }

  /// Forwards a WinSparkle / Windows desktop crash to Crash Guard.
  void report_error(std::string_view error_type,
                    std::string_view message,
                    std::string_view location = "winsparkle") const {
    client_.report_crash(CrashReport{
        std::string(error_type),
        std::string(message),
        "winsparkle:" + std::string(location),
    });
  }

  bool started() const { return started_; }
  bool stopped() const { return stopped_; }

 private:
  const Client& client_;
  ClientOptions opts_;
  bool started_ = false;
  bool stopped_ = false;
};

}  // namespace thoon::winsparkle
