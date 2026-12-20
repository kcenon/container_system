[![CI](https://github.com/kcenon/container_system/actions/workflows/ci.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/ci.yml)
[![Code Coverage](https://github.com/kcenon/container_system/actions/workflows/coverage.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/coverage.yml)
[![Static Analysis](https://github.com/kcenon/container_system/actions/workflows/static-analysis.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/static-analysis.yml)
[![Security Scan](https://github.com/kcenon/container_system/actions/workflows/osv-scanner.yml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/osv-scanner.yml)
[![Documentation](https://github.com/kcenon/container_system/actions/workflows/build-Doxygen.yaml/badge.svg)](https://github.com/kcenon/container_system/actions/workflows/build-Doxygen.yaml)

# Container System

**Status: active** | **Latest published release:** [v1.0.0](https://github.com/kcenon/container_system/releases/tag/v1.0.0)

> **Language:** [English](README.md) | **한국어**

## 개요

`container_system`은 [kcenon](https://github.com/kcenon) 에코시스템의 C++20 타입 안전 직렬화 데이터 컨테이너 라이브러리입니다. 16개 값 타입의 강타입 키-값 저장소, 포맷 자동 감지 기반 다중 직렬화 코덱(Binary, JSON, XML, MessagePack), 아키텍처 자동 감지 SIMD 배치 연산(ARM NEON / x86 AVX2), RCU 기반 동시 읽기 및 C++20 코루틴 지원을 제공합니다.

전체 가이드 목록은 [문서 색인](docs/README.md), 생성된 API 문서는 [Doxygen API 문서](https://kcenon.github.io/container_system/)를 참조하세요.

## 아키텍처

`value_container`(별칭 `message_buffer`)는 16개 `value_types`에 걸친 `std::variant` 기반 `optimized_value` 항목을 저장하고, `serializer_factory` 전략(`binary_serializer`, `json_serializer`, `xml_serializer`, `msgpack_serializer`)을 통해 직렬화를 수행합니다. 오류 전파는 `<kcenon/container/error_codes.h>`의 예약 대역 `[-499, -400]`을 통해 `kcenon::common::Result<T>`로 매핑됩니다.

계층 다이어그램, 와이어 포맷 명세 및 RCU/EBR 동시성 설계는 [docs/ARCHITECTURE.kr.md](docs/ARCHITECTURE.kr.md)를 참조하세요.

## 시작하기

### 요구사항

| 의존성 | 버전 | 필수 | 비고 |
|--------|------|------|------|
| C++20 컴파일러 | GCC 11+ / Clang 14+ / Apple Clang 14+ / MSVC 2022+ | 예 | C++20 Concepts 지원 필요 |
| CMake | 3.20+ | 예 | C++20 모듈 빌드 시 3.28+ |
| [common_system](https://github.com/kcenon/common_system) | latest | 예 | 유일한 필수 에코시스템 의존성 |

### vcpkg 및 CMake 설치

`vcpkg-configuration.json`에 [kcenon vcpkg registry](https://github.com/kcenon/vcpkg-registry)를 설정한 뒤 `kcenon-container-system`을 설치합니다:

```bash
vcpkg install kcenon-container-system
```

`CMakeLists.txt` 연동:

```cmake
find_package(container_system CONFIG REQUIRED)
target_link_libraries(your_target PRIVATE container_system::container_system)
```

설치된 `find_package(container_system)` 패키지는 `container_system::container_system`과 하위 호환 타깃 `container_system::container`, `ContainerSystem::container`를 내보냅니다. (`MessagingSystem::container`는 저장소 내 서브모듈 소비자용 빌드 트리 전용 별칭이며 `find_package`에서는 내보내지 않습니다.)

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

FetchContent, CMake 프리셋 및 직접 `value_container` 사용법은 [docs/GETTING_STARTED.md](docs/GETTING_STARTED.md)와 [docs/guides/QUICK_START.kr.md](docs/guides/QUICK_START.kr.md)를 참조하세요.

## API 레퍼런스

표준 헤더 경로는 `<kcenon/container/...>`입니다(구 `<container/...>` 포워딩 헤더는 deprecated):

- `<kcenon/container/container.h>` — 핵심 `value_container` / `message_buffer` API
- `<kcenon/container/value_types.h>` — 16개 `value_types` 열거형 및 컴파일 타임 매핑
- `<kcenon/container/value_store.h>` — 도메인 독립 키-값 저장소
- `<kcenon/container/schema.h>` — 스키마 검증 및 `validation_codes` (`-450..-459`)
- `<kcenon/container/error_codes.h>` — 표준 `error_codes` (`[-499, -400]`)
- `<kcenon/container/policy_container.h>` — 정책 기반 컨테이너 변형(`recommended_container`)
- `<kcenon/container/simd_batch.h>` — SIMD 배치 연산
- `<kcenon/container/integration/messaging_integration.h>` — `messaging_container_builder`

전체 레퍼런스는 [docs/API_REFERENCE.kr.md](docs/API_REFERENCE.kr.md)와 [docs/API_QUICK_REFERENCE.md](docs/API_QUICK_REFERENCE.md)를 참조하세요.

## 주요 기능

- **16개 값 타입**: `null_value`, `bool_value`, `short_value`, `ushort_value`, `int_value`, `uint_value`, `long_value`, `ulong_value`, `llong_value`, `ullong_value`, `float_value`, `double_value`, `string_value`, `bytes_value`, `container_value`, `array_value`.
- **다중 직렬화 코덱**: `serialize()`, `serialize_string()`, `deserialize()`, `detect_format()`을 통한 Binary, JSON, XML, MessagePack 지원 및 역직렬화 깊이 제한(`#574`).
- **통합 `Result<T>` 오류 처리**: `kcenon::common::Result<T>` 및 `VoidResult` 통합.
- **동시성 및 메모리 최적화**: `thread_safe_container`, RCU 기반 락프리 읽기(`rcu_value`, `epoch_manager`), 샤드된 `pool_allocator`, 비소유 스팬 뷰(`get(key, as_view)`).
- **C++20 모듈 (실험적)**: 선택적 `kcenon::container_modules` 타깃 (`CONTAINER_BUILD_MODULES=ON`, CMake 3.28+).
- **격리된 gRPC 서브프로젝트**: 루트 `CMakeLists.txt`와 분리된 선택적 `grpc/` 서브프로젝트(gRPC 1.60.0 + protobuf 4.25.1).

자세한 내용은 [docs/FEATURES.kr.md](docs/FEATURES.kr.md)와 [docs/ASYNC_GUIDE.md](docs/ASYNC_GUIDE.md)를 참조하세요.

## 구성 옵션

| 옵션 | 기본값 | 설명 |
|------|--------|------|
| `KCENON_WITH_COMMON_SYSTEM` | `ON` | 필수 `common_system` 연동 (`OFF` 시 구성 실패) |
| `BUILD_TESTS` | `ON` | Google Test 유닛 테스트 빌드 |
| `BUILD_SHARED_LIBS` | `OFF` | 선언 옵션 (`cmake/targets.cmake`의 `container_system` 타깃은 `STATIC`으로 정의됨) |
| `USE_THREAD_SAFE_OPERATIONS` | `ON` | 스레드 안전 컨테이너 연산 활성화 |
| `USE_LOCKFREE_BY_DEFAULT` | `OFF` | 기본적으로 락프리 구현 사용 |
| `CONTAINER_USE_MEMORY_POOL` | `ON` | 소형 할당용 커스텀 메모리 풀 활성화 |
| `CONTAINER_ENABLE_COROUTINES` | `ON` | C++20 코루틴 비동기 API 활성화 |
| `ENABLE_MESSAGING_FEATURES` | `ON` | 메시징 컨테이너 빌더 및 훅 활성화 |
| `ENABLE_PERFORMANCE_METRICS` | `ON` | 성능 메트릭 수집 활성화 |
| `CONTAINER_BUILD_MODULES` | `OFF` | 실험적 C++20 모듈 타깃(`kcenon::container_modules`) 빌드 |
| `CONTAINER_BUILD_BENCHMARKS` | `OFF` | Google Benchmark 타깃 빌드 |
| `BUILD_DOCUMENTATION` | `ON` | Doxygen `container_system_docs` / `docs` 타깃 활성화 |
| `BUILD_FUZZING` | `OFF` | libFuzzer 타깃 빌드 (MessagePack, JSON, XML) |

SIMD 가속(ARM NEON / x86 AVX2)은 별도 CMake 옵션이 아닌 컴파일러 플래그를 통해 자동 감지됩니다.

## 에코시스템 통합

`container_system`은 14개 저장소 kcenon C++20 에코시스템의 **Tier 1**에 위치하며 `common_system`(Tier 0)에만 의존합니다.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/diagrams/ecosystem-self-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/diagrams/ecosystem-self.svg">
  <img src="docs/assets/diagrams/ecosystem-self.svg" alt="container_system을 강조한 kcenon 14개 저장소 에코시스템 토폴로지">
</picture>

자세한 내용은 [docs/ECOSYSTEM.md](docs/ECOSYSTEM.md) 및 [docs/integration/README.md](docs/integration/README.md)를 참조하세요.

## 성능

벤치마크 결과, 측정 방법론 및 기록된 CI 베이스라인은 [docs/BENCHMARKS.kr.md](docs/BENCHMARKS.kr.md)와 [docs/performance/BASELINE.kr.md](docs/performance/BASELINE.kr.md)에서 관리합니다.

## 테스트

유닛, 통합, 새니타이저(ASan/TSan/UBSan), 퍼징 및 정적 분석 스위트가 CTest 및 GitHub Actions를 통해 실행됩니다. [docs/contributing/TESTING.md](docs/contributing/TESTING.md) 및 [docs/performance/SANITIZER_TEST_RESULTS.kr.md](docs/performance/SANITIZER_TEST_RESULTS.kr.md)를 참조하세요.

## 문제 해결

[docs/guides/TROUBLESHOOTING.md](docs/guides/TROUBLESHOOTING.md), [docs/guides/FAQ.md](docs/guides/FAQ.md)를 확인하거나 [GitHub Issues](https://github.com/kcenon/container_system/issues)에 제보해 주세요.

## 기여

Pull Request를 통해 기여할 수 있으며, 가이드라인은 [docs/contributing/CONTRIBUTING.md](docs/contributing/CONTRIBUTING.md) 및 [docs/contributing/README_POLICY.md](docs/contributing/README_POLICY.md)를 참조하세요.

## 변경 이력

릴리스 이력 및 호환성 변경 안내는 [CHANGELOG.md](CHANGELOG.md)를, 서드파티 소프트웨어 출처는 [docs/SOUP.md](docs/SOUP.md)를 참조하세요.

## 라이선스

Apache-2.0 WITH LLVM-exception 라이선스 — 자세한 내용은 [LICENSE](LICENSE) 파일을 참조하세요.
