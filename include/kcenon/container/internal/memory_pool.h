// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021-2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

#pragma once

/*
 * Simple fixed-block memory pool (prototype)
 * Not wired into container_system by default; intended for experimentation.
 */

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>
#include <mutex>
#include <memory>
#include <stdexcept>

namespace kcenon::container::internal {

class fixed_block_pool {
public:
    explicit fixed_block_pool(std::size_t block_size,
                              std::size_t blocks_per_chunk = 1024)
        : block_size_(block_size < sizeof(void*) ? sizeof(void*) : block_size)
        , blocks_per_chunk_(blocks_per_chunk) {}

    ~fixed_block_pool() = default;

    void* allocate() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!free_list_) {
            try {
                allocate_chunk_unlocked();
            } catch (const std::bad_alloc&) {
                // Chunk allocation failed, propagate the exception
                throw;
            }
            // Verify that allocate_chunk_unlocked() actually created free blocks
            if (!free_list_) {
                throw std::runtime_error("Memory pool chunk allocation failed to create free list");
            }
        }
        void* p = free_list_;
        free_list_ = *reinterpret_cast<void**>(free_list_);
        ++allocated_count_;
        return p;
    }

    bool deallocate(void* p) {
        if (!p) return false;
        std::lock_guard<std::mutex> lock(mutex_);

        // Validate pointer belongs to one of our pool chunks in O(log chunks).
        // Binary search sorted chunk bounds to prevent free-list corruption
        // from invalid deallocations without scanning all chunks.
        if (sorted_bounds_.empty()) {
            return false;
        }
        auto* ptr = reinterpret_cast<std::uint8_t*>(p);
        if (ptr < sorted_bounds_.front().start || ptr >= sorted_bounds_.back().end) {
            return false;
        }

        auto it = std::upper_bound(
            sorted_bounds_.begin(), sorted_bounds_.end(), ptr,
            [](const std::uint8_t* target, const chunk_bound& bound) {
                return target < bound.start;
            });
        if (it == sorted_bounds_.begin()) {
            return false;
        }
        --it;
        if (ptr >= it->end) {
            return false;
        }
        if ((static_cast<std::size_t>(ptr - it->start) % block_size_) != 0) {
            return false;
        }

        *reinterpret_cast<void**>(p) = free_list_;
        free_list_ = p;
        --allocated_count_;
        return true;
    }

    std::size_t block_size() const noexcept { return block_size_; }

    /**
     * @brief Statistics for monitoring memory pool usage
     */
    struct statistics {
        std::size_t total_chunks;       // Number of chunks allocated
        std::size_t allocated_blocks;   // Number of blocks currently in use
        std::size_t total_capacity;     // Total number of blocks across all chunks
        std::size_t free_blocks;        // Number of blocks in free list

        // Calculated metrics
        double utilization_ratio() const {
            return total_capacity > 0
                ? static_cast<double>(allocated_blocks) / total_capacity
                : 0.0;
        }

        std::size_t memory_bytes() const {
            // This would need block_size, which we don't have in this struct
            // For now, just return 0; caller can calculate if needed
            return 0;
        }
    };

    /**
     * @brief Get current pool statistics
     * @note This method is thread-safe but may impact performance if called frequently
     */
    statistics get_statistics() const {
        std::lock_guard<std::mutex> lock(mutex_);

        // Count free blocks in the free list
        std::size_t free_count = 0;
        void* current = free_list_;
        while (current) {
            ++free_count;
            current = *reinterpret_cast<void**>(current);
        }

        std::size_t total_capacity = chunks_.size() * blocks_per_chunk_;

        return statistics{
            chunks_.size(),
            allocated_count_,
            total_capacity,
            free_count
        };
    }

private:
    struct chunk_bound {
        std::uint8_t* start;
        std::uint8_t* end;
    };

    void allocate_chunk_unlocked() {
        const std::size_t chunk_bytes = block_size_ * blocks_per_chunk_;
        std::unique_ptr<std::uint8_t[]> chunk(new std::uint8_t[chunk_bytes]);
        std::uint8_t* base = chunk.get();
        std::uint8_t* end = base + chunk_bytes;

        auto bound_pos = std::upper_bound(
            sorted_bounds_.begin(), sorted_bounds_.end(), base,
            [](const std::uint8_t* addr, const chunk_bound& bound) {
                return addr < bound.start;
            });
        sorted_bounds_.insert(bound_pos, chunk_bound{base, end});
        chunks_.push_back(std::move(chunk));

        // Build free list
        for (std::size_t i = 0; i < blocks_per_chunk_; ++i) {
            void* p = base + i * block_size_;
            *reinterpret_cast<void**>(p) = free_list_;
            free_list_ = p;
        }
    }

private:
    std::size_t block_size_;
    std::size_t blocks_per_chunk_;
    std::vector<std::unique_ptr<std::uint8_t[]>> chunks_;
    std::vector<chunk_bound> sorted_bounds_;
    void* free_list_{nullptr};
    mutable std::mutex mutex_;  // Mutable to allow locking in const methods
    std::size_t allocated_count_{0};  // Track number of currently allocated blocks
};

} // namespace kcenon::container::internal

