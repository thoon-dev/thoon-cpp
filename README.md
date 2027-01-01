# Thoon SDK for C++

Update checks, verified downloads, changelogs, and Crash Guard reports for C++17 apps published with [Thoon](https://docs.thoon.dev). Headers only. The core header has zero external dependencies.

> [!WARNING]
> Experimental, before v1. The API can still change. There is no tagged version yet.

| Header | For | Turn on with |
| --- | --- | --- |
| [`thoon/thoon.hpp`](include/thoon/thoon.hpp) | Client, recursive-descent JSON parser, streaming SHA-256, safe redirect loop, changelog, Crash Guard | |
| [`thoon/curl.hpp`](include/thoon/curl.hpp) | HTTP through libcurl (RAII handles, manual 5-hop safe redirect loop, connect/transfer timeouts) | `THOON_WITH_CURL` |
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

```cpp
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
    client.download_verified_to_file(*update.asset, "/tmp/desktop-update.bin");
    std::cout << "downloaded " << update.release->version << "\n";
  }
  client.report_start();
}
```

## Features

- Zero external dependencies: built-in RFC 8259 recursive-descent JSON parser and streaming FIPS 180-4 SHA-256.
- Safe manual 5-hop redirect loop (blocks non-HTTP(S) schemes and HTTPS-to-HTTP downgrades, strips `Authorization`, `X-License-Key`, `X-Device-Id`, and `Cookie` on origin change).
- `ETag` / `If-None-Match` / `304 Not Modified`, `X-Thoon-Offered`, and structured `426` (`ManualUpdateDetails`).
- Pre-flight `sha256` validation (strips `sha256:` prefix, requires 64 hex chars), trusted URL validation, `download_verified` (`std::vector<uint8_t>`), and atomic `download_verified_to_file`.
- `changelog(ChangelogOptions{since, limit, cursor, if_none_match})`.
- `report_start(ReportStartOptions{campaign, rollback_from_version, reboot_reason})` and `zero_telemetry` auto-disable.
- CMake `Thoon::thoon` alias target with `BUILD_INTERFACE`/`INSTALL_INTERFACE` generator expressions and top-level test guard.

## Test

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

## Other languages

[TypeScript](https://github.com/thoon-dev/thoon-ts) · [Go](https://github.com/thoon-dev/thoon-go) · [Swift](https://github.com/thoon-dev/thoon-swift) · [Python](https://github.com/thoon-dev/thoon-python) · [.NET](https://github.com/thoon-dev/thoon-dotnet) · [Dart and Flutter](https://github.com/thoon-dev/thoon-dart) · [Java and Kotlin](https://github.com/thoon-dev/thoon-java)

[Docs](https://docs.thoon.dev) · [CLI and GitHub Actions](https://github.com/thoon-dev/thoon) · [Examples](https://github.com/thoon-dev/examples)

## License

[MIT](LICENSE)
