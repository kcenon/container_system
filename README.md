[![CI](https://github.com/kcenon/container_system/actions/workflows/ci.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/ci.yml)
[![Code Coverage](https://github.com/kcenon/container_system/actions/workflows/coverage.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/coverage.yml)
[![codecov](https://codecov.io/gh/kcenon/container_system/branch/main/graph/badge.svg)](https://codecov.io/gh/kcenon/container_system)
[![Static Analysis](https://github.com/kcenon/container_system/actions/workflows/static-analysis.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/static-analysis.yml)
[![Security Scan](https://github.com/kcenon/container_system/actions/workflows/osv-scanner.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/osv-scanner.yml)
[![Documentation](https://github.com/kcenon/container_system/actions/workflows/build-Doxygen.yaml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/build-Doxygen.yaml)
[![License](https://img.shields.io/github/license/kcenon/container_system)](https://github.com/kcenon/container_system/blob/main/LICENSE)

# Container System

**Status: active** | **Latest published release:** [v1.0.0](https://github.com/kcenon/container_system/releases/tag/v1.0.0)

> **Language:** **English** | [한국어](README.kr.md)

## Table of Contents

- [Overview](#overview)
- [Quick Start](#quick-start)
- [Core Features](#core-features)
- [Performance Highlights](#performance-highlights)
- [Architecture Overview](#architecture-overview)
- [C++20 Module Support](#c20-module-support)
- [Documentation](#documentation)
- [Value Types](#value-types)
- [Ecosystem Integration](#ecosystem-integration)
- [Platform Support](#platform-support)
- [Thread Safety](#thread-safety)
- [Error Handling](#error-handling)
- [API Stability](#api-stability)
- [Contributing](#contributing)
- [License](#license)

## Overview

The Container System is a high-performance C++20 type-safe container framework designed for comprehensive data management in messaging systems and general-purpose applications. Built with a modular, interface-based architecture featuring SIMD optimizations and seamless ecosystem integration.

**Key Highlights**:
- **Type Safety**: Strongly-typed value system with compile-time checks
- **High Performance**: SIMD-accelerated operations (1.8M serializations/sec, 25M SIMD ops/sec)
- **Well-Tested**: Comprehensive unit, sanitizer, and fuzzing test coverage
- **Cross-Platform**: Native support for Linux, macOS, Windows with optimized build scripts
- **Multiple Formats**: Binary, JSON, XML, MessagePack serialization with automatic format detection

### Mission

Making high-performance data serialization **accessible**, **type-safe**, and **efficient** for developers worldwide.

## Purpose and Scope

### What is container_system?

container_system provides **container-specific optimizations** for common_system:

- **fast_parser.h**: High-performance parsing optimizations for serialization formats
- Dependencies on common_system are managed via CMake FetchContent

container_system is a **high-performance serializable data container library** that provides:

1. **Type-safe key-value storage**: Store and retrieve heterogeneous data with compile-time type safety
2. **Multiple serialization formats**: Binary, JSON, and XML with automatic format detection
3. **SIMD-optimized operations**: Hardware-accelerated processing for numeric arrays and batch operations
4. **Messaging system integration**: Native support for building structured messages for inter-process communication

### When to Use container_system

**Use container_system for:**
- Building type-safe message payloads for messaging systems
- High-performance data serialization (1.8M ops/sec)
- Cross-platform data interchange with format flexibility
- Applications requiring SIMD-accelerated container operations
- Systems needing thread-safe concurrent data access

**Use common_system instead for:**
- General utilities (logging, error handling, configuration management)
- Dependency injection infrastructure
- Abstract interfaces and design patterns
- Cross-cutting concerns (adapters, bootstrap, utilities)

### Relationship with common_system

```
common_system (Foundation)
       │
       │ depends on
       ▼
container_system (Data Serialization)
       │
       │ used by
       ▼
messaging_system, file_trans_system, pacs_system, database_system (optional)
```

- **common_system**: Provides foundational infrastructure (DI, logging, error handling, interfaces)
- **container_system**: Specializes in high-performance data containers and serialization
- **Other systems**: Consume container_system for data exchange and storage

## Quick Start

### Installation via vcpkg

```bash
vcpkg install kcenon-container-system
```

In your `CMakeLists.txt`:
```cmake
find_package(container_system CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE container_system::container)
```

### Basic Usage Example

```cpp
#include <kcenon/container/container.h>  // Canonical include path

using namespace container_module;

int main() {
    // Create container using builder pattern
    auto container = messaging_container_builder()
        .source("trading_engine", "session_001")
        .target("risk_monitor", "main")
        .message_type("market_data")
        .add_value("symbol", "AAPL")
        .add_value("price", 175.50)
        .add_value("volume", 1000000)
        .optimize_for_speed()
        .build();

    // High-performance binary serialization
    std::string binary_data = container->serialize();  // 1.8M ops/sec

    // Human-readable JSON
    std::string json_data = container->to_json();

    // Deserialize
    auto restored = std::make_shared<value_container>(binary_data);
    auto price = restored->get_value("price");

    return 0;
}
```

### Dependencies

container_system has a **minimal dependency architecture** - the cleanest in the ecosystem:

```
container_system
       │
       ▼
common_system (ONLY required ecosystem dependency)
```

| Aspect | Status | Notes |
|--------|--------|-------|
| Required ecosystem dependencies | 1 | Only common_system |
| Optional ecosystem dependencies | 0 | No conditional compilation needed |
| Circular dependency risk | None | Only depends downward |
| Isolated build | ✅ | Can build with only common_system |

> **Optional module boundary**: The repository also contains an isolated `grpc/`
> subproject that is not built by the root `CMakeLists.txt`. It is a separately
> scoped deliverable with its own gRPC/protobuf dependency path.

**Why this matters:**
- Faster compilation times
- Easier testing and debugging
- Clear architectural boundaries
- Reduced coupling with other modules

📖 **[Minimal Dependency Architecture →](docs/ARCHITECTURE.md#minimal-dependency-architecture)**

### Requirements

| Dependency | Version | Required | Description |
|------------|---------|----------|-------------|
| C++20 Compiler | GCC 11+ / Clang 14+ / Apple Clang 14+ / MSVC 2022+ | Yes | C++20 Concepts support required |
| CMake | 3.20+ | Yes | Build system |
| common_system | latest | Yes | C++20 Concepts and common interfaces |
| vcpkg | latest | Optional | Package management (recommended) |

#### Optional Module Deliverables

| Module | Built by Root Project | Dependencies | Scope |
|--------|-----------------------|--------------|-------|
| `grpc/` | No | `protobuf` 4.25.1, `gRPC` 1.60.0, system threads | Isolated integration module built with `cmake -S grpc -B build-grpc` |

SBOM artifacts treat `grpc/` as a module-scoped optional deliverable. The root
package dependency inventory covers `vcpkg.json`, and the SBOM report adds a
separate section for the isolated gRPC build path when that module is relevant.

```bash
cmake -S grpc -B build-grpc
cmake --build build-grpc
```

### Installation

container_system automatically fetches `common_system` using CMake FetchContent during build. No manual dependency cloning required.

#### Quick Start Build

```bash
# Clone container_system
git clone https://github.com/kcenon/container_system.git
cd container_system

# Build (common_system will be fetched automatically)
./scripts/build.sh           # Linux/macOS
# or
scripts\build.bat            # Windows (CMD)
.\scripts\build.ps1          # Windows (PowerShell)

# Run examples
./build/examples/basic_container_example
```

#### Alternative: Local Development with common_system

If you're developing both `container_system` and `common_system` simultaneously:

```bash
# Clone both repositories as siblings
git clone https://github.com/kcenon/common_system.git
git clone https://github.com/kcenon/container_system.git

cd container_system

# CMake will detect ../common_system automatically
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
```

#### Dependency Resolution Priority

The build system searches for `common_system` in this order:

1. **Cache variable**: `COMMON_SYSTEM_ROOT` (CMake option)
2. **Environment variable**: `$COMMON_SYSTEM_ROOT`
3. **Sibling directory**: `../common_system` (local development)
4. **Subdirectory**: `./common_system` (CI/CD)
5. **FetchContent**: Automatic download from GitHub (default)

To force FetchContent:

```bash
cmake -S . -B build -DUNIFIED_ALLOW_FETCHCONTENT=ON
```

To use a specific common_system location:

```bash
cmake -S . -B build -DCOMMON_SYSTEM_ROOT=/path/to/common_system
```

#### Offline Build

For offline or airgapped environments, pre-populate the CMake FetchContent cache:

```bash
# Pre-fetch dependencies
cmake -S . -B build_deps -DCMAKE_BUILD_TYPE=Release

# Later, build offline using the cache
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DFETCHCONTENT_FULLY_DISCONNECTED=ON
cmake --build build
```

## Core Features

### Type-Safe Value System
- **16 built-in types**: From null to nested containers and typed arrays
- **Compile-time checks**: Template metaprogramming ensures type safety
- **Runtime validation**: Type checking during deserialization
- **Zero overhead**: No runtime cost for type safety

### High-Performance Serialization
- **Binary format**: 1.8M ops/sec with ~10% overhead
- **JSON format**: 950K ops/sec, human-readable
- **XML format**: 720K ops/sec with schema validation
- **Auto-detection**: Automatic format identification

### SIMD Acceleration
- **ARM NEON**: 3.2x speedup on Apple Silicon (M1/M2/M3)
- **x86 AVX2**: 2.5x speedup on Intel/AMD processors
- **Auto-detection**: Platform-specific optimization selection
- **25M ops/sec**: Numeric array processing throughput

### Thread Safety
- **Synchronized reads**: Reads are guarded by an internal `shared_mutex`, so concurrent readers are safe without external locking; use `thread_safe_container` for concurrent writers.
- **Thread-safe wrapper**: Optional `thread_safe_container` for writes
- **Linear scaling**: 7.5x throughput with 8 threads
- **Zero data races**: ThreadSanitizer validated

### Production Quality
- **RAII Resource Management**: Deterministic ownership and automatic cleanup across containers and values
- **Zero memory leaks**: AddressSanitizer clean
- **Zero data races**: ThreadSanitizer validated
- **123+ tests**: Comprehensive test coverage
- **85%+ coverage**: Line coverage with continuous monitoring

📚 **[Complete Features →](docs/FEATURES.md)**

## Performance Highlights

*Benchmarks on Apple M1 (8 cores, ARM NEON), macOS 26.1, Release build*

| Operation | Throughput | Notes |
|-----------|-----------|-------|
| **Container Creation** | 2M/sec | Empty container with header |
| **Value Addition** | 4.5M/sec | Numeric values with SIMD |
| **Binary Serialization** | 1.8M/sec | 1KB container, ~10% overhead |
| **JSON Serialization** | 950K/sec | Pretty-print enabled |
| **SIMD Operations** | 25M/sec | ARM NEON acceleration |
| **Move Operations** | 4.2M/sec | Zero-copy semantics |

**Platform Comparison**:

| Platform | Architecture | Binary Ser. | SIMD Speedup |
|----------|-------------|-------------|--------------|
| Apple M1 | ARM64 | 1.8M/sec | 3.2x (NEON) |
| Intel i7-12700K | x64 | 1.6M/sec | 2.5x (AVX2) |
| AMD Ryzen 9 | x64 | 1.55M/sec | 2.3x (AVX2) |

⚡ **[Full Benchmarks →](docs/BENCHMARKS.md)**

## Architecture Overview

### Ecosystem Position

```
                    ┌─────────────────┐
                    │  common_system  │
                    │  (Foundation)   │
                    └────────┬────────┘
                             │
                             ▼
                    ┌─────────────────┐
                    │container_system │
                    │(Data Containers)│
                    └────────┬────────┘
                             │ used by
       ┌─────────────────────┼─────────────────────┐
       │                     │                     │
       ▼                     ▼                     ▼
┌────────────────┐  ┌─────────────────┐   ┌──────────────┐
│messaging_system│  │file_trans_system│   │ pacs_system  │
└────────────────┘  └─────────────────┘   └──────────────┘
```

container_system has **minimal dependencies** - only common_system is required (also used optionally by `database_system`, in integrated mode by `pacs_bridge`, and transitively by `dicom_viewer`).
This makes it ideal as a foundational data layer for the ecosystem.

**Integration Benefits**:
- **Type-safe data containers**: Prevents runtime errors with compile-time checks
- **Performance-optimized**: SIMD acceleration for high-throughput operations
- **Universal serialization**: Binary, JSON, XML for diverse integration needs
- **Unified data model**: Consistent structure across the entire ecosystem

🏗️ **[Architecture Guide →](docs/ARCHITECTURE.md)**

## C++20 Module Support

Container System provides C++20 module support as an alternative to the header-based interface.

### Requirements for Modules

- **CMake 3.28+**
- **Clang 16+, GCC 14+, or MSVC 2022 17.4+**
- **common_system** with module support

### Building with Modules

```bash
cmake -B build -DCONTAINER_BUILD_MODULES=ON
cmake --build build
```

### Using Modules

```cpp
import kcenon.container;

int main() {
    // Use container components directly
    auto container = kcenon::container::value_container();
    container.set("key", "value");
}
```

### Module Structure

| Module | Contents |
|--------|----------|
| `kcenon.container` | Complete container framework (values, serialization, type system) |

> **Note**: C++20 modules are experimental. The header-based interface remains the primary API.

## Documentation

### Getting Started
- 📖 [Quick Start Guide](docs/guides/QUICK_START.md)
- 🔍 [Troubleshooting](docs/guides/TROUBLESHOOTING.md)
- 📋 [FAQ](docs/guides/FAQ.md) - Frequently asked questions

### Core Documentation
- 📚 [Features](docs/FEATURES.md) - Complete feature documentation
- ⚡ [Benchmarks](docs/BENCHMARKS.md) - Performance analysis
- 📦 [Project Structure](docs/PROJECT_STRUCTURE.md) - Code organization
- 🏆 [Production Quality](docs/PRODUCTION_QUALITY.md) - Quality metrics

### Technical Guides
- 🏛️ [Architecture](docs/ARCHITECTURE.md) - System design and patterns
- 📘 [API Reference](docs/API_REFERENCE.md) - Complete API documentation
- 🚀 [Performance](docs/performance/PERFORMANCE.md) - SIMD optimization guide
- 🔗 [Integration](docs/guides/INTEGRATION.md) - Ecosystem integration

### Development
- 🔄 [Migration](docs/guides/MIGRATION.md) - Migration from messaging_system
- 🧪 [Testing](docs/contributing/TESTING.md) - Testing guidelines

**Language Support**: Most documents available in English and Korean (`*.kr.md`)

## Value Types

The container system supports 16 distinct value types (indices 0–15):

| Category | Types | Size |
|----------|-------|------|
| **Primitive** | null, bool, char | 0-1 byte |
| **Integers** | int8, uint8, int16, uint16, int32, uint32, int64, uint64 | 1-8 bytes |
| **Floating** | float, double | 4-8 bytes |
| **Complex** | bytes, container, string | Variable |

**Example**:
```cpp
using namespace container_module;

// Create values using factory
auto int_val = value_factory::create_int64("id", 12345);
auto str_val = value_factory::create_string("name", "John Doe");
auto dbl_val = value_factory::create_double("balance", 1500.75);
auto bool_val = value_factory::create_bool("active", true);

// Add to container
container->add_value(int_val);
container->add_value(str_val);
container->add_value(dbl_val);
container->add_value(bool_val);
```

📚 **[Value Types Details →](docs/FEATURES.md#value-types)**

## Ecosystem Integration

### Ecosystem Dependency Map

Solid arrows = required ecosystem dependencies; dashed arrows = optional or integration-mode dependencies.

```mermaid
graph TD
    common["Tier 0: common_system"]
    thread["Tier 1: thread_system"]
    container["Tier 1: container_system"]
    logger["Tier 2: logger_system"]
    monitoring["Tier 3: monitoring_system"]
    database["Tier 3: database_system"]
    network["Tier 4: network_system (Zero-Asio)"]
    messaging["Tier 5: messaging_system (experimental)"]
    file_trans["Tier 5: file_trans_system"]
    pacs["Tier 5: pacs_system"]
    bridge["Tier 6: pacs_bridge"]
    viewer["Tier 6: dicom_viewer"]

    thread --> common
    container --> common
    logger --> common
    logger -.-> thread
    monitoring --> common
    monitoring --> thread
    monitoring -.-> logger
    monitoring -.-> network
    database --> common
    database -.-> thread
    database -.-> container
    database -.-> logger
    database -.-> monitoring
    network --> common
    network --> thread
    messaging --> common
    messaging --> thread
    messaging --> container
    messaging -.-> network
    messaging -.-> logger
    messaging -.-> monitoring
    messaging -.-> database
    file_trans --> common
    file_trans --> thread
    file_trans --> container
    file_trans --> network
    file_trans -.-> logger
    pacs --> common
    pacs --> thread
    pacs --> container
    pacs --> logger
    pacs --> network
    pacs -.-> database
    pacs -.-> monitoring
    bridge -.-> pacs
    bridge -.-> messaging
    bridge -.-> network
    viewer --> pacs
```

> **Ecosystem reference**:
> - [common_system](https://github.com/kcenon/common_system) — Tier 0: `Result<T>` error handling and shared interfaces (required dependency)
> - Required consumers: [messaging_system](https://github.com/kcenon/messaging_system), [file_trans_system](https://github.com/kcenon/file_trans_system), [pacs_system](https://github.com/kcenon/pacs_system), [pacs_bridge](https://github.com/kcenon/pacs_bridge) (integrated), [dicom_viewer](https://github.com/kcenon/dicom_viewer) (transitive)
> - Optional consumer: [database_system](https://github.com/kcenon/database_system)
> - Full ecosystem documentation: [docs/ECOSYSTEM.md](docs/ECOSYSTEM.md) | [kcenon Ecosystem Overview](https://github.com/kcenon/common_system/blob/main/docs/ECOSYSTEM_OVERVIEW.md)

### With Messaging System
```cpp
#include <messaging_system/messaging_client.h>

auto client = std::make_shared<messaging_client>("client_01");

auto message = messaging_container_builder()
    .source("client_01", "session_123")
    .target("server", "main")
    .message_type("request")
    .add_value("action", "query")
    .build();

client->send_container(message);
```

### With Network System
```cpp
#include <network_system/tcp_client.h>

auto tcp_client = network_system::TcpClient::create("localhost", 8080);

// Serialize and send
std::string data = container->serialize();
tcp_client->send(data);

// Receive and deserialize
auto received = tcp_client->receive();
auto restored = std::make_shared<value_container>(received);
```

### With Database System
```cpp
#include <database_system/database_manager.h>

database_manager db;
db.connect("host=localhost dbname=app");

// Store as BLOB
std::string data = container->serialize();
db.insert_query("INSERT INTO messages (data) VALUES (?)", data);
```

🌐 **[Ecosystem Integration →](docs/ECOSYSTEM.md)** | **[Integration Guide →](docs/guides/INTEGRATION.md)** | **[kcenon Ecosystem Overview →](https://github.com/kcenon/common_system/blob/main/docs/ECOSYSTEM_OVERVIEW.md)**

## Building

### Basic Build

```bash
# Configure
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release

# Build
cmake --build build -j$(nproc)

# Run tests
cd build && ctest
```

### Build Options

| Option | Description | Default |
|--------|-------------|---------|
| `ENABLE_MESSAGING_FEATURES` | Messaging optimizations | ON |
| `ENABLE_PERFORMANCE_METRICS` | Performance monitoring | OFF |
| `ENABLE_SIMD` | SIMD optimizations | ON |
| `BUILD_CONTAINER_EXAMPLES` | Build examples | ON |
| `BUILD_TESTING` | Build tests | ON |

### CMake Integration

#### Option 1: FetchContent (Recommended)

```cmake
include(FetchContent)

# Fetch container_system (common_system will be fetched automatically)
FetchContent_Declare(
    container_system
    GIT_REPOSITORY https://github.com/kcenon/container_system.git
    GIT_TAG v1.0.0  # Pin to a specific release tag; do NOT use main
)
FetchContent_MakeAvailable(container_system)

target_link_libraries(your_target PRIVATE ContainerSystem::container)
```

#### Option 2: Add as Subdirectory

```cmake
# If you have container_system as a subdirectory
add_subdirectory(container_system)
target_link_libraries(your_target PRIVATE ContainerSystem::container)
```

#### Dependency Management

container_system automatically handles `common_system` dependency:

```cmake
# In your project's CMakeLists.txt
include(FetchContent)

FetchContent_Declare(
    container_system
    GIT_REPOSITORY https://github.com/kcenon/container_system.git
    GIT_TAG v1.0.0  # Pin to a specific release tag; do NOT use main
)

# common_system will be fetched automatically via UnifiedDependencies.cmake
FetchContent_MakeAvailable(container_system)

# Link against container_system
target_link_libraries(my_app PRIVATE ContainerSystem::container)
```

**Advanced**: Override common_system location:

```cmake
# Use specific common_system location
set(COMMON_SYSTEM_ROOT "/path/to/custom/common_system" CACHE PATH "Path to common_system")

FetchContent_Declare(container_system ...)
FetchContent_MakeAvailable(container_system)
```

🔧 **[Build Guide →](docs/guides/QUICK_START.md)**

## Platform Support

| Platform | Architecture | Compiler | SIMD | Status |
|----------|-------------|----------|------|--------|
| **Linux** | x86_64, ARM64 | GCC 11+, Clang 14+ | AVX2, NEON | ✅ |
| **macOS** | x86_64, ARM64 (Apple Silicon) | Apple Clang 14+, Clang 14+ | AVX2, NEON | ✅ |
| **Windows** | x86, x64 | MSVC 2022+, Clang 14+ | AVX2 | ✅ |

**Native Build Scripts**:
- Linux/macOS: `scripts/dependency.sh`, `scripts/build.sh`
- Windows: `scripts/dependency.bat`, `scripts/build.bat`, `scripts/dependency.ps1`, `scripts/build.ps1`

## Thread Safety

### Concurrent Read Operations

**Guarantee**: Reads are guarded by an internal `shared_mutex`, so concurrent readers are safe without external locking; use `thread_safe_container` for concurrent writers.

```cpp
// Multiple threads can safely read
std::vector<std::thread> readers;
for (int i = 0; i < 8; ++i) {
    readers.emplace_back([&container]() {
        auto value = container->get_value("price");
        // Safe concurrent read
    });
}
```

**Performance**: 7.5x speedup with 8 threads (linear scaling)

### Concurrent Write Operations

**Use**: `thread_safe_container` for synchronized writes

```cpp
#include <container/internal/thread_safe_container.h>

auto safe_container = std::make_shared<thread_safe_container>(container);

std::vector<std::thread> workers;
for (int i = 0; i < 4; ++i) {
    workers.emplace_back([&safe_container, i]() {
        safe_container->set_value("thread_" + std::to_string(i),
                                 int32_value,
                                 std::to_string(i));
    });
}
```

**Validation**: Zero data races (ThreadSanitizer verified)

## Error Handling

### Result&lt;T&gt; Error Handling

When built with `common_system` integration, container operations expose `Result<T>` error handling via `core/container/result_integration.h` (error codes `-400` to `-499` in `common_system`). See `tests/result_api_tests.cpp` for verified usage examples.

## API Stability

Starting with **v1.0.0**, container_system provides the following API guarantees:

### Stable Public API

All types and functions in `include/kcenon/container/` are part of the stable public API:

| Component | Header | Stability |
|-----------|--------|-----------|
| `value_container` / `message_buffer` | `container.h` | **Stable** |
| Value types (`optimized_value`, `value_variant`) | `value_types.h` | **Stable** |
| Serializer strategy + factory | `serializers/*.h` | **Stable** |
| Result-based API (`*_result` methods) | `container/result_integration.h` | **Stable** |
| Error codes | `container/error_codes.h` | **Stable** |
| Schema validation | `container/schema.h` | **Stable** |
| Policy containers | `policy_container.h`, `storage_policy.h` | **Stable** |

### Internal API

Headers under `internal/` (e.g., `memory_pool.h`, `simd_processor.h`, `thread_safe_container.h`) are implementation details and may change without notice between minor versions.

### Deprecation Policy

- Deprecated features are marked with `[[deprecated]]` and documented in `CHANGELOG.md`
- Deprecated features remain available for at least **one minor version** before removal
- Migration guides are provided in `docs/guides/` for all breaking changes

### Versioning

This project follows [Semantic Versioning](https://semver.org/):
- **Patch** (1.0.x): Bug fixes, no API changes
- **Minor** (1.x.0): New features, backward-compatible
- **Major** (x.0.0): Breaking API changes (with migration guide)

For migration from 0.x, see [docs/guides/MIGRATION.md](docs/guides/MIGRATION.md).

## Include Paths

### Canonical Include Path

The canonical include path for container_system is:

```cpp
#include <kcenon/container/container.h>
```

### Available Headers

| Header | Purpose |
|--------|---------|
| `<kcenon/container/container.h>` | Main entry point - includes all core functionality |
| `<container/core/container.h>` | Core container implementation |
| `<container/core/value_types.h>` | Value type definitions |
| `<container/internal/thread_safe_container.h>` | Thread-safe container wrapper |
| `<core/container/result_integration.h>` | Result-based error handling integration (when built with `common_system`) |

## Contributing

We welcome contributions! Please see our [Contributing Guide](docs/contributing/CONTRIBUTING.md) for details.

### Development Setup

1. Fork the repository
2. Create feature branch (`git checkout -b feature/amazing-feature`)
3. Commit changes (`git commit -m 'Add amazing feature'`)
4. Push to branch (`git push origin feature/amazing-feature`)
5. Open Pull Request

### Code Style

- Follow modern C++ best practices
- Use RAII and smart pointers
- Maintain formatting (clang-format provided)
- Write comprehensive tests

## Support & Contributing

- 🐛 [Issue Tracker](https://github.com/kcenon/container_system/issues)
- 🤝 [Contributing Guide](docs/contributing/CONTRIBUTING.md)
- 📧 Email: kcenon@naver.com

## License

This project is licensed under the BSD 3-Clause License - see the [LICENSE](LICENSE) file for details.

## Acknowledgments

- Inspired by modern serialization frameworks and high-performance computing practices
- Built with C++20 features (GCC 11+, Clang 14+, MSVC 2022+) for maximum performance and safety
- Maintained by kcenon@naver.com

---

<p align="center">
  Made with ❤️ by 🍀☀🌕🌥 🌊
</p>
