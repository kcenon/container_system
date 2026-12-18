[![CI](https://github.com/kcenon/container_system/actions/workflows/ci.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/ci.yml)
[![Code Coverage](https://github.com/kcenon/container_system/actions/workflows/coverage.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/coverage.yml)
[![codecov](https://codecov.io/gh/kcenon/container_system/branch/main/graph/badge.svg)](https://codecov.io/gh/kcenon/container_system)
[![Static Analysis](https://github.com/kcenon/container_system/actions/workflows/static-analysis.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/static-analysis.yml)
[![Security Scan](https://github.com/kcenon/container_system/actions/workflows/osv-scanner.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/osv-scanner.yml)
[![Documentation](https://github.com/kcenon/container_system/actions/workflows/build-Doxygen.yaml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/build-Doxygen.yaml)
[![License](https://img.shields.io/github/license/kcenon/container_system)](LICENSE)

# Container System

**Status: active** | **Latest published release:** [v1.0.0](https://github.com/kcenon/container_system/releases/tag/v1.0.0)

> **Language:** [English](README.md) | **한국어**

## 개요

`container_system`은 [kcenon](https://github.com/kcenon) 에코시스템의 C++20 타입 안전 직렬화 데이터 컨테이너 라이브러리입니다. 16개 값 타입의 강타입 키-값 저장소, 포맷 자동 감지 기반 다중 직렬화(Binary, JSON, XML, MessagePack), 자동 감지 SIMD 배치 처리(ARM NEON / x86 AVX2), RCU 기반 동시 읽기 및 C++20 코루틴 API를 제공합니다.

벤치마크 결과와 측정 방법론은 [docs/BENCHMARKS.kr.md](docs/BENCHMARKS.kr.md)에서 별도로 관리합니다.

## 주요 기능

- **16개 값 타입** (`include/kcenon/container/value_types.h`): `null_value`, `bool_value`, `short_value`, `ushort_value`, `int_value`, `uint_value`, `long_value`, `ulong_value`, `llong_value`, `ullong_value`, `float_value`, `double_value`, `string_value`, `bytes_value`, `container_value`, `array_value`.
- **다중 직렬화 포맷**: `value_container::serialize()`, `serialize_string()`, `deserialize()`, `detect_format()`을 통한 Binary/JSON/XML/MessagePack 지원 및 역직렬화 깊이 제한(`#574`).
- **통합 `Result<T>` 오류 처리**: `common_system`의 `kcenon::common::Result<T>` 및 `VoidResult` 통합.
- **동시성 및 메모리 최적화**: 동기화 쓰기 래퍼(`thread_safe_container`), RCU 기반 락프리 읽기(`rcu_value`, `epoch_manager`), 커스텀 `memory_pool` / `pool_allocator`, 제로 카피 뷰(`get(key, as_view)`).
- **C++20 모듈 (실험적)**: 선택적 `kcenon::container_modules` 타깃 (`CONTAINER_BUILD_MODULES=ON`, CMake 3.28+).
- **격리된 gRPC 서브프로젝트**: 루트 `CMakeLists.txt`와 분리된 선택적 `grpc/` 서브프로젝트(gRPC 1.60.0 + protobuf 4.25.1).

## 빠른 시작

### 요구사항

| 의존성 | 버전 | 필수 | 비고 |
|--------|------|------|------|
| C++20 컴파일러 | GCC 11+ / Clang 14+ / Apple Clang 14+ / MSVC 2022+ | 예 | C++20 Concepts 지원 필요 |
| CMake | 3.20+ | 예 | C++20 모듈 빌드 시 3.28+ |
| [common_system](https://github.com/kcenon/common_system) | latest | 예 | 유일한 필수 에코시스템 의존성 |

### vcpkg 설치

`vcpkg-configuration.json`에 [kcenon vcpkg registry](https://github.com/kcenon/vcpkg-registry)를 설정한 뒤 설치합니다:

```bash
vcpkg install kcenon-container-system
```

`CMakeLists.txt` 연동:

```cmake
find_package(container_system CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE container_system::container_system)
```

하위 호환 별칭 `container_system::container`, `ContainerSystem::container`, `MessagingSystem::container`도 함께 제공됩니다.

### 소스 빌드

```bash
git clone https://github.com/kcenon/container_system.git
cd container_system
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

### 기본 사용 예제

```cpp
#include <kcenon/container/container.h>
#include <kcenon/container/integration/messaging_integration.h>

#include <cstdint>
#include <memory>
#include <string>

using namespace kcenon::container;

int main() {
    // 구조화된 컨테이너 생성
    auto container = messaging_container_builder()
        .source("trading_engine", "session_001")
        .target("risk_monitor", "main")
        .message_type("market_data")
        .set("symbol", std::string("AAPL"))
        .set("price", 175.50)
        .set("volume", int64_t{1000000})
        .optimize_for_speed()
        .build();

    // Binary 및 JSON 직렬화
    auto binary = container->serialize(value_container::serialization_format::binary);
    auto json = container->serialize_string(value_container::serialization_format::json);

    // 포맷 자동 감지 역직렬화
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

### 직접 값 컨테이너 API

```cpp
#include <kcenon/container/container.h>

using namespace kcenon::container;

value_container c;
c.set("id", int64_t{12345})
 .set("name", std::string("John Doe"))
 .set("balance", 1500.75)
 .set("active", true);

if (auto opt = c.get("name")) {
    // opt는 std::optional<optimized_value>
}
if (auto bal = c.get<double>("balance"); bal.is_ok()) {
    // bal.value() == 1500.75
}
```

## 빌드 옵션

| 옵션 | 기본값 | 설명 |
|------|--------|------|
| `KCENON_WITH_COMMON_SYSTEM` | `ON` | 필수 `common_system` 연동 (`OFF` 시 구성 실패) |
| `BUILD_TESTS` | `ON` | Google Test 유닛 테스트 빌드 |
| `BUILD_SHARED_LIBS` | `OFF` | 정적 대신 공유 라이브러리 빌드 |
| `USE_THREAD_SAFE_OPERATIONS` | `ON` | 스레드 안전 컨테이너 연산 활성화 |
| `USE_LOCKFREE_BY_DEFAULT` | `OFF` | 기본적으로 락프리 구현 사용 |
| `CONTAINER_USE_MEMORY_POOL` | `ON` | 소형 할당용 커스텀 메모리 풀 활성화 |
| `CONTAINER_ENABLE_COROUTINES` | `ON` | C++20 코루틴 비동기 API 활성화 |
| `ENABLE_MESSAGING_FEATURES` | `ON` | 메시징 컨테이너 빌더 및 훅 활성화 |
| `ENABLE_PERFORMANCE_METRICS` | `ON` | 성능 메트릭 수집 활성화 |
| `CONTAINER_BUILD_MODULES` | `OFF` | 실험적 C++20 모듈 타깃(`kcenon::container_modules`) 빌드 |
| `CONTAINER_BUILD_BENCHMARKS` | `OFF` | Google Benchmark 타깃 빌드 |
| `BUILD_FUZZING` | `OFF` | libFuzzer 타깃 빌드 (MessagePack, JSON, XML) |

SIMD 가속(ARM NEON / x86 AVX2)은 별도 CMake 옵션 없이 타깃 아키텍처 컴파일러 플래그에 따라 자동 감지됩니다.

## 표준 헤더 경로

모든 include는 `<kcenon/container/...>` 경로를 사용하세요(구 `<container/...>` 포워딩 헤더는 deprecated):

- `<kcenon/container/container.h>` — 핵심 `value_container` / `message_buffer` API
- `<kcenon/container/value_types.h>` — 16개 `value_types` 열거형 및 컴파일 타임 매핑
- `<kcenon/container/value_store.h>` — 도메인 독립 키-값 저장소
- `<kcenon/container/schema.h>` — 컨테이너 스키마 검증
- `<kcenon/container/policy_container.h>` — 정책 기반 컨테이너 변형(`recommended_container`)
- `<kcenon/container/simd_batch.h>` — SIMD 배치 연산
- `<kcenon/container/integration/messaging_integration.h>` — `messaging_container_builder`

## 에코시스템 통합

`container_system`은 14개 저장소 kcenon C++20 에코시스템의 **Tier 1**에 위치하며 `common_system`(Tier 0)에만 의존합니다. 하위 소비자로 `messaging_system`, `file_trans_system`, `pacs_system`, `database_system`(선택)이 있습니다.

```mermaid
graph TD
    A[common_system - Tier 0] --> B[container_system - Tier 1]
    B --> C[messaging_system - Tier 5, experimental]
    B --> D[file_trans_system - Tier 5]
    B --> E[pacs_system - Tier 5]
    B -. optional .-> F[database_system - Tier 3]
```

자세한 의존성 매트릭스는 [docs/ECOSYSTEM.md](docs/ECOSYSTEM.md), 전체 14개 저장소 카탈로그는 [kcenon Ecosystem Overview](https://github.com/kcenon/common_system/blob/main/docs/ECOSYSTEM_OVERVIEW.md)를 참조하세요.

## 문서

| 문서 | 설명 |
|------|------|
| [시작 가이드](docs/GETTING_STARTED.md) | 환경 설정, CMake 프리셋 및 첫 빌드 |
| [아키텍처](docs/ARCHITECTURE.kr.md) | 최소 의존성 아키텍처 및 내부 구조 |
| [API 레퍼런스](docs/API_REFERENCE.kr.md) | 공개 타입, 직렬화 및 오류 코드 |
| [주요 기능](docs/FEATURES.kr.md) | 기능 상세 설명 및 스레드 안전성 보장 |
| [벤치마크](docs/BENCHMARKS.kr.md) | 재현 가능한 벤치마크 스위트 및 측정 방법론 |
| [비동기 가이드](docs/ASYNC_GUIDE.md) | C++20 코루틴 `task<T>`, `generator<T>`, `async_container` |
| [스키마 및 직렬화 정책](docs/SERIALIZATION_SCHEMA_POLICY_GUIDE.md) | 스키마 검증 및 포맷 선택 |
| [SOUP 준수](docs/SOUP.md) | IEC 62304 서드파티 소프트웨어 출처 |
| [변경 이력](CHANGELOG.md) | 릴리스 이력 및 호환성 변경 안내 |
| [문서 색인](docs/README.md) | 전체 문서 레지스트리 |

## 기여 및 라이선스

기여는 Pull Request로 환영하며, 가이드라인은 [docs/contributing/CONTRIBUTING.md](docs/contributing/CONTRIBUTING.md) 및 [GitHub Issues](https://github.com/kcenon/container_system/issues)를 참조하세요.

Apache-2.0 WITH LLVM-exception — 자세한 내용은 [LICENSE](LICENSE) 파일을 참조하세요.
