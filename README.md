[![CI](https://github.com/kcenon/container_system/actions/workflows/ci.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/ci.yml)
[![Code Coverage](https://github.com/kcenon/container_system/actions/workflows/coverage.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/coverage.yml)
[![codecov](https://codecov.io/gh/kcenon/container_system/branch/main/graph/badge.svg)](https://codecov.io/gh/kcenon/container_system)
[![Static Analysis](https://github.com/kcenon/container_system/actions/workflows/static-analysis.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/static-analysis.yml)
[![Security Scan](https://github.com/kcenon/container_system/actions/workflows/osv-scanner.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/osv-scanner.yml)
[![Documentation](https://github.com/kcenon/container_system/actions/workflows/build-Doxygen.yaml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/build-Doxygen.yaml)
[![License](https://img.shields.io/github/license/kcenon/container_system)](LICENSE)

# Container System

**Status: active** | **Latest published release:** [v1.0.0](https://github.com/kcenon/container_system/releases/tag/v1.0.0)

> **Language:** **English** | [한국어](README.kr.md)

## Overview

`container_system` is a C++20 type-safe, serializable data container library in the [kcenon](https://github.com/kcenon) ecosystem. It provides strongly typed key-value storage across 16 value types, pluggable serialization formats (Binary, JSON, XML, MessagePack) with format auto-detection, auto-detected SIMD batch processing (ARM NEON / x86 AVX2), RCU-backed concurrent reads, and C++20 coroutine support.

Benchmarks and measurement methodology are maintained separately in [docs/BENCHMARKS.md](docs/BENCHMARKS.md).

## Key Features

- **16 Value Types** (`include/kcenon/container/value_types.h`): `null_value`, `bool_value`, `short_value`, `ushort_value`, `int_value`, `uint_value`, `long_value`, `ulong_value`, `llong_value`, `ullong_value`, `float_value`, `double_value`, `string_value`, `bytes_value`, `container_value`, `array_value`.
- **Multiple Serialization Formats**: Binary, JSON, XML, and MessagePack via `value_container::serialize()`, `serialize_string()`, `deserialize()`, and `detect_format()`, with bounded deserialization depth (`#574`).
- **Unified `Result<T>` Error Handling**: Integrates with `kcenon::common::Result<T>` and `VoidResult` (`common_system`).
- **Concurrency & Memory Optimization**: Synchronized write wrapper (`thread_safe_container`), RCU-based lock-free reads (`rcu_value`, `epoch_manager`), custom `memory_pool` / `pool_allocator`, and zero-copy views (`get(key, as_view)`).
- **C++20 Modules (Experimental)**: Optional `kcenon::container_modules` target (`CONTAINER_BUILD_MODULES=ON`, CMake 3.28+).
- **Isolated gRPC Subproject**: An optional standalone `grpc/` subproject (not built by the root `CMakeLists.txt`) uses gRPC 1.60.0 and protobuf 4.25.1.

## Quick Start

### Requirements

| Dependency | Version | Required | Notes |
|------------|---------|----------|-------|
| C++20 Compiler | GCC 11+ / Clang 14+ / Apple Clang 14+ / MSVC 2022+ | Yes | C++20 Concepts required |
| CMake | 3.20+ | Yes | 3.28+ for C++20 modules |
| [common_system](https://github.com/kcenon/common_system) | latest | Yes | Only required ecosystem dependency |

### Installation via vcpkg

Configure the [kcenon vcpkg registry](https://github.com/kcenon/vcpkg-registry) in `vcpkg-configuration.json`, then install:

```bash
vcpkg install kcenon-container-system
```

In your `CMakeLists.txt`:

```cmake
find_package(container_system CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE container_system::container_system)
```

Backward-compatible aliases `container_system::container`, `ContainerSystem::container`, and `MessagingSystem::container` are also exported.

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
    // Build a structured container
    auto container = messaging_container_builder()
        .source("trading_engine", "session_001")
        .target("risk_monitor", "main")
        .message_type("market_data")
        .set("symbol", std::string("AAPL"))
        .set("price", 175.50)
        .set("volume", int64_t{1000000})
        .optimize_for_speed()
        .build();

    // Serialize to binary and JSON
    auto binary = container->serialize(value_container::serialization_format::binary);
    auto json = container->serialize_string(value_container::serialization_format::json);

    // Deserialize with automatic format detection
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

### Direct Value Container API

```cpp
#include <kcenon/container/container.h>

using namespace kcenon::container;

value_container c;
c.set("id", int64_t{12345})
 .set("name", std::string("John Doe"))
 .set("balance", 1500.75)
 .set("active", true);

if (auto opt = c.get("name")) {
    // opt is std::optional<optimized_value>
}
if (auto bal = c.get<double>("balance"); bal.is_ok()) {
    // bal.value() == 1500.75
}
```

## Build Options

| Option | Default | Description |
|--------|---------|-------------|
| `KCENON_WITH_COMMON_SYSTEM` | `ON` | Mandatory `common_system` integration (`OFF` fails configure) |
| `BUILD_TESTS` | `ON` | Build Google Test unit tests |
| `BUILD_SHARED_LIBS` | `OFF` | Build shared instead of static library |
| `USE_THREAD_SAFE_OPERATIONS` | `ON` | Enable thread-safe container operations |
| `USE_LOCKFREE_BY_DEFAULT` | `OFF` | Use lock-free implementations by default |
| `CONTAINER_USE_MEMORY_POOL` | `ON` | Enable custom memory pool for small allocations |
| `CONTAINER_ENABLE_COROUTINES` | `ON` | Enable C++20 coroutine async API |
| `ENABLE_MESSAGING_FEATURES` | `ON` | Enable messaging container builder and hooks |
| `ENABLE_PERFORMANCE_METRICS` | `ON` | Enable performance metrics collection |
| `CONTAINER_BUILD_MODULES` | `OFF` | Build experimental C++20 module target (`kcenon::container_modules`) |
| `CONTAINER_BUILD_BENCHMARKS` | `OFF` | Build Google Benchmark targets |
| `BUILD_FUZZING` | `OFF` | Build libFuzzer targets (MessagePack, JSON, XML) |

SIMD acceleration (ARM NEON / x86 AVX2) is auto-detected from target architecture compiler flags rather than controlled by a separate CMake option.

## Canonical Headers

Use `<kcenon/container/...>` for all includes (legacy `<container/...>` forwarding headers are deprecated):

- `<kcenon/container/container.h>` — Primary `value_container` / `message_buffer` API
- `<kcenon/container/value_types.h>` — 16 `value_types` enum and compile-time type map
- `<kcenon/container/value_store.h>` — Domain-agnostic key-value store
- `<kcenon/container/schema.h>` — Container schema validation
- `<kcenon/container/policy_container.h>` — Policy-based container variants (`recommended_container`)
- `<kcenon/container/simd_batch.h>` — SIMD batch operations
- `<kcenon/container/integration/messaging_integration.h>` — `messaging_container_builder`

## Ecosystem Integration

`container_system` sits at **Tier 1** of the 14-repository kcenon C++20 ecosystem, depending only on `common_system` (Tier 0). Downstream consumers include `messaging_system`, `file_trans_system`, `pacs_system`, and `database_system` (optional).

```mermaid
graph TD
    A[common_system - Tier 0] --> B[container_system - Tier 1]
    B --> C[messaging_system - Tier 5, experimental]
    B --> D[file_trans_system - Tier 5]
    B --> E[pacs_system - Tier 5]
    B -. optional .-> F[database_system - Tier 3]
```

See [docs/ECOSYSTEM.md](docs/ECOSYSTEM.md) for the dependency matrix and [kcenon Ecosystem Overview](https://github.com/kcenon/common_system/blob/main/docs/ECOSYSTEM_OVERVIEW.md) for the full 14-repository catalog.

## Documentation

| Document | Description |
|----------|-------------|
| [Getting Started](docs/GETTING_STARTED.md) | Setup, CMake presets, and first build |
| [Architecture](docs/ARCHITECTURE.md) | Minimal dependency architecture and internals |
| [API Reference](docs/API_REFERENCE.md) | Public types, serialization, and error codes |
| [Features](docs/FEATURES.md) | Detailed feature overview and thread-safety guarantees |
| [Benchmarks](docs/BENCHMARKS.md) | Reproducible benchmark suites and measurement methodology |
| [Async Guide](docs/ASYNC_GUIDE.md) | C++20 coroutine `task<T>`, `generator<T>`, and `async_container` |
| [Schema & Serialization Policy](docs/SERIALIZATION_SCHEMA_POLICY_GUIDE.md) | Schema validation and format selection |
| [SOUP Compliance](docs/SOUP.md) | IEC 62304 third-party software provenance |
| [Changelog](CHANGELOG.md) | Release history and breaking-change notices |
| [Documentation Index](docs/README.md) | Full documentation registry |

## Contributing & License

Contributions are welcome via Pull Request against the target branch; see [docs/contributing/CONTRIBUTING.md](docs/contributing/CONTRIBUTING.md) and open issues on [GitHub Issues](https://github.com/kcenon/container_system/issues).

Licensed under the Apache-2.0 WITH LLVM-exception license — see [LICENSE](LICENSE) for details.
