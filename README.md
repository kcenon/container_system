[![CI](https://github.com/kcenon/container_system/actions/workflows/ci.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/ci.yml)
[![Code Coverage](https://github.com/kcenon/container_system/actions/workflows/coverage.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/coverage.yml)
[![Static Analysis](https://github.com/kcenon/container_system/actions/workflows/static-analysis.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/static-analysis.yml)
[![Security Scan](https://github.com/kcenon/container_system/actions/workflows/osv-scanner.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/osv-scanner.yml)
[![Documentation](https://github.com/kcenon/container_system/actions/workflows/build-Doxygen.yaml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/build-Doxygen.yaml)

# Container System

**Status: active** | **Latest published release:** [v1.0.0](https://github.com/kcenon/container_system/releases/tag/v1.0.0)

> **Language:** **English** | [한국어](README.kr.md)

## Overview

`container_system` is a C++20 type-safe, serializable data container library in the
[kcenon](https://github.com/kcenon) ecosystem. It provides strongly typed key-value
storage across 16 value types, pluggable serialization codecs (Binary, JSON, XML,
MessagePack) with format auto-detection, architecture-detected SIMD batch operations
(ARM NEON / x86 AVX2), RCU-backed concurrent reads, and C++20 coroutine support.

See the [documentation registry](docs/README.md) for all guides and [Doxygen API docs](https://kcenon.github.io/container_system/).

## Architecture

`value_container` (aliased as `message_buffer`) stores typed `optimized_value` entries
backed by `std::variant` across 16 `value_types` and routes serialization through
`serializer_factory` strategies (`binary_serializer`, `json_serializer`,
`xml_serializer`, `msgpack_serializer`). Error propagation maps into
`kcenon::common::Result<T>` using the reserved `[-499, -400]` band in
`<kcenon/container/error_codes.h>`.

See [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) for layer diagrams, wire format
specification, and RCU/EBR concurrency design.

## Getting Started

### Requirements

| Dependency | Version | Required | Notes |
|------------|---------|----------|-------|
| C++20 Compiler | GCC 11+ / Clang 14+ / Apple Clang 14+ / MSVC 2022+ | Yes | C++20 Concepts required |
| CMake | 3.20+ | Yes | 3.28+ for C++20 modules |
| [common_system](https://github.com/kcenon/common_system) | latest | Yes | Only required ecosystem dependency |

### Installation via vcpkg & CMake

Configure the [kcenon vcpkg registry](https://github.com/kcenon/vcpkg-registry) in
`vcpkg-configuration.json` and install `kcenon-container-system`:

```bash
vcpkg install kcenon-container-system
```

In your `CMakeLists.txt`:

```cmake
find_package(container_system CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE container_system::container_system)
```

Installed `find_package(container_system)` exports `container_system::container_system`
along with compatibility targets `container_system::container` and
`ContainerSystem::container`. (`MessagingSystem::container` is a build-tree-only
alias for in-repo submodule consumers and is not exported by `find_package`.)

### Building from Source

```bash
git clone https://github.com/kcenon/container_system.git
cd container_system
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### Basic Usage Example

```cpp
#include <kcenon/container/container.h>
#include <kcenon/container/integration/messaging_integration.h>

#include <cstdint>
#include <memory>
#include <string>

using namespace kcenon::container;

int main() {
    auto container = messaging_container_builder()
        .source("trading_engine", "session_001")
        .target("risk_monitor", "main")
        .message_type("market_data")
        .set("symbol", std::string("AAPL"))
        .set("price", 175.50)
        .set("volume", int64_t{1000000})
        .optimize_for_speed()
        .build();

    auto binary = container->serialize(value_container::serialization_format::binary);
    auto json = container->serialize_string(value_container::serialization_format::json);

    if (binary.is_ok()) {
        auto restored = std::make_shared<value_container>();
        if (restored->deserialize(binary.value()).is_ok()) {
            auto price = restored->get<double>("price");
            (void)price;
        }
    }
    (void)json;
    return 0;
}
```

See [docs/GETTING_STARTED.md](docs/GETTING_STARTED.md) and [docs/guides/QUICK_START.md](docs/guides/QUICK_START.md) for FetchContent, presets, and direct `value_container` recipes.

## API Reference

Canonical headers live under `<kcenon/container/...>` (legacy `<container/...>` forwarding headers are deprecated):

- `<kcenon/container/container.h>` — Primary `value_container` / `message_buffer` API
- `<kcenon/container/value_types.h>` — 16 `value_types` enum and compile-time type map
- `<kcenon/container/value_store.h>` — Domain-agnostic key-value store
- `<kcenon/container/schema.h>` — Schema validation and `validation_codes` (`-450..-459`)
- `<kcenon/container/error_codes.h>` — Standardized `error_codes` (`[-499, -400]`)
- `<kcenon/container/policy_container.h>` — Policy-based container variants (`recommended_container`)
- `<kcenon/container/simd_batch.h>` — SIMD batch operations
- `<kcenon/container/integration/messaging_integration.h>` — `messaging_container_builder`

See [docs/API_REFERENCE.md](docs/API_REFERENCE.md) and [docs/API_QUICK_REFERENCE.md](docs/API_QUICK_REFERENCE.md) for full details.

## Features

- **16 Value Types**: `null_value`, `bool_value`, `short_value`, `ushort_value`, `int_value`, `uint_value`, `long_value`, `ulong_value`, `llong_value`, `ullong_value`, `float_value`, `double_value`, `string_value`, `bytes_value`, `container_value`, `array_value`.
- **Multiple Serialization Codecs**: Binary, JSON, XML, and MessagePack via `serialize()`, `serialize_string()`, `deserialize()`, and `detect_format()`, with bounded deserialization depth (`#574`).
- **Unified `Result<T>` Error Handling**: Integrates with `kcenon::common::Result<T>` and `VoidResult`.
- **Concurrency & Memory Optimization**: `thread_safe_container`, RCU-based lock-free reads (`rcu_value`, `epoch_manager`), sharded `pool_allocator`, and non-owning span views (`get(key, as_view)`).
- **C++20 Modules (Experimental)**: Optional `kcenon::container_modules` target (`CONTAINER_BUILD_MODULES=ON`, CMake 3.28+).
- **Isolated gRPC Subproject**: Optional standalone `grpc/` subproject (not built by root `CMakeLists.txt`) using gRPC 1.60.0 and protobuf 4.25.1.

See [docs/FEATURES.md](docs/FEATURES.md) and [docs/ASYNC_GUIDE.md](docs/ASYNC_GUIDE.md).

## Configuration

| Option | Default | Description |
|--------|---------|-------------|
| `KCENON_WITH_COMMON_SYSTEM` | `ON` | Mandatory `common_system` integration (`OFF` fails configure) |
| `BUILD_TESTS` | `ON` | Build Google Test unit tests |
| `BUILD_SHARED_LIBS` | `OFF` | Declared option (`container_system` target in `cmake/targets.cmake` is defined as `STATIC`) |
| `USE_THREAD_SAFE_OPERATIONS` | `ON` | Enable thread-safe container operations |
| `USE_LOCKFREE_BY_DEFAULT` | `OFF` | Use lock-free implementations by default |
| `CONTAINER_USE_MEMORY_POOL` | `ON` | Enable custom memory pool for small allocations |
| `CONTAINER_ENABLE_COROUTINES` | `ON` | Enable C++20 coroutine async API |
| `ENABLE_MESSAGING_FEATURES` | `ON` | Enable messaging container builder and hooks |
| `ENABLE_PERFORMANCE_METRICS` | `ON` | Enable performance metrics collection |
| `CONTAINER_BUILD_MODULES` | `OFF` | Build experimental C++20 module target (`kcenon::container_modules`) |
| `CONTAINER_BUILD_BENCHMARKS` | `OFF` | Build Google Benchmark targets |
| `BUILD_DOCUMENTATION` | `ON` | Enable Doxygen `container_system_docs` / `docs` targets |
| `BUILD_FUZZING` | `OFF` | Build libFuzzer targets (MessagePack, JSON, XML) |

SIMD acceleration (ARM NEON / x86 AVX2) is auto-detected from compiler flags rather than a separate CMake option.

## Integration

`container_system` sits at **Tier 1** of the 14-repository kcenon C++20 ecosystem, depending only on `common_system` (Tier 0).

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/diagrams/ecosystem-self-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/diagrams/ecosystem-self.svg">
  <img src="docs/assets/diagrams/ecosystem-self.svg" alt="kcenon 14-repository ecosystem topology highlighting container_system">
</picture>

See [docs/ECOSYSTEM.md](docs/ECOSYSTEM.md) and [docs/integration/README.md](docs/integration/README.md).

## Performance

Benchmarks, methodology, and recorded CI baselines are maintained in [docs/BENCHMARKS.md](docs/BENCHMARKS.md) and [docs/performance/BASELINE.md](docs/performance/BASELINE.md).

## Testing

Unit, integration, sanitizer (ASan/TSan/UBSan), fuzzing, and static analysis suites run via CTest and GitHub Actions. See [docs/contributing/TESTING.md](docs/contributing/TESTING.md) and [docs/performance/SANITIZER_TEST_RESULTS.md](docs/performance/SANITIZER_TEST_RESULTS.md).

## Troubleshooting

See [docs/guides/TROUBLESHOOTING.md](docs/guides/TROUBLESHOOTING.md), [docs/guides/FAQ.md](docs/guides/FAQ.md), or open a ticket on [GitHub Issues](https://github.com/kcenon/container_system/issues).

## Contributing

Contributions are welcome via Pull Request; see [docs/contributing/CONTRIBUTING.md](docs/contributing/CONTRIBUTING.md) and [docs/contributing/README_POLICY.md](docs/contributing/README_POLICY.md).

## Changelog

See [CHANGELOG.md](CHANGELOG.md) for release history and breaking-change notices, and [docs/SOUP.md](docs/SOUP.md) for third-party provenance.

## License

Licensed under the Apache-2.0 WITH LLVM-exception license — see [LICENSE](LICENSE) for details.
