// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021-2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

#pragma once

/**
 * @file internal/pool_allocator.h
 * @brief Thread-local memory pool allocator for value_container
 *
 * Provides pool-based allocation for small objects to reduce malloc overhead
 * and improve cache locality. Uses thread-local pools for lock-free fast path.
 *
 * Size classes:
 * - Small pool: <= 64 bytes
 * - Medium pool: <= 256 bytes
 * - Large: Direct heap allocation (bypasses pool)
 */

#include "memory_pool.h"

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <new>
#include <type_traits>
#include <utility>

namespace kcenon::container::internal {

/**
 * @brief Size class thresholds for pool allocation
 */
struct pool_size_class {
    static constexpr std::size_t small_threshold = 64;    // <= 64 bytes
    static constexpr std::size_t medium_threshold = 256;  // <= 256 bytes
    static constexpr std::size_t blocks_per_chunk = 1024;
    static constexpr std::size_t num_shards = 16;         // Process-lifetime shards
};

/**
 * @brief Extended pool statistics with hit/miss tracking
 */
struct pool_allocator_stats {
    std::size_t pool_hits{0};           // Allocations satisfied from pool
    std::size_t pool_misses{0};         // Allocations that went to heap
    std::size_t small_pool_allocs{0};   // Small pool allocations
    std::size_t medium_pool_allocs{0};  // Medium pool allocations
    std::size_t deallocations{0};       // Total deallocations

    double hit_rate() const noexcept {
        auto total = pool_hits + pool_misses;
        return total > 0 ? static_cast<double>(pool_hits) / total : 0.0;
    }
};

/**
 * @brief Thread-local pool manager for value_container allocations
 *
 * Manages two size-class pools (small and medium) backed by process-lifetime
 * sharded pools. Every allocation is prefixed with an aligned alloc_header
 * recording its owning pool (or nullptr for heap allocations), which guarantees:
 * - Safe cross-thread deallocation (even after the allocating thread exits)
 * - No leaks when pool allocation falls back to heap
 * - max_align_t alignment for all returned pointers
 */
class alignas(64) pool_allocator {
    struct alignas(std::max_align_t) alloc_header {
        fixed_block_pool* owner;
    };

    struct alignas(64) shard_pair {
        fixed_block_pool small_pool;
        fixed_block_pool medium_pool;

        shard_pair()
            : small_pool(sizeof(alloc_header) + pool_size_class::small_threshold,
                         pool_size_class::blocks_per_chunk)
            , medium_pool(sizeof(alloc_header) + pool_size_class::medium_threshold,
                          pool_size_class::blocks_per_chunk)
        {}
    };

    static shard_pair& acquire_shard() noexcept {
        // Process-lifetime shard table prevents UAF if an allocating thread
        // exits before another thread deallocates memory it allocated.
        static auto* shards = new std::array<shard_pair, pool_size_class::num_shards>();
        static std::atomic<std::size_t> next_shard{0};
        const std::size_t idx =
            next_shard.fetch_add(1, std::memory_order_relaxed) % pool_size_class::num_shards;
        return (*shards)[idx];
    }

public:
    /**
     * @brief Get the singleton instance
     * @return Reference to thread-local pool allocator
     */
    static pool_allocator& instance() noexcept {
        thread_local pool_allocator allocator;
        return allocator;
    }

    /**
     * @brief Allocate memory from the appropriate pool
     * @param size Number of bytes to allocate
     * @return Pointer to allocated memory, or nullptr on failure
     */
    void* allocate(std::size_t size) noexcept {
        if (size == 0 || size > std::numeric_limits<std::size_t>::max() - sizeof(alloc_header)) {
            return nullptr;
        }

#if CONTAINER_USE_MEMORY_POOL
        try {
            if (size <= pool_size_class::small_threshold) {
                void* raw = shard_.small_pool.allocate();
                auto* header = new (raw) alloc_header{&shard_.small_pool};
                stats_.pool_hits++;
                stats_.small_pool_allocs++;
                return reinterpret_cast<std::uint8_t*>(header) + sizeof(alloc_header);
            } else if (size <= pool_size_class::medium_threshold) {
                void* raw = shard_.medium_pool.allocate();
                auto* header = new (raw) alloc_header{&shard_.medium_pool};
                stats_.pool_hits++;
                stats_.medium_pool_allocs++;
                return reinterpret_cast<std::uint8_t*>(header) + sizeof(alloc_header);
            }
        } catch (...) {
            // Pool allocation failed, fall through to heap
        }
#endif
        // Large allocation or pool disabled/fallback: use heap with null owner
        void* raw = ::operator new(sizeof(alloc_header) + size, std::nothrow);
        if (!raw) {
            return nullptr;
        }
        auto* header = new (raw) alloc_header{nullptr};
        stats_.pool_misses++;
        return reinterpret_cast<std::uint8_t*>(header) + sizeof(alloc_header);
    }

    /**
     * @brief Deallocate memory to the owning pool or heap
     * @param ptr Pointer to deallocate
     * @param size Size of the allocation (unused; ownership tracked in header)
     */
    void deallocate(void* ptr, std::size_t /*size*/) noexcept {
        if (!ptr) {
            return;
        }

        stats_.deallocations++;

        auto* raw = reinterpret_cast<std::uint8_t*>(ptr) - sizeof(alloc_header);
        auto* header = reinterpret_cast<alloc_header*>(raw);
        fixed_block_pool* owner = header->owner;

        if (owner != nullptr) {
            owner->deallocate(raw);
            return;
        }

        ::operator delete(raw);
    }

    /**
     * @brief Get allocation statistics
     * @return Current statistics
     */
    pool_allocator_stats get_stats() const noexcept {
        return stats_;
    }

    /**
     * @brief Get statistics from the small pool
     * @return Small pool statistics
     */
    fixed_block_pool::statistics get_small_pool_stats() const {
        return shard_.small_pool.get_statistics();
    }

    /**
     * @brief Get statistics from the medium pool
     * @return Medium pool statistics
     */
    fixed_block_pool::statistics get_medium_pool_stats() const {
        return shard_.medium_pool.get_statistics();
    }

    /**
     * @brief Reset statistics (for benchmarking)
     */
    void reset_stats() noexcept {
        stats_ = pool_allocator_stats{};
    }

private:
    pool_allocator()
        : shard_(acquire_shard())
    {}

    // Non-copyable, non-movable
    pool_allocator(const pool_allocator&) = delete;
    pool_allocator& operator=(const pool_allocator&) = delete;
    pool_allocator(pool_allocator&&) = delete;
    pool_allocator& operator=(pool_allocator&&) = delete;

    shard_pair& shard_;
    pool_allocator_stats stats_;
};

/**
 * @brief Allocate and construct an object using pool allocation
 * @tparam T Type to construct
 * @tparam Args Constructor argument types
 * @param args Constructor arguments
 * @return Pointer to constructed object, or nullptr on failure
 */
template<typename T, typename... Args>
T* pool_allocate(Args&&... args) noexcept {
    static_assert(std::is_nothrow_destructible_v<T>,
                  "pool_allocate requires nothrow destructible types");

    void* ptr = pool_allocator::instance().allocate(sizeof(T));
    if (!ptr) {
        return nullptr;
    }

    try {
        return new (ptr) T(std::forward<Args>(args)...);
    } catch (...) {
        pool_allocator::instance().deallocate(ptr, sizeof(T));
        return nullptr;
    }
}

/**
 * @brief Destroy and deallocate an object allocated with pool_allocate
 * @tparam T Type of object
 * @param ptr Pointer to object
 */
template<typename T>
void pool_deallocate(T* ptr) noexcept {
    if (!ptr) {
        return;
    }

    ptr->~T();
    pool_allocator::instance().deallocate(ptr, sizeof(T));
}

/**
 * @brief Check if a type is suitable for pool allocation
 * @tparam T Type to check
 * @return true if type fits in pool (size <= medium_threshold)
 */
template<typename T>
constexpr bool is_pool_allocatable() noexcept {
    return sizeof(T) <= pool_size_class::medium_threshold;
}

/**
 * @brief Get the size class for a given size
 * @param size Size in bytes
 * @return 0 for small, 1 for medium, 2 for large
 */
inline constexpr int get_size_class(std::size_t size) noexcept {
    if (size <= pool_size_class::small_threshold) {
        return 0;
    } else if (size <= pool_size_class::medium_threshold) {
        return 1;
    }
    return 2;
}

} // namespace kcenon::container::internal
