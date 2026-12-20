---
doc_id: "CNT-PERF-006"
doc_title: "Container System - Performance Baseline Metrics"
doc_version: "1.0.0"
doc_date: "2026-04-04"
doc_status: "Released"
project: "container_system"
category: "PERF"
---

# Container System - Performance Baseline Metrics

> **SSOT**: This document is the single source of truth for **Container System - Performance Baseline Metrics**.

**Language**: **English** | [한국어](BASELINE.kr.md)

> **📊 Developer Note**: This file contains both historical baseline documentation
> and the latest CI benchmark results. CI automatically updates the "Latest CI Results"
> section at the end of this file.

**Version**: 1.0.0
**Date**: 2026-12-20
**Phase**: Phase 0 - Foundation
**Status**: Baseline Established
**RAII Score**: 20/20 (Perfect - A+)

---

## System Information

### Hardware Configuration
- **CPU**: Apple M1 (ARM64)
- **Cores**: 8 (4 performance + 4 efficiency)
- **RAM**: 8 GB
- **Storage**: SSD

### Software Configuration
- **OS**: macOS 26.1
- **Compiler**: Apple Clang 17.0.0.17000319
- **Build Type**: Release (-O3)
- **C++ Standard**: C++20
- **SIMD**: ARM NEON auto-detected (`HAS_ARM_NEON`)

### Build Configuration
```cmake
CMAKE_BUILD_TYPE=Release
CMAKE_CXX_FLAGS="-O3 -DNDEBUG -std=c++20 -march=native"
```
> SIMD instructions (ARM NEON / x86 AVX2 / SSE4.2) are auto-detected by `apply_container_simd_definitions()` in `cmake/compile_options.cmake` without a separate CMake toggle.

---

## Performance Metrics

### Container Operations

#### Creation & Serialization
- **Container Creation**: 2,000,000 containers/second
- **Binary Serialization**: 1,800,000 ops/second
- **JSON Serialization**: 950,000 ops/second
- **XML Serialization**: 720,000 ops/second

#### Value Operations
- **variant_value Creation**: 3,500,000 ops/second
- **variant_value Copy**: 2,800,000 ops/second
- **variant_value Move**: 4,200,000 ops/second (zero-copy)
- **Type Conversion**: 1,200,000 ops/second

### Memory Performance
- **Baseline Memory**: 1.5 MB (empty container)
- **1K Values**: 3.2 MB
- **10K Values**: 18 MB
- **100K Values**: 165 MB

---

## Benchmark Results

### Serialization Format Comparison

| Format | Serialize (ops/s) | Deserialize (ops/s) | Size Efficiency |
|--------|-------------------|---------------------|-----------------|
| Binary | 1,800,000 | 2,100,000 | 100% (baseline) |
| JSON | 950,000 | 1,100,000 | 180% (human readable) |
| XML | 720,000 | 650,000 | 220% (verbose) |
| MessagePack | 1,600,000 | 1,850,000 | 95% (compact) |

### Value Type Performance

| Type | Create (ops/s) | Access (ops/s) | Convert (ops/s) |
|------|----------------|----------------|-----------------|
| int64_t | 4,500,000 | 5,200,000 | 3,800,000 |
| double | 4,200,000 | 5,000,000 | 3,500,000 |
| string | 2,800,000 | 3,500,000 | 1,200,000 |
| bytes | 2,500,000 | 3,200,000 | 900,000 |
| container | 2,000,000 | 2,400,000 | N/A |

### SIMD Optimization Impact

| Operation | Scalar | NEON | Speedup |
|-----------|--------|------|---------|
| Bulk Copy | 1.2 GB/s | 3.8 GB/s | 3.2x |
| Type Conversion | 800K ops/s | 2.4M ops/s | 3.0x |
| Serialization | 600 MB/s | 1.5 GB/s | 2.5x |

---

## Scalability Analysis

### Container Size Impact

| Container Size | Creation (ops/s) | Serialization (ops/s) | Memory (MB) |
|----------------|------------------|-----------------------|-------------|
| 10 values | 3,500,000 | 2,800,000 | 2.1 |
| 100 values | 2,000,000 | 1,800,000 | 3.5 |
| 1000 values | 450,000 | 420,000 | 18 |
| 10000 values | 52,000 | 48,000 | 165 |

### Thread Scaling

| Threads | Throughput | Efficiency | Notes |
|---------|------------|------------|-------|
| 1 | 2.0M cont/s | 100% | Baseline |
| 2 | 3.8M cont/s | 95% | Excellent |
| 4 | 7.2M cont/s | 90% | Good |
| 8 | 12.5M cont/s | 78% | Contention |

---

## Comparative Analysis

### vs. Previous Version
| Metric | Previous | Current | Change |
|--------|----------|---------|--------|
| Creation | 1.7M/s | 2.0M/s | +18% |
| Serialization | 1.5M/s | 1.8M/s | +20% |
| Memory | 2.0 MB | 1.5 MB | -25% |
| RAII Score | 18/20 | **20/20** | Perfect |

### vs. Industry Standards
| Library | Throughput | Memory | Type Safety | Notes |
|---------|------------|--------|-------------|-------|
| **container_system** | **2.0M/s** | **1.5 MB** | **Compile-time** | This system |
| std::variant | 1.5M/s | 1.2 MB | Compile-time | Standard library |
| Boost.Any | 800K/s | 3.0 MB | Runtime | Type erasure |
| JSON libraries | 500K/s | 5.0 MB | Runtime | Generic |

---

## Performance Characteristics

### Strengths
- ✅ **Perfect RAII score**: 20/20 (model for all systems)
- ✅ **High throughput**: 2M containers/second
- ✅ **Low memory**: 1.5 MB baseline
- ✅ **SIMD optimized**: 3x speedup with ARM NEON
- ✅ **Zero-copy moves**: 4.2M moves/second
- ✅ **Type-safe**: Compile-time validation

### Optimizations Applied
- Move semantics for zero-copy operations
- SIMD acceleration for bulk operations
- Memory pool for frequent allocations
- Cache-friendly data layouts
- Perfect RAII for automatic cleanup

### Known Limitations
- Large containers (10K+ values) show reduced throughput
- String operations 30% slower than numeric types
- XML serialization performance (3x slower than binary)

---

## Testing Methodology

### Benchmark Environment
- **Isolation**: Single-user system
- **Warm-up**: 10,000 operations
- **Iterations**: 1,000,000 operations per test
- **Samples**: 10 runs, median reported
- **Variance**: <1.5% across runs

### Workload Types
1. **Small Containers**: 10 values, realistic use
2. **Medium Containers**: 100 values, typical apps
3. **Large Containers**: 1000+ values, stress test
4. **Mixed Types**: All 16 value types

---

## Baseline Validation

### Phase 0 Requirements
- [x] Benchmark infrastructure ✅
- [x] Repeatable measurements ✅
- [x] System information documented ✅
- [x] Performance metrics baselined ✅
- [x] Perfect RAII score ✅

### Acceptance Criteria
- [x] Throughput > 1.5M/s ✅ (2.0M)
- [x] Memory < 3 MB ✅ (1.5 MB)
- [x] SIMD acceleration ✅ (3x)
- [x] Zero-copy operations ✅ (4.2M moves/s)
- [x] RAII score A+ ✅ (20/20)

---

## Regression Detection

### Thresholds for Alerts
- **Throughput**: >5% decrease from 2.0M/s
- **Memory**: >10% increase from 1.5 MB
- **SIMD Efficiency**: <2.5x speedup
- **Move Performance**: >10% decrease from 4.2M/s

### Monitoring
- CI benchmarks on every PR
- Performance gates for merges
- RAII score tracking

---

## Phase 2 RAII Achievement

### Perfect Score Breakdown
- **Smart Pointer Usage**: 5/5 (100%)
- **RAII Wrapper Classes**: 5/5 (custom RAII wrappers)
- **Exception Safety**: 4/4 (strong guarantees)
- **Move Semantics**: 3/3 (optimized)
- **Resource Leak Prevention**: 3/3 (automatic cleanup)

**Total**: 20/20 (Perfect A+)

This system serves as the model for RAII implementation across all other systems.

---

**Document Status**: Phase 0 Complete
**Baseline Established**: 2025-10-09
**Next Review**: After Phase 3 completion
**Maintainer**: kcenon

---

## Latest CI Results

<!-- AUTO-GENERATED: DO NOT EDIT MANUALLY -->
<!-- This section summarizes the latest archived CI benchmark JSON (benchmarks/baselines/baseline_20261004_124903.json). -->

### CI Benchmark Snapshot (Debug Runner Baseline)

**Last Updated**: 2026-10-04 12:41:35 UTC
**Source**: [baseline_20261004_124903.json](../../benchmarks/baselines/baseline_20261004_124903.json)
**Host**: `runnervm8df0l` (4 CPUs @ 3244 MHz, `library_build_type`: `debug`, 5 repetitions, 101 aggregate medians)

| Benchmark (Median) | Real Time | CPU Time |
|--------------------|-----------|----------|
| `BM_Container_Create_median` | 33.4 ns | 33.4 ns |
| `BM_Container_AddValue_median` | 47.4 ns | 47.4 ns |
| `BM_Container_GetValue_median` | 27.1 ns | 27.1 ns |
| `BM_Serialize_Small_median` | 890.5 ns | 890.4 ns |
| `BM_Deserialize_median` | 228.0 us | 228.0 us |
| `BM_Value_CreateNumeric_median` | 10.6 ns | 10.6 ns |
| `BM_Value_CreateString_median` | 17.4 ns | 17.4 ns |

<!-- END AUTO-GENERATED -->
