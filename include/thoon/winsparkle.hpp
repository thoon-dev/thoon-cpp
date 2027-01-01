#pragma once

// WinSparkle companion bridge for Thoon (appcast-windows.xml URL + Crash Guard lifecycle).
// Zero external dependencies; always compilable without WinSparkle headers.

#include "thoon/thoon.hpp"

#include <memory>
#include <string>
#include <string_view>

namespace thoon::winsparkle {

/// Builds the percent-encoded Thoon WinSparkle `appcast-windows.xml` feed URL.
inline std::string appcast_url(std::string_view org,
                               std::string_view project,
                               std::string_view channel = "stable",
                               std::string_view base_url = kDefaultBaseUrl,
                               std::string_view feed_base_url = "") {
  const std::string ch_trimmed = detail::trim(channel);
  const std::string_view ch = ch_trimmed.empty() ? std::string_view("stable") : ch_trimmed;
  const std::string feed = detail::strip_trailing_slash(detail::trim(feed_base_url));
  if (!feed.empty()) {
    return feed + "/ch/" + detail::url_encode(ch) + "/appcast-windows.xml";
  }
  const std::string base = detail::strip_trailing_slash(detail::trim(base_url));
  const std::string resolved_base = base.empty() ? std::string(kDefaultBaseUrl) : base;
  return resolved_base + "/u/" + detail::url_encode(detail::trim(org)) + "/" +
         detail::url_encode(detail::trim(project)) + "/ch/" + detail::url_encode(ch) +
         "/appcast-windows.xml";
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
/// Stores Client by value or shared_ptr so it never holds a dangling reference.
class Bridge {
 public:
  explicit Bridge(std::shared_ptr<Client> client) : client_(std::move(client)) {
    if (!client_) {
      throw std::invalid_argument("thoon/winsparkle: client is required");
    }
  }

  explicit Bridge(Client client) : client_(std::make_shared<Client>(std::move(client))) {}

  std::string appcast_url(std::string_view channel = "") const {
    return client_->urls(channel).appcast_windows;
  }

  /// Configures the WinSparkle feed URL, initializes WinSparkle if provided, and sends `boot-ok`.
  /// Marks `started_` before calling `report_start()` so a transient telemetry failure never
  /// double-initializes WinSparkle on retry.
  void on_startup(const DriverCallbacks& driver = {}, std::string_view channel = "") {
    if (started_) return;
    started_ = true;
    const std::string feed = appcast_url(channel);
    if (driver.set_appcast_url) driver.set_appcast_url(feed.c_str());
    if (driver.init) driver.init();
    client_->report_start();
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
    CrashReport report;
    report.error_type = std::string(error_type);
    report.message = std::string(message);
    report.signature = "winsparkle:" + std::string(location);
    client_->report_crash(report);
  }

  bool started() const { return started_; }
  bool stopped() const { return stopped_; }

 private:
  std::shared_ptr<Client> client_;
  bool started_ = false;
  bool stopped_ = false;
};

}  // namespace thoon::winsparkle
