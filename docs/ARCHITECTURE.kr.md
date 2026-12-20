---
doc_id: "CNT-ARCH-001"
doc_title: "아키텍처 문서 - Container System"
doc_version: "1.0.0"
doc_date: "2026-12-20"
doc_status: "Released"
project: "container_system"
category: "ARCH"
---

# 아키텍처 문서 - Container System

> **SSOT**: This document is the single source of truth for **아키텍처 문서 - Container System**.

> **버전:** 1.0.0
> **최종 업데이트:** 2026-12-20
> **언어:** [English](ARCHITECTURE.md) | **한국어**

> **참고 문서**: 교차 프로젝트 통합 맵은 [ECOSYSTEM.md](ECOSYSTEM.md), 코드 구성은 [PROJECT_STRUCTURE.kr.md](PROJECT_STRUCTURE.kr.md)를 참조하세요.

---

## 목차

- [개요](#개요)
- [설계 철학](#설계-철학)
- [최소 의존성 아키텍처](#최소-의존성-아키텍처)
- [핵심 원칙](#핵심-원칙)
- [시스템 아키텍처](#시스템-아키텍처)
- [컴포넌트 아키텍처](#컴포넌트-아키텍처)
- [통합 아키텍처](#통합-아키텍처)
- [메모리 관리](#메모리-관리)
- [성능 최적화](#성능-최적화)
- [직렬화 아키텍처](#직렬화-아키텍처)
- [디자인 패턴](#디자인-패턴)
- [스레드 안전성 아키텍처](#스레드-안전성-아키텍처)
- [오류 처리 전략](#오류-처리-전략)
- [Long/ULong 타입 정책 및 크로스 언어 호환성](#longulong-타입-정책-및-크로스-언어-호환성)
- [에코시스템 의존성](#에코시스템-의존성)

---

## 개요

> **교차 참조**:
> [API 레퍼런스](./API_REFERENCE.kr.md) — 컨테이너, 직렬화기 및 빌더 API
> [벤치마크](./BENCHMARKS.kr.md) — 직렬화 성능 및 SIMD 벤치마크
> [비동기 가이드](./ASYNC_GUIDE.md) — C++20 코루틴 비동기 컨테이너 사용법

> **에코시스템 참조**:
> [common_system API](https://github.com/kcenon/common_system/blob/main/docs/API_REFERENCE.kr.md) — 전역적으로 사용되는 `Result<T>` 오류 처리
> [common_system 아키텍처](https://github.com/kcenon/common_system/blob/main/docs/ARCHITECTURE.kr.md) — 공유 인터페이스를 제공하는 기반 계층

---

## 설계 철학

Container System은 세 가지 기본 원칙을 중심으로 설계되었습니다:

### 1. 성능 저하 없는 타입 안전성

C++20 concepts와 `std::variant`를 통해 컴파일 타임 타입 안전성을 제공하며, 런타임 타입 검사 오버헤드 없이 일반적인 프로그래밍 오류를 방지합니다.

**주요 설계 결정:**
- 다형성 값 저장을 위한 `std::variant` 사용 (컴파일 타임 타입 안전성)
- 타입 안전 값 생성을 위한 템플릿 메타프로그래밍
- 컴파일 타임 타입 매핑을 위한 `constexpr` 함수
- 인라인 함수와 이동 시맨틱을 통한 제로 비용 추상화

### 2. 기본적으로 성능 중심

모든 컴포넌트는 별도의 수동 튜닝 없이 고처리량 시나리오에 최적화되어 있습니다.

**성능 특성:**
- 컨테이너 생성: 5M 컨테이너/초 (빈 컨테이너)
- 바이너리 직렬화: 2M 컨테이너/초 (평균 1KB 크기)
- SIMD 가속 연산: 25M 숫자 연산/초
- 메모리 효율성: `std::variant` 기반 저장소 (~128바이트 기준)

### 3. 통합 우선 설계

독립 실행형 사용성을 유지하면서 에코시스템의 다른 모듈과 원활하게 통합되도록 설계되었습니다.

**통합 이점:**
- 메시징, 네트워크, 데이터베이스 시스템 전반의 통합 데이터 모델
- 각 전송 계층에 최적화된 네이티브 직렬화 코덱(Binary, JSON, XML, MessagePack)
- 확장 가능한 16개 값 타입 시스템

---

## 최소 의존성 아키텍처

`container_system`은 에코시스템에서 **최소 의존성 패턴**을 따르며 최대한의 빌드 격리와 유지보수성을 유지합니다.

### 의존성 철학

1. **빌드 격리**: 최소 의존성으로 독립적인 빌드 및 테스트 가능
2. **복잡성 감소**: 잠재적 충돌 감소 및 디버깅 단순화
3. **빠른 컴파일**: 헤더 및 타깃 결합도 최소화
4. **단방향 계층**: 순환 의존성 없이 하위 Tier 모듈에만 의존

| 측면 | 상태 | 비고 |
|------|------|------|
| 필수 에코시스템 의존성 | 1 (`common_system`) | `KCENON_WITH_COMMON_SYSTEM=ON` 필수 |
| 선택적 에코시스템 의존성 | 0 | 조건부 에코시스템 컴파일 불필요 |
| 순환 의존성 위험 | 없음 | 하향 전용 의존성 |
| 격리 빌드 | 가능 | `common_system`만으로 빌드 가능 |

### 통합 패턴

상위 계층 모듈이 `container_system`에 의존하며 그 반대는 성립하지 않습니다:

```cpp
// messaging_system이 container_system에 의존 (역방향 없음)
#include <kcenon/container/container.h>

namespace messaging_system {
    void send_message(std::shared_ptr<kcenon::container::value_container> container) {
        auto serialized = container->serialize(
            kcenon::container::value_container::serialization_format::binary);
        // ... 네트워크 전송
    }
}
```

### 외부 의존성

| 의존성 | 유형 | 필수 여부 | 용도 |
|--------|------|-----------|------|
| gRPC (1.60.0) | 외부 | 선택적 (격리된 `grpc/` 서브프로젝트) | RPC 전송 및 서비스 바인딩 |
| Protobuf (4.25.1) | 외부 | 선택적 (격리된 `grpc/` 서브프로젝트) | Protocol Buffer 직렬화 |
| Google Test (1.17.0) | 개발/테스트 | 테스트 전용 | 유닛 테스트 프레임워크 |
| Google Benchmark (1.9.5) | 개발/테스트 | 벤치마크 전용 | 성능 벤치마킹 |
| nlohmann_json (3.12.0) | 개발/테스트 | 테스트 FetchContent 폴백 | 테스트 빌드의 JSON 역직렬화 검증 |

### 빌드 구성

#### 최소 빌드 (코어만)

```bash
# common_system만 필요
cmake -S . -B build \
    -DBUILD_TESTS=OFF \
    -DCONTAINER_BUILD_BENCHMARKS=OFF

cmake --build build
```

#### 격리된 gRPC 통합 서브프로젝트

```bash
# gRPC와 Protobuf는 루트 CMakeLists.txt와 분리된 grpc/ 서브프로젝트에서 빌드
cmake -S grpc -B build-grpc
cmake --build build-grpc
```

#### 전체 테스트 빌드

```bash
cmake -S . -B build \
    -DBUILD_TESTS=ON \
    -DCONTAINER_BUILD_BENCHMARKS=ON

cmake --build build
```

---

## 핵심 원칙

### 모듈성

- **Core Layer**: `value_container`, `value_store`, `policy_container`, `value_types` (16개 타입), `error_codes`
- **Concurrency/SIMD/Memory Layer**: `thread_safe_container`, `rcu_value<T>`, `epoch_manager`, `simd_batch`, `pool_allocator`, `async_container`
- **Serialization/Schema Layer**: `serializer_factory` (`binary`, `json`, `xml`, `msgpack`), `container_schema`, `fast_parser`
- **Integration Layer**: `messaging_container_builder`, `message_container` / `message_buffer`

### 확장성

- `value_types` 열거형 및 `constexpr` 매핑을 통한 컴파일 타임 타입 등록
- `serializer_strategy` 인터페이스를 구현하는 플러그형 직렬화 전략
- `variant_value_factory` 및 방문자 패턴을 통한 타입 안전 디스패치

### 안전성

- RAII 기반 자동 리소스 관리 (AddressSanitizer 누수 0건)
- `std::shared_mutex` + RCU(`rcu_value<T>`, `epoch_manager`) 기반 동시성 제어
- `common::Result<T>` / `VoidResult`를 통한 강력한 예외 안전성 및 경계 오류 전파

---

## 시스템 아키텍처

### 계층화된 아키텍처

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="./assets/diagrams/layered-architecture-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="./assets/diagrams/layered-architecture.svg">
  <img src="./assets/diagrams/layered-architecture.svg" alt="common_system Tier 0부터 상위 소비자까지의 container_system 계층 아키텍처">
</picture>

### 데이터 흐름 아키텍처

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="./assets/diagrams/data-flow-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="./assets/diagrams/data-flow.svg">
  <img src="./assets/diagrams/data-flow.svg" alt="컨테이너 생성, 직렬화, 역직렬화 및 Result 디스패치 데이터 흐름">
</picture>

---

## 컴포넌트 아키텍처

### 1. 컨테이너 코어 (`include/kcenon/container/container.h`)

**책임:**
- 헤더 메타데이터 관리 (`source_id`, `source_sub_id`, `target_id`, `target_sub_id`, `message_type`, `version`)
- `optimized_value` 저장/조회 및 비소유 스팬 뷰(`get(key, as_view)`)
- 통합 직렬화 진입점 (`serialize()`, `serialize_string()`, `deserialize()`, `detect_format()`)
- 스키마 검증 (`deserialize_result(data, schema)`) 및 메트릭 수집

### 2. 값 시스템 (`value_types.h`, `internal/value.h`)

**16개 지원 타입 (인덱스 0–15):**

| 인덱스 | 타입 | C++ 타입 | 크기 | 코드 |
|--------|------|----------|------|------|
| 0 | `null_value` | `std::monostate` | 0바이트 | `"0"` |
| 1 | `bool_value` | `bool` | 1바이트 | `"1"` |
| 2 | `short_value` | `short` (`int16_t`) | 2바이트 | `"2"` |
| 3 | `ushort_value` | `unsigned short` (`uint16_t`) | 2바이트 | `"3"` |
| 4 | `int_value` | `int` (`int32_t`) | 4바이트 | `"4"` |
| 5 | `uint_value` | `unsigned int` (`uint32_t`) | 4바이트 | `"5"` |
| 6 | `long_value` | `long` (32비트 직렬화 정책) | 4/8바이트 | `"6"` |
| 7 | `ulong_value` | `unsigned long` (32비트 직렬화 정책) | 4/8바이트 | `"7"` |
| 8 | `llong_value` | `long long` | 8바이트 | `"8"` |
| 9 | `ullong_value` | `unsigned long long` | 8바이트 | `"9"` |
| 10 | `float_value` | `float` | 4바이트 | `"10"` |
| 11 | `double_value` | `double` | 8바이트 | `"11"` |
| 12 | `string_value` | `std::string` | 가변 | `"12"` |
| 13 | `bytes_value` | `std::vector<uint8_t>` | 가변 | `"13"` |
| 14 | `container_value` | `std::shared_ptr<value_container>` | 가변 | `"14"` |
| 15 | `array_value` | `std::vector<optimized_value>` | 가변 | `"15"` |

### 3. SIMD 프로세서 (`internal/simd_processor.h`, `simd_batch.h`)

- **ARM NEON**: Apple Silicon에서 최대 3.2x 속도 향상 (`HAS_ARM_NEON` 자동 감지)
- **x86 AVX2 / SSE4.2**: x86_64에서 타깃 속성 기반 최적화 (`HAS_AVX2`, `HAS_SSE42`)
- **Scalar**: 플랫폼 독립적 폴백

### 4. 스레드 안전 컨테이너 (`internal/thread_safe_container.h`)

- **읽기 연산**: `std::shared_lock` 및 `rcu_value<T>` 기반 락프리 스냅샷 읽기(`lockfree_container_reader`)
- **쓰기 연산**: `std::unique_lock` 배타적 동기화 쓰기

---

## 통합 아키텍처

### 에코시스템 통합 개요

`container_system`은 `common_system`(Tier 0)의 `Result<T>` 및 오류 분류 인터페이스에만 의존하며, 상위 계층 에코시스템 라이브러리(`messaging_system`, `file_trans_system`, `pacs_system`, 선택적 `database_system`)에 직렬화와 구조화된 컨테이너를 제공합니다.

#### `common_system` 통합 및 에러 코드 대역

`common_system`은 `container_system`에 음수 대역 `[-499, -400]`을 예약합니다(`0` 이상은 `Success`/`Invalid`로 분류):

- **값 연산**: `-400` ~ `-409` (`type_mismatch = -400`, `invalid_value = -401`, `key_not_found = -402`, `value_out_of_range = -403`, `key_already_exists = -404`, `empty_key = -405`)
- **검증 오류**: `-410` ~ `-419` (`schema_validation_failed = -410`, `missing_required_field = -411`, `constraint_violated = -412`, `type_constraint_violated = -413`, `max_size_exceeded = -414`)
- **직렬화 오류**: `-420` ~ `-429` (`serialization_failed = -420`, `deserialization_failed = -421`, `invalid_format = -422`, `version_mismatch = -423`, `corrupted_data = -424`, `header_parse_failed = -425`, `value_parse_failed = -426`, `encoding_error = -427`)
- **리소스 오류**: `-430` ~ `-439` (`memory_allocation_failed = -430`, `file_not_found = -431`, `file_read_error = -432`, `file_write_error = -433`, `permission_denied = -434`, `resource_exhausted = -435`, `io_error = -436`)
- **스레드 안전성 오류**: `-440` ~ `-449` (`lock_acquisition_failed = -440`, `concurrent_modification = -441`, `lock_timeout = -442`)
- **스키마 검증 (`validation_codes`)**: `-450` ~ `-459` (`missing_required = -450`, `type_mismatch = -451` 등, `<kcenon/container/schema.h>`)

---

## 메모리 관리

### RAII 및 메모리 풀링

- **스마트 포인터 기반 소유권**: `std::shared_ptr` 및 `std::unique_ptr` 기반 자동 수명 관리
- **샤드된 풀 할당자 (`internal/pool_allocator.h`)**:
  - 스레드 로컬 `pool_allocator`가 16개 프로세스 수명 `shard_pair` 풀 중 하나를 선택
  - 소형 풀(`<= 64 B`, 청크당 1024 블록) 및 중형 풀(`65-256 B`, 청크당 1024 블록)에서 O(1) 할당
  - `> 256 B` 할당은 `::operator new` 힙으로 폴백하며, 모든 블록에 `alloc_header{owner}`를 접두사로 부착해 안전한 크로스 스레드 해제를 보장
  - 자세한 구조와 다이어그램은 [MEMORY_MANAGEMENT.md](advanced/MEMORY_MANAGEMENT.md) 참조

---

## 성능 최적화

1. **컴파일 타임**: `constexpr` 타입 매핑, C++20 concepts, 인라인 핫 패스
2. **메모리**: `std::variant` 값 저장소, SSO, 16샤드 `fixed_block_pool`
3. **CPU**: 아키텍처별 자동 감지 SIMD 명령어(ARM NEON, x86 AVX2, SSE4.2)
4. **I/O 및 뷰**: `get(key, as_view)` 비소유 스팬 조회 및 지연 인덱스 빌드

---

## 직렬화 아키텍처

### 포맷 비교

| 포맷 | 특징 | 사용 사례 | 검증 |
|------|------|----------|------|
| **Binary** | `@header={{}};@data={{}};` 태그 와이어 포맷 | 네트워크, IPC, 고성능 저장소 | 깊이 제한 |
| **JSON** | 사람이 읽을 수 있는 JSON 텍스트 | REST API, 디버깅, 설정 | 스키마 선택적 |
| **XML** | 구조화된 XML 텍스트 | 레거시 상호운용 | 스키마 선택적 |
| **MessagePack** | 컴팩트 바이너리 포맷 | 다국어 RPC, 캐싱 | 깊이 제한 |

### Binary 와이어 포맷

`binary_serializer`와 `value_container::append_datas_unlocked()`는 `@header` / `@data` 태그 표현을 생성합니다:

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="./assets/diagrams/binary-wire-format-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="./assets/diagrams/binary-wire-format.svg">
  <img src="./assets/diagrams/binary-wire-format.svg" alt="container_system 커스텀 바이너리 와이어 포맷 레이아웃">
</picture>

- `message_type != "data_container"`인 경우 헤더 필드 `[1]..[4]`(`target_id`, `target_sub_id`, `source_id`, `source_sub_id`)가 포함되고, 뒤이어 `[5,<message_type>]`, `[6,<version>]`이 기록됩니다.
- 데이터 항목은 `@data={{[<name>,<type_id>,<value_text>];...}};` 형식으로 직렬화되며 `<type_id>`는 `value_types.h`의 `"0"`..`"15"`입니다.

---

## 디자인 패턴

1. **팩토리 패턴 (`variant_value_factory`, `serializer_factory`)**: 타입 안전 값 생성 및 런타임 코덱 선택
2. **빌더 패턴 (`messaging_container_builder`)**: 유창한 메시지 구성 및 최적화 힌트
3. **방문자 패턴**: 타입 안전 `std::variant` 디스패치
4. **전략 패턴 (`serializer_strategy`)**: Binary, JSON, XML, MessagePack 직렬화기 교체
5. **어댑터 패턴 (`result_integration.h`)**: `kcenon::common::Result<T>` / `VoidResult` 경계 통합

---

## 스레드 안전성 아키텍처

- **`thread_safe_container`**: 다중 읽기(`std::shared_lock`) / 단일 쓰기(`std::unique_lock`)
- **RCU + EBR (`rcu_value<T>`, `epoch_manager`)**: 대기 없는(wait-free) O(1) 스냅샷 읽기 및 3-에포크 지연 메모리 회수 (자세한 시퀀스 다이어그램은 [LOCK_FREE.md](advanced/LOCK_FREE.md) 참조)

---

## 오류 처리 전략

### 예외 + `Result<T>` 하이브리드

- **내부 연산**: 강력한 예외 안전성 보장 및 RAII 정리
- **공개 `Result<T>` API**: 예외를 던지지 않고 `[-499, -400]` 대역 코드로 오류 전파

```cpp
namespace kcenon::container::error_codes {
    constexpr int type_mismatch = -400;             // 값 연산 (-400..-409)
    constexpr int schema_validation_failed = -410;  // 검증 (-410..-419)
    constexpr int serialization_failed = -420;      // 직렬화 (-420..-429)
    constexpr int memory_allocation_failed = -430;  // 리소스 (-430..-439)
    constexpr int lock_acquisition_failed = -440;   // 스레드 안전성 (-440..-449)
}
// 스키마 필드 검증 코드는 schema.h의 validation_codes (-450..-459) 사용
```

---

## Long/ULong 타입 정책 및 크로스 언어 호환성

플랫폼 간 `long` 크기 차이(Unix LP64 8바이트 vs Windows LLP64 4바이트)로 인한 직렬화 불일치를 방지하기 위해, `long_value`(6)와 `ulong_value`(7)는 모든 플랫폼에서 **32비트 범위**를 강제합니다. 64비트 정수가 필요한 경우 `llong_value`(8) 및 `ullong_value`(9)를 사용해야 합니다.

| 타입 ID | 이름 | 직렬화 범위 | 와이어 크기 |
|---------|------|-------------|-------------|
| 6 | `long_value` | `[-2^31, 2^31 - 1]` | 4바이트 LE |
| 7 | `ulong_value` | `[0, 2^32 - 1]` | 4바이트 LE |
| 8 | `llong_value` | `[-2^63, 2^63 - 1]` | 8바이트 LE |
| 9 | `ullong_value` | `[0, 2^64 - 1]` | 8바이트 LE |

자세한 계약 및 테스트는 [value_types.h](../include/kcenon/container/value_types.h), [error_codes.h](../include/kcenon/container/error_codes.h), [test_long_range_checking.cpp](../tests/test_long_range_checking.cpp)를 참조하세요.

---

## 에코시스템 의존성

`container_system`은 14개 저장소 kcenon 에코시스템의 **Tier 1**에서 데이터 직렬화 계층을 담당합니다.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="./assets/diagrams/ecosystem-self-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="./assets/diagrams/ecosystem-self.svg">
  <img src="./assets/diagrams/ecosystem-self.svg" alt="container_system을 강조한 kcenon 14개 저장소 에코시스템 토폴로지">
</picture>

> **에코시스템 참조**:
> [common_system](https://github.com/kcenon/common_system) — Tier 0: `Result<T>` 오류 처리 (유일한 필수 의존성)
> [database_system](https://github.com/kcenon/database_system) — Tier 3: 데이터베이스 레코드 직렬화 (선택 통합)
> [messaging_system](https://github.com/kcenon/messaging_system) — Tier 5: 구조화된 메시지 페이로드 (소비자)
> [file_trans_system](https://github.com/kcenon/file_trans_system) — Tier 5: 청크 전송 페이로드 (소비자)
> [pacs_system](https://github.com/kcenon/pacs_system) — Tier 5: DICOM 데이터 직렬화 (소비자)

---

## 결론

Container System 아키텍처는 **고성능**(SIMD, 비소유 뷰, 샤드 메모리 풀), **타입 안전성**(컴파일 타임 concepts, `std::variant`), **확장성**(팩토리/방문자/전략 패턴), **신뢰성**(RAII, RCU/EBR, `Result<T>` 오류 모델)을 기반으로 생태계 전체의 데이터 직렬화 기반을 제공합니다.

---

**유지 관리자:** kcenon@naver.com
**라이선스:** Apache-2.0 WITH LLVM-exception
**버전:** 1.0.0
**최종 업데이트:** 2026-12-20
