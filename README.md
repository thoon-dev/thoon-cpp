# Thoon SDK for C++

Update checks, verified downloads, changelogs, and Crash Guard reports for C++17 desktop apps, CLIs, and embedded systems published with [Thoon](https://thoon.dev). Header-only with zero external runtime dependencies in the core header.

> [!WARNING]
> Experimental, before v1. The API can still change. There is no tagged version yet.

| Header | For | Turn on with |
| --- | --- | --- |
| [`thoon/thoon.hpp`](include/thoon/thoon.hpp) | Client, recursive-descent JSON parser, streaming SHA-256, safe redirect loop, changelog, Crash Guard | |
| [`thoon/curl.hpp`](include/thoon/curl.hpp) | HTTP through libcurl (RAII handles, exception-safe callbacks, `CURLOPT_NOSIGNAL`, manual 5-hop safe redirect loop, connect/transfer timeouts) | `THOON_WITH_CURL` |
| [`thoon/qt.hpp`](include/thoon/qt.hpp) | HTTP through Qt Network (RAII `QNetworkReply`, transfer timeout, `qsizetype`) | `THOON_WITH_QT` or `QT_NETWORK_LIB` |
| [`thoon/winsparkle.hpp`](include/thoon/winsparkle.hpp) | WinSparkle percent-encoded appcast URL and Crash Guard bridge | |

```cmake
include(FetchContent)
FetchContent_Declare(thoon GIT_REPOSITORY https://github.com/thoon-dev/thoon-cpp GIT_TAG main)
FetchContent_MakeAvailable(thoon)

find_package(CURL REQUIRED)
target_compile_definitions(my_app PRIVATE THOON_WITH_CURL)
target_link_libraries(my_app PRIVATE Thoon::thoon CURL::libcurl)
```

Or after `cmake --install`:

```cmake
find_package(Thoon REQUIRED)
target_link_libraries(my_app PRIVATE Thoon::thoon)
```

```cpp
#include <filesystem>
#include <iostream>
#include <thoon/curl.hpp>

int main() {
  thoon::ClientOptions options;
  options.org = "acme";
  options.project = "desktop";
  options.current_version = "1.2.0";
  thoon::Client client(options, thoon::curl::make_transport());

  const auto update = client.check_update();
  if (update.status == thoon::UpdateStatus::Available && update.asset) {
    const std::filesystem::path target =
        std::filesystem::path("./updates") / update.asset->file_name;
    client.download_verified_to_file(*update.asset, target);
    std::cout << "downloaded " << update.release->version << "\n";
  }
  client.report_start();
}
```

## Features

- Zero external dependencies: built-in RFC 8259 recursive-descent JSON parser (nesting depth cap 64, locale-independent overflow-safe number parsing) and streaming FIPS 180-4 SHA-256.
- Safe manual 5-hop redirect loop (enforces trusted URLs and blocks `userinfo@`, non-HTTP(S) schemes, and HTTPS-to-HTTP downgrades; strips `Authorization`, `X-License-Key`, `X-Device-Id`, and `Cookie` on origin change; preserves query-only relative redirects).
- Bounded 64-entry per-URL `ETag` / `If-None-Match` / `304 Not Modified` cache, RFC 9110 comma-folded skew headers (`X-Thoon-Offered`), structured `426` (`ManualUpdateDetails`), and `429 Retry-After` (delta-seconds and HTTP-date) on `thoon::Error`.
- Pre-flight `sha256` validation (strips `sha256:` prefix, requires 64 hex chars), trusted URL validation, unbounded download timeouts (`timeout_seconds = 0`), `download_verified` (`std::vector<uint8_t>`), and atomic `download_verified_to_file` using exclusive randomized non-symlink temp files.
- `changelog(ChangelogOptions{since, limit, cursor, if_none_match})`.
- `report_start(ReportStartOptions{campaign, rollback_from_version, reboot_reason})`, `report_crash` with PII scrubbing and size caps (`message` <= 2048, `stack` <= 16384), and symmetric `204` / `202 zero_telemetry` auto-disable.
- CMake `Thoon::thoon` target with `install()` and `ThoonConfig.cmake` package export.

## Test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

## Other languages

[TypeScript](https://github.com/thoon-dev/thoon-ts) · [Go](https://github.com/thoon-dev/thoon-go) · [Rust](https://github.com/thoon-dev/thoon-rs) · [Swift](https://github.com/thoon-dev/thoon-swift) · [Python](https://github.com/thoon-dev/thoon-python) · [.NET](https://github.com/thoon-dev/thoon-dotnet) · [Dart and Flutter](https://github.com/thoon-dev/thoon-dart) · [Java and Kotlin](https://github.com/thoon-dev/thoon-java)

[Thoon](https://thoon.dev) · [Docs](https://docs.thoon.dev) · [CLI and GitHub Actions](https://github.com/thoon-dev/thoon) · [Examples](https://github.com/thoon-dev/examples)

## License

[MIT](LICENSE)
