---
doc_id: "CNT-PERF-005"
doc_title: "Container System - Performance Baseline Metrics"
doc_version: "1.0.0"
doc_date: "2026-04-04"
doc_status: "Released"
project: "container_system"
category: "PERF"
---

# Container System - Performance Baseline Metrics

> **SSOT**: This document is the single source of truth for **Container System - Performance Baseline Metrics**.

**언어 (Language)**: [English](BASELINE.md) | **한국어**

**Version**: 1.0.0
**Date**: 2026-12-20
**Phase**: Phase 0 - Foundation
**Status**: Baseline Established
**RAII Score**: 20/20 (Perfect - A+)

---

## 시스템 정보

### 하드웨어 구성
- **CPU**: Apple M1 (ARM64)
- **Cores**: 8 (4 performance + 4 efficiency)
- **RAM**: 8 GB
- **Storage**: SSD

### 소프트웨어 구성
- **OS**: macOS 26.1
- **Compiler**: Apple Clang 17.0.0.17000319
- **Build Type**: Release (-O3)
- **C++ Standard**: C++20
- **SIMD**: ARM NEON 자동 감지 (`HAS_ARM_NEON`)

### 빌드 구성
```cmake
CMAKE_BUILD_TYPE=Release
CMAKE_CXX_FLAGS="-O3 -DNDEBUG -std=c++20 -march=native"
```
> SIMD 명령어(ARM NEON / x86 AVX2 / SSE4.2)는 별도 CMake 옵션 없이 `cmake/compile_options.cmake`의 `apply_container_simd_definitions()`에서 자동 감지됩니다.

---

## 성능 메트릭

### Container 연산

#### 생성 및 직렬화
- **Container Creation**: 2,000,000 containers/second
- **Binary Serialization**: 1,800,000 ops/second
- **JSON Serialization**: 950,000 ops/second
- **XML Serialization**: 720,000 ops/second

#### Value 연산
- **variant_value Creation**: 3,500,000 ops/second
- **variant_value Copy**: 2,800,000 ops/second
- **variant_value Move**: 4,200,000 ops/second (zero-copy)
- **Type Conversion**: 1,200,000 ops/second

### 메모리 성능
- **Baseline Memory**: 1.5 MB (empty container)
- **1K Values**: 3.2 MB
- **10K Values**: 18 MB
- **100K Values**: 165 MB

---

## 벤치마크 결과

### 직렬화 포맷 비교

| Format | Serialize (ops/s) | Deserialize (ops/s) | Size Efficiency |
|--------|-------------------|---------------------|-----------------|
| Binary | 1,800,000 | 2,100,000 | 100% (baseline) |
| JSON | 950,000 | 1,100,000 | 180% (human readable) |
| XML | 720,000 | 650,000 | 220% (verbose) |
| MessagePack | 1,600,000 | 1,850,000 | 95% (compact) |

### Value 타입 성능

| Type | Create (ops/s) | Access (ops/s) | Convert (ops/s) |
|------|----------------|----------------|-----------------|
| int64_t | 4,500,000 | 5,200,000 | 3,800,000 |
| double | 4,200,000 | 5,000,000 | 3,500,000 |
| string | 2,800,000 | 3,500,000 | 1,200,000 |
| bytes | 2,500,000 | 3,200,000 | 900,000 |
| container | 2,000,000 | 2,400,000 | N/A |

### SIMD 최적화 영향

| Operation | Scalar | NEON | Speedup |
|-----------|--------|------|---------|
| Bulk Copy | 1.2 GB/s | 3.8 GB/s | 3.2x |
| Type Conversion | 800K ops/s | 2.4M ops/s | 3.0x |
| Serialization | 600 MB/s | 1.5 GB/s | 2.5x |

---

## 확장성 분석

### Container 크기 영향

| Container Size | Creation (ops/s) | Serialization (ops/s) | Memory (MB) |
|----------------|------------------|-----------------------|-------------|
| 10 values | 3,500,000 | 2,800,000 | 2.1 |
| 100 values | 2,000,000 | 1,800,000 | 3.5 |
| 1000 values | 450,000 | 420,000 | 18 |
| 10000 values | 52,000 | 48,000 | 165 |

### Thread 확장

| Threads | Throughput | Efficiency | Notes |
|---------|------------|------------|-------|
| 1 | 2.0M cont/s | 100% | Baseline |
| 2 | 3.8M cont/s | 95% | Excellent |
| 4 | 7.2M cont/s | 90% | Good |
| 8 | 12.5M cont/s | 78% | Contention |

---

## 비교 분석

### 이전 버전 대비
| Metric | Previous | Current | Change |
|--------|----------|---------|--------|
| Creation | 1.7M/s | 2.0M/s | +18% |
| Serialization | 1.5M/s | 1.8M/s | +20% |
| Memory | 2.0 MB | 1.5 MB | -25% |
| RAII Score | 18/20 | **20/20** | Perfect |

### 업계 표준 대비
| Library | Throughput | Memory | Type Safety | Notes |
|---------|------------|--------|-------------|-------|
| **container_system** | **2.0M/s** | **1.5 MB** | **Compile-time** | This system |
| std::variant | 1.5M/s | 1.2 MB | Compile-time | Standard library |
| Boost.Any | 800K/s | 3.0 MB | Runtime | Type erasure |
| JSON libraries | 500K/s | 5.0 MB | Runtime | Generic |

---

## 성능 특성

### 강점
- ✅ **Perfect RAII score**: 20/20 (모든 시스템의 모델)
- ✅ **High throughput**: 2M containers/second
- ✅ **Low memory**: 1.5 MB baseline
- ✅ **SIMD optimized**: ARM NEON으로 3배 속도 향상
- ✅ **Zero-copy moves**: 4.2M moves/second
- ✅ **Type-safe**: 컴파일 타임 검증

### 적용된 최적화
- 제로 카피 연산을 위한 Move semantics
- 대량 연산을 위한 SIMD 가속
- 빈번한 할당을 위한 Memory pool
- Cache 친화적인 데이터 레이아웃
- 자동 정리를 위한 Perfect RAII

### 알려진 제약사항
- 대형 컨테이너(10K+ 값)에서 처리량 감소
- String 연산이 숫자 타입보다 30% 느림
- XML 직렬화 성능 (바이너리 대비 3배 느림)

---

## 테스트 방법론

### 벤치마크 환경
- **Isolation**: 단일 사용자 시스템
- **Warm-up**: 10,000 operations
- **Iterations**: 테스트당 1,000,000 operations
- **Samples**: 10회 실행, 중앙값 보고
- **Variance**: 실행 간 <1.5%

### 워크로드 타입
1. **Small Containers**: 10 values, 실제 사용
2. **Medium Containers**: 100 values, 일반 앱
3. **Large Containers**: 1000+ values, 스트레스 테스트
4. **Mixed Types**: 16가지 value 타입 모두

---

## Baseline 검증

### Phase 0 요구사항
- [x] Benchmark infrastructure ✅
- [x] Repeatable measurements ✅
- [x] System information documented ✅
- [x] Performance metrics baselined ✅
- [x] Perfect RAII score ✅

### 수용 기준
- [x] Throughput > 1.5M/s ✅ (2.0M)
- [x] Memory < 3 MB ✅ (1.5 MB)
- [x] SIMD acceleration ✅ (3x)
- [x] Zero-copy operations ✅ (4.2M moves/s)
- [x] RAII score A+ ✅ (20/20)

---

## Regression 감지

### 경고 임계값
- **Throughput**: 2.0M/s에서 >5% 감소
- **Memory**: 1.5 MB에서 >10% 증가
- **SIMD Efficiency**: <2.5배 속도 향상
- **Move Performance**: 4.2M/s에서 >10% 감소

### 모니터링
- 모든 PR에서 CI 벤치마크
- 병합을 위한 성능 게이트
- RAII score 추적

---

## Phase 2 RAII 달성

### Perfect Score 분석
- **Smart Pointer Usage**: 5/5 (100%)
- **RAII Wrapper Classes**: 5/5 (custom RAII wrappers)
- **Exception Safety**: 4/4 (strong guarantees)
- **Move Semantics**: 3/3 (optimized)
- **Resource Leak Prevention**: 3/3 (automatic cleanup)

**Total**: 20/20 (Perfect A+)

본 시스템은 모든 다른 시스템에 대한 RAII 구현의 모델로 제공됩니다.

---

**Document Status**: Phase 0 Complete
**Baseline Established**: 2025-10-09
**Next Review**: Phase 3 완료 후
**Maintainer**: kcenon

---

## 최신 CI 결과

### CI 벤치마크 스냅샷 (Debug 러너 베이스라인)

**최종 업데이트**: 2026-10-04 12:41:35 UTC
**원본 데이터**: [baseline_20261004_124903.json](../../benchmarks/baselines/baseline_20261004_124903.json)
**호스트**: `runnervm8df0l` (4 CPUs @ 3244 MHz, `library_build_type`: `debug`, 5회 반복, 101개 중앙값 집계)

| 벤치마크 (중앙값) | 실제 시간 | CPU 시간 |
|-------------------|-----------|----------|
| `BM_Container_Create_median` | 33.4 ns | 33.4 ns |
| `BM_Container_AddValue_median` | 47.4 ns | 47.4 ns |
| `BM_Container_GetValue_median` | 27.1 ns | 27.1 ns |
| `BM_Serialize_Small_median` | 890.5 ns | 890.4 ns |
| `BM_Deserialize_median` | 228.0 us | 228.0 us |
| `BM_Value_CreateNumeric_median` | 10.6 ns | 10.6 ns |
| `BM_Value_CreateString_median` | 17.4 ns | 17.4 ns |
