# Thoon SDK for C++

Update checks, verified downloads and Crash Guard reports for C++17 apps that are published with [Thoon](https://thoon-docs.thoon.workers.dev). Headers only. The core header has no dependencies.

> [!WARNING]
> Experimental, before v1. The API can still change. There is no tagged version yet.

| Header | For | Turn on with |
| --- | --- | --- |
| [`thoon/thoon.hpp`](include/thoon/thoon.hpp) | The client, SHA-256 checks and Crash Guard | |
| [`thoon/curl.hpp`](include/thoon/curl.hpp) | HTTP through libcurl | `THOON_WITH_CURL` |
| [`thoon/qt.hpp`](include/thoon/qt.hpp) | HTTP through Qt Network | `THOON_WITH_QT` or `QT_NETWORK_LIB` |
| [`thoon/winsparkle.hpp`](include/thoon/winsparkle.hpp) | WinSparkle appcast address and Crash Guard | |

```cmake
include(FetchContent)
FetchContent_Declare(thoon GIT_REPOSITORY https://github.com/thoon-dev/thoon-cpp GIT_TAG main)
FetchContent_MakeAvailable(thoon)

find_package(CURL REQUIRED)
target_compile_definitions(my_app PRIVATE THOON_WITH_CURL)
target_link_libraries(my_app PRIVATE thoon_sdk CURL::libcurl)
```

```cpp
#include <iostream>
#include <thoon/curl.hpp>

int main() {
  thoon::ClientOptions options;
  options.org = "acme";
  options.project = "desktop";
  options.current_version = "1.2.0";
  options.base_url = "https://thoon-api.thoon.workers.dev";
  thoon::Client client(options, thoon::curl::make_transport());

  const auto update = client.check_update();
  if (update.status == thoon::UpdateStatus::Available && update.asset) {
    // Throws if the SHA-256 differs
    const std::string file = client.download_verified(*update.asset);
    std::cout << update.release->version << ": " << file.size() << " bytes\n";
  }
  client.report_start();
}
```

`base_url` defaults to `https://api.thoon.dev`, which is not live yet. Until it is, set it to `https://thoon-api.thoon.workers.dev`.

## Test

```bash
cmake -S . -B build && cmake --build build
ctest --test-dir build --output-on-failure
```

## Other languages

[TypeScript](https://github.com/thoon-dev/thoon-ts) · [Go](https://github.com/thoon-dev/thoon-go) · [Rust](https://github.com/thoon-dev/thoon-rs) · [Swift](https://github.com/thoon-dev/thoon-swift) · [Python](https://github.com/thoon-dev/thoon-python) · [.NET](https://github.com/thoon-dev/thoon-dotnet) · [Dart and Flutter](https://github.com/thoon-dev/thoon-dart) · [Java and Kotlin](https://github.com/thoon-dev/thoon-java)

[Docs](https://thoon-docs.thoon.workers.dev) · [CLI and GitHub Actions](https://github.com/thoon-dev/thoon) · [Examples](https://github.com/thoon-dev/examples)

## License

[MIT](LICENSE)
