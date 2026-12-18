// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2025, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

/**
 * @file internal/async/thread_pool_executor.h
 * @brief Thread pool executor integration for async operations
 *
 * Provides integration between container_system async operations and
 * common_system's thread pool executor interface.
 *
 * @code
 * // Example usage with custom executor:
 * auto executor = get_custom_executor();
 * async_container cont(container);
 * cont.set_executor(executor);
 *
 * auto result = co_await cont.serialize_async();
 * @endcode
 *
 * @see kcenon::container::async::executor_awaitable
 * @see kcenon::common::interfaces::IExecutor
 */

#pragma once

#include "task.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <coroutine>
#include <exception>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <queue>
#include <thread>
#include <type_traits>
#include <vector>

#ifdef KCENON_HAS_COMMON_SYSTEM
#include <kcenon/common/interfaces/executor_interface.h>
#include <kcenon/common/interfaces/thread_pool_interface.h>
#endif

namespace kcenon::container::async
{
    /**
     * @brief Executor type for async operations
     *
     * When common_system is available, uses IExecutor interface.
     * Otherwise, falls back to simple std::thread-based execution.
     */
#ifdef KCENON_HAS_COMMON_SYSTEM
    using executor_ptr = std::shared_ptr<kcenon::common::interfaces::IExecutor>;
#else
    using executor_ptr = std::nullptr_t;
#endif

    namespace detail
    {
        /**
         * @brief Shared state for executor-based async operations
         *
         * This state is shared between the awaitable and the executor
         * using shared_ptr, ensuring thread-safe access.
         */
        template<typename T>
        struct executor_state
        {
            std::function<T()> work_;
            std::optional<T> result_;
            std::exception_ptr exception_;
            std::atomic<bool> ready_{false};
            std::coroutine_handle<> continuation_;

            explicit executor_state(std::function<T()> work)
                : work_(std::move(work)) {}

            executor_state(const executor_state&) = delete;
            executor_state& operator=(const executor_state&) = delete;
            executor_state(executor_state&&) = delete;
            executor_state& operator=(executor_state&&) = delete;
        };

        /**
         * @brief Awaitable that runs work using an executor or fallback thread
         *
         * When an executor is provided, submits work to the executor.
         * Otherwise, falls back to std::thread-based execution.
         */
        template<typename T>
        struct executor_awaitable
        {
            std::shared_ptr<executor_state<T>> state_;
            executor_ptr executor_;

            executor_awaitable(std::function<T()> work, executor_ptr executor)
                : state_(std::make_shared<executor_state<T>>(std::move(work)))
                , executor_(std::move(executor))
            {
            }

            executor_awaitable(executor_awaitable&&) noexcept = default;
            executor_awaitable& operator=(executor_awaitable&&) noexcept = default;

            executor_awaitable(const executor_awaitable&) = delete;
            executor_awaitable& operator=(const executor_awaitable&) = delete;

            [[nodiscard]] bool await_ready() const noexcept
            {
                return false;
            }

            void await_suspend(std::coroutine_handle<> handle)
            {
                auto state = state_;
                state->continuation_ = handle;

#ifdef KCENON_HAS_COMMON_SYSTEM
                if (executor_ && executor_->is_running())
                {
                    // Create a job that executes the work
                    class work_job : public kcenon::common::interfaces::IJob
                    {
                    public:
                        work_job(std::shared_ptr<executor_state<T>> s)
                            : state_(std::move(s)) {}

                        kcenon::common::VoidResult execute() override
                        {
                            try {
                                state_->result_.emplace(state_->work_());
                            } catch (...) {
                                state_->exception_ = std::current_exception();
                            }
                            state_->ready_.store(true, std::memory_order_release);
                            state_->ready_.notify_all();
                            if (state_->continuation_) {
                                state_->continuation_.resume();
                            }
                            return kcenon::common::ok();
                        }

                        std::string get_name() const override {
                            return "async_container_work";
                        }

                    private:
                        std::shared_ptr<executor_state<T>> state_;
                    };

                    auto job = std::make_unique<work_job>(state);
                    auto result = executor_->execute(std::move(job));
                    if (!result.is_ok()) {
                        // Fallback to thread if executor fails
                        run_in_thread(state, handle);
                    }
                    return;
                }
#endif
                // Fallback: run in a detached thread
                run_in_thread(state, handle);
            }

            T await_resume()
            {
                state_->ready_.wait(false, std::memory_order_acquire);
                if (state_->exception_) {
                    std::rethrow_exception(state_->exception_);
                }
                return std::move(*state_->result_);
            }

        private:
            class fallback_worker_pool
            {
            public:
                static fallback_worker_pool& instance()
                {
                    static fallback_worker_pool pool;
                    return pool;
                }

                void enqueue(std::function<void()> task)
                {
                    {
                        std::lock_guard<std::mutex> lock(mutex_);
                        if (stopping_) {
                            return;
                        }
                        queue_.push(std::move(task));
                    }
                    cv_.notify_one();
                }

            private:
                fallback_worker_pool()
                {
                    const unsigned int hw = std::thread::hardware_concurrency();
                    const std::size_t count = std::clamp<std::size_t>(
                        hw == 0 ? 4 : hw, 2, 8);
                    workers_.reserve(count);
                    for (std::size_t i = 0; i < count; ++i) {
                        workers_.emplace_back([this]() { worker_loop(); });
                    }
                }

                ~fallback_worker_pool()
                {
                    {
                        std::lock_guard<std::mutex> lock(mutex_);
                        stopping_ = true;
                    }
                    cv_.notify_all();
                    for (auto& w : workers_) {
                        if (w.joinable()) {
                            w.join();
                        }
                    }
                }

                void worker_loop()
                {
                    while (true) {
                        std::function<void()> task;
                        {
                            std::unique_lock<std::mutex> lock(mutex_);
                            cv_.wait(lock, [this]() {
                                return stopping_ || !queue_.empty();
                            });
                            if (stopping_ && queue_.empty()) {
                                return;
                            }
                            task = std::move(queue_.front());
                            queue_.pop();
                        }
                        task();
                    }
                }

                std::mutex mutex_;
                std::condition_variable cv_;
                std::queue<std::function<void()>> queue_;
                std::vector<std::thread> workers_;
                bool stopping_{false};
            };

            static void run_in_thread(
                std::shared_ptr<executor_state<T>> state,
                std::coroutine_handle<> handle)
            {
                fallback_worker_pool::instance().enqueue(
                    [state = std::move(state), handle]() mutable {
                        try {
                            state->result_.emplace(state->work_());
                        } catch (...) {
                            state->exception_ = std::current_exception();
                        }
                        state->ready_.store(true, std::memory_order_release);
                        state->ready_.notify_all();
                        handle.resume();
                    });
            }
        };

        /**
         * @brief Helper to create executor awaitable
         */
        template<typename F>
        auto make_executor_awaitable(F&& func, executor_ptr executor)
            -> executor_awaitable<std::invoke_result_t<F>>
        {
            using result_type = std::invoke_result_t<F>;
            return executor_awaitable<result_type>(
                std::forward<F>(func), std::move(executor));
        }

    } // namespace detail

    /**
     * @brief Global executor for async operations
     *
     * When set, async operations will use this executor instead of
     * creating individual threads. This improves performance by
     * reusing threads from a pool.
     */
    class async_executor_context
    {
    public:
        /**
         * @brief Get the singleton instance
         */
        static async_executor_context& instance()
        {
            static async_executor_context instance;
            return instance;
        }

        /**
         * @brief Set the global executor
         * @param executor The executor to use for async operations
         */
        void set_executor(executor_ptr executor)
        {
            std::lock_guard<std::mutex> lock(mutex_);
            executor_ = std::move(executor);
        }

        /**
         * @brief Get the global executor
         * @return The current executor, or nullptr if not set
         */
        [[nodiscard]] executor_ptr get_executor() const
        {
            std::lock_guard<std::mutex> lock(mutex_);
            return executor_;
        }

        /**
         * @brief Check if an executor is configured
         */
        [[nodiscard]] bool has_executor() const
        {
#ifdef KCENON_HAS_COMMON_SYSTEM
            std::lock_guard<std::mutex> lock(mutex_);
            return executor_ != nullptr;
#else
            return false;
#endif
        }

        /**
         * @brief Clear the global executor
         */
        void clear_executor()
        {
#ifdef KCENON_HAS_COMMON_SYSTEM
            std::lock_guard<std::mutex> lock(mutex_);
            executor_ = nullptr;
#endif
        }

    private:
        async_executor_context() = default;
        mutable std::mutex mutex_;
        executor_ptr executor_{};
    };

    /**
     * @brief RAII guard for setting executor context
     *
     * Sets the executor on construction and restores the previous
     * executor on destruction.
     *
     * @code
     * {
     *     executor_context_guard guard(my_executor);
     *     // All async operations in this scope use my_executor
     *     auto result = co_await container.serialize_async();
     * }
     * // Previous executor restored
     * @endcode
     */
    class executor_context_guard
    {
    public:
        explicit executor_context_guard(executor_ptr executor)
            : previous_(async_executor_context::instance().get_executor())
        {
            async_executor_context::instance().set_executor(std::move(executor));
        }

        ~executor_context_guard()
        {
            async_executor_context::instance().set_executor(std::move(previous_));
        }

        executor_context_guard(const executor_context_guard&) = delete;
        executor_context_guard& operator=(const executor_context_guard&) = delete;

    private:
        executor_ptr previous_;
    };

} // namespace kcenon::container::async
