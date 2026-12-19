// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021-2026, kcenon
// See the LICENSE file in the project root for full license information.

/**
 * @file tier1_regression_tests.cpp
 * @brief Regression and concurrency tests for container, serialization, value, and SIMD fixes.
 */

#include <gtest/gtest.h>
#include "test_compat.h"

#include <kcenon/container/container.h>
#include <kcenon/container/value_store.h>
#include <kcenon/container/internal/value.h>
#include <kcenon/container/internal/simd_processor.h>
#include <kcenon/container/internal/simd_policies.h>
#include <kcenon/container/internal/memory_pool.h>
#include <kcenon/container/internal/pool_allocator.h>
#include <kcenon/container/internal/epoch_manager.h>
#include <kcenon/container/internal/variant_value_factory.h>

#include <algorithm>
#include <atomic>
#include <barrier>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

using namespace kcenon::container;

// ============================================================================
// Issue #600: Copy constructors, assignment, copy(), lazy index, msgpack 0x80
// ============================================================================

TEST(ContainerCopyRegressionTest, CopyConstructorAndAssignmentPreserveAllValuesAndTypes) {
    value_container original;
    original.set_source("src_app", "src_sub");
    original.set_target("dst_app", "dst_sub");
    original.set_message_type("order_event");

    original.set("flag", true);
    original.set("count", int32_t{42});
    original.set("ratio", 3.14159);
    original.set("label", std::string("alpha"));
    original.set("raw", std::vector<uint8_t>{0x80, 0x01, 0x02, 0xFF});

    auto nested = std::make_shared<value_container>();
    nested->set_message_type("nested_type");
    nested->set("inner_key", std::string("inner_val"));
    original.set("nested", nested);

    auto arr = std::make_shared<array_values>();
    arr->items.push_back(int32_t{10});
    arr->items.push_back(std::string("twenty"));
    original.set("items", arr);

    // Default copy constructor must preserve all values directly
    value_container copy_constructed(original);
    EXPECT_EQ(copy_constructed.source_id(), "src_app");
    EXPECT_EQ(copy_constructed.source_sub_id(), "src_sub");
    EXPECT_EQ(copy_constructed.target_id(), "dst_app");
    EXPECT_EQ(copy_constructed.target_sub_id(), "dst_sub");
    EXPECT_EQ(copy_constructed.message_type(), "order_event");
    ASSERT_EQ(copy_constructed.size(), original.size());

    EXPECT_EQ(std::get<bool>(copy_constructed.get("flag")->data), true);
    EXPECT_EQ(std::get<int32_t>(copy_constructed.get("count")->data), 42);
    EXPECT_DOUBLE_EQ(std::get<double>(copy_constructed.get("ratio")->data), 3.14159);
    EXPECT_EQ(std::get<std::string>(copy_constructed.get("label")->data), "alpha");
    EXPECT_EQ(std::get<std::vector<uint8_t>>(copy_constructed.get("raw")->data),
              (std::vector<uint8_t>{0x80, 0x01, 0x02, 0xFF}));

    auto copy_nested = std::get<std::shared_ptr<value_container>>(
        copy_constructed.get("nested")->data);
    ASSERT_NE(copy_nested, nullptr);
    EXPECT_EQ(std::get<std::string>(copy_nested->get("inner_key")->data), "inner_val");

    auto copy_arr = std::get<std::shared_ptr<array_values>>(
        copy_constructed.get("items")->data);
    ASSERT_NE(copy_arr, nullptr);
    ASSERT_EQ(copy_arr->items.size(), 2u);

    // Independence check
    copy_constructed.set("count", int32_t{999});
    EXPECT_EQ(std::get<int32_t>(original.get("count")->data), 42);

    // Copy assignment operator (including self-assignment)
    value_container assigned;
    assigned.set("stale", 1);
    assigned = original;
    EXPECT_FALSE(assigned.contains("stale"));
    EXPECT_EQ(assigned.size(), original.size());
    EXPECT_EQ(std::get<std::string>(assigned.get("label")->data), "alpha");

    auto& self_ref = assigned;
    assigned = self_ref;
    EXPECT_EQ(assigned.size(), original.size());
    EXPECT_EQ(std::get<int32_t>(assigned.get("count")->data), 42);

    // Explicit parse_only_header=false preserves all values
    value_container full_explicit(original, false);
    EXPECT_EQ(full_explicit.size(), original.size());
    EXPECT_EQ(std::get<std::string>(full_explicit.get("label")->data), "alpha");

    // Explicit parse_only_header=true keeps header-only semantics
    value_container header_only(original, true);
    EXPECT_EQ(header_only.source_id(), "src_app");
    EXPECT_EQ(header_only.target_id(), "dst_app");
    EXPECT_EQ(header_only.message_type(), "order_event");
    EXPECT_EQ(header_only.size(), 0u);
    EXPECT_FALSE(header_only.get("label").has_value());

    // copy() / copy(true) vs copy(false)
    auto deep_copy = original.copy();
    ASSERT_NE(deep_copy, nullptr);
    EXPECT_EQ(deep_copy->size(), original.size());
    EXPECT_EQ(std::get<std::vector<uint8_t>>(deep_copy->get("raw")->data),
              (std::vector<uint8_t>{0x80, 0x01, 0x02, 0xFF}));

    auto shallow_copy = original.copy(false);
    ASSERT_NE(shallow_copy, nullptr);
    EXPECT_EQ(shallow_copy->message_type(), "order_event");
    EXPECT_EQ(shallow_copy->size(), 0u);
    EXPECT_FALSE(shallow_copy->get("label").has_value());

    // Shared pointer copy constructors
    auto shared_full = std::make_shared<value_container>(original);
    value_container from_ptr(shared_full);
    EXPECT_EQ(from_ptr.size(), original.size());
    EXPECT_EQ(std::get<int32_t>(from_ptr.get("count")->data), 42);

    value_container from_ptr_hdr(shared_full, true);
    EXPECT_EQ(from_ptr_hdr.size(), 0u);
    EXPECT_EQ(from_ptr_hdr.message_type(), "order_event");

    value_container from_null(std::shared_ptr<value_container>{});
    EXPECT_EQ(from_null.size(), 0u);
}

TEST(ContainerLazyIndexTest, PreservesInsertionOrderAcrossThresholdAndUpdates) {
    value_container c;
    constexpr int kCount = 120;

    for (int i = 0; i < kCount; ++i) {
        c.set("k_" + std::to_string(i), i);
    }

    // Update existing entries in place
    c.set("k_5", 5005);
    c.set("k_99", 99099);

    ASSERT_EQ(c.size(), static_cast<size_t>(kCount));

    // Vector insertion order must be preserved
    int idx = 0;
    for (const auto& entry : c) {
        EXPECT_EQ(entry.name, "k_" + std::to_string(idx));
        const int expected = (idx == 5) ? 5005 : ((idx == 99) ? 99099 : idx);
        EXPECT_EQ(std::get<int>(entry.data), expected);
        ++idx;
    }
    EXPECT_EQ(idx, kCount);

    // Reverse iteration must work too
    auto rit = c.rbegin();
    EXPECT_EQ(rit->name, "k_119");

    // Batch lookup & contains
    std::vector<std::string_view> query_keys{"k_0", "k_5", "missing", "k_99", "k_119"};
    auto found_flags = c.contains_batch(query_keys);
    ASSERT_EQ(found_flags.size(), 5u);
    EXPECT_TRUE(found_flags[0]);
    EXPECT_TRUE(found_flags[1]);
    EXPECT_FALSE(found_flags[2]);
    EXPECT_TRUE(found_flags[3]);
    EXPECT_TRUE(found_flags[4]);

    auto batch_vals = c.get(query_keys);
    ASSERT_EQ(batch_vals.size(), 5u);
    EXPECT_EQ(std::get<int>(batch_vals[1]->data), 5005);
    EXPECT_FALSE(batch_vals[2].has_value());
    EXPECT_EQ(std::get<int>(batch_vals[3]->data), 99099);

    // Typed get<T> uses index too
    auto typed_ok = c.get<int>("k_99");
    ASSERT_TRUE(typed_ok.is_ok());
    EXPECT_EQ(typed_ok.value(), 99099);

    // Remove and verify index rebuilds properly
    std::vector<std::string_view> to_remove{"k_5", "k_50"};
    EXPECT_EQ(c.remove_batch(to_remove), 2u);
    EXPECT_FALSE(c.contains("k_5"));
    EXPECT_FALSE(c.contains("k_50"));
    EXPECT_TRUE(c.contains("k_51"));
    EXPECT_EQ(std::get<int>(c.get("k_51")->data), 51);
}

TEST(ContainerLazyIndexTest, SetAllSingleLockAndStrongResultValidation) {
    value_container c;
    std::vector<optimized_value> batch;
    for (int i = 0; i < 40; ++i) {
        optimized_value ov;
        ov.name = "batch_" + std::to_string(i);
        ov.type = value_types::int_value;
        ov.data = i * 10;
        batch.push_back(std::move(ov));
    }

    c.set_all(batch);
    EXPECT_EQ(c.size(), 40u);
    EXPECT_EQ(std::get<int>(c.get("batch_39")->data), 390);

    // set_all_result must validate all keys before mutating
    value_container c2;
    c2.set("existing", 1);
    std::vector<optimized_value> bad_batch(2);
    bad_batch[0].name = "valid_new";
    bad_batch[0].type = value_types::int_value;
    bad_batch[0].data = 2;
    bad_batch[1].name = "";  // Invalid empty key
    bad_batch[1].type = value_types::int_value;
    bad_batch[1].data = 3;

    auto res = c2.set_all_result(bad_batch);
    EXPECT_TRUE(res.is_err());
    EXPECT_EQ(c2.size(), 1u);
    EXPECT_FALSE(c2.contains("valid_new"));
}

TEST(ContainerMsgpack0x80Test, RawBytesStartingWith0x80DoNotCorruptToContainer) {
    value_container c;
    c.set_message_type("bin_test");

    const std::vector<uint8_t> short_0x80{0x80, 0x01};
    const std::vector<uint8_t> long_0x80{
        0x80, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09,
        0x0a, 0x0b, 0x0c, 0x0d, 0x0e, 0x0f, 0x10, 0x11, 0x12, 0x13
    };
    const std::vector<uint8_t> non_container_map{
        0x81, 0xa3, 'f', 'o', 'o', 0xa3, 'b', 'a', 'r'
    };
    const std::vector<uint8_t> trailing_bytes_after_header_values{
        0x82,
        0xa6, 'h', 'e', 'a', 'd', 'e', 'r', 0x80,
        0xa6, 'v', 'a', 'l', 'u', 'e', 's', 0x80,
        0xde, 0xad
    };

    c.set("b_short", short_0x80);
    c.set("b_long", long_0x80);
    c.set("b_map", non_container_map);
    c.set("b_trail", trailing_bytes_after_header_values);

    auto nested = std::make_shared<value_container>();
    nested->set_message_type("nested_ok");
    nested->set("k", std::string("v"));
    c.set("real_nested", nested);

    auto wire = c.serialize(value_container::serialization_format::msgpack);
    ASSERT_TRUE(wire.is_ok());

    value_container restored;
    auto deser = restored.deserialize(
        std::span<const uint8_t>(wire.value()),
        value_container::serialization_format::msgpack);
    ASSERT_TRUE(deser.is_ok()) << deser.error().message;

    for (const auto& [key, expected] : std::vector<std::pair<std::string_view, std::vector<uint8_t>>>{
             {"b_short", short_0x80},
             {"b_long", long_0x80},
             {"b_map", non_container_map},
             {"b_trail", trailing_bytes_after_header_values}}) {
        auto v = restored.get(key);
        ASSERT_TRUE(v.has_value()) << "Missing key: " << key;
        EXPECT_EQ(v->type, value_types::bytes_value) << "Wrong type for key: " << key;
        EXPECT_EQ(std::get<std::vector<uint8_t>>(v->data), expected);
    }

    auto nested_out = restored.get("real_nested");
    ASSERT_TRUE(nested_out.has_value());
    EXPECT_EQ(nested_out->type, value_types::container_value);
    auto nested_ptr = std::get<std::shared_ptr<value_container>>(nested_out->data);
    ASSERT_NE(nested_ptr, nullptr);
    EXPECT_EQ(nested_ptr->message_type(), "nested_ok");
    EXPECT_EQ(std::get<std::string>(nested_ptr->get("k")->data), "v");

    // Top-level msgpack rejecting 0x80 empty map and trailing garbage
    value_container bad;
    EXPECT_TRUE(bad.deserialize(std::span<const uint8_t>(short_0x80),
                                value_container::serialization_format::msgpack).is_err());
    EXPECT_TRUE(bad.deserialize(std::span<const uint8_t>(trailing_bytes_after_header_values),
                                value_container::serialization_format::msgpack).is_err());
}

// ============================================================================
// Issue #601: String-view parser, span dispatch, serializer locks & consistency
// ============================================================================

TEST(SerializationRegressionTest, BinaryParserHandlesNewlinesSingleBracesAndAllNumerics) {
    const std::string payload =
        "@header={\n"
        "  [1, tgt];\r\n"
        "  [2, tsub];\n"
        "  [3, src];\n"
        "  [4, ssub];\n"
        "  [5, custom_msg];\n"
        "  [6, 2.0];\n"
        "};\r\n"
        "@data={\n"
        "  [b, 1, true];\n"
        "  [s, 2, -123];\n"
        "  [us, 3, 456];\n"
        "  [i, 4, -99999];\n"
        "  [ui, 5, 123456];\n"
        "  [ll, 8, -9000000000];\n"
        "  [ull, 9, 9000000000];\n"
        "  [f, 10, 1.5];\n"
        "  [d, 11, -2.25];\n"
        "  [str, 12, hello world];\n"
        "};";

    value_container c(payload, false);
    EXPECT_EQ(c.target_id(), "tgt");
    EXPECT_EQ(c.target_sub_id(), "tsub");
    EXPECT_EQ(c.source_id(), "src");
    EXPECT_EQ(c.source_sub_id(), "ssub");
    EXPECT_EQ(c.message_type(), "custom_msg");
    EXPECT_EQ(c.version(), "2.0");

    EXPECT_EQ(std::get<bool>(c.get("b")->data), true);
    EXPECT_EQ(std::get<short>(c.get("s")->data), -123);
    EXPECT_EQ(std::get<unsigned short>(c.get("us")->data), 456);
    EXPECT_EQ(std::get<int>(c.get("i")->data), -99999);
    EXPECT_EQ(std::get<unsigned int>(c.get("ui")->data), 123456u);
    EXPECT_EQ(std::get<long long>(c.get("ll")->data), -9000000000LL);
    EXPECT_EQ(std::get<unsigned long long>(c.get("ull")->data), 9000000000ULL);
    EXPECT_FLOAT_EQ(std::get<float>(c.get("f")->data), 1.5f);
    EXPECT_DOUBLE_EQ(std::get<double>(c.get("d")->data), -2.25);
    EXPECT_EQ(std::get<std::string>(c.get("str")->data), "hello world");

    // Span auto-detect and deserialize without copies
    const std::span<const uint8_t> span_view(
        reinterpret_cast<const uint8_t*>(payload.data()), payload.size());
    EXPECT_EQ(value_container::detect_format(span_view),
              value_container::serialization_format::binary);

    value_container c2;
    ASSERT_TRUE(c2.deserialize(span_view).is_ok());
    EXPECT_EQ(std::get<std::string>(c2.get("str")->data), "hello world");

    // Malformed numeric does not throw and fails cleanly
    value_container bad_num;
    EXPECT_TRUE(bad_num.deserialize(std::string_view("@data={{[i,4,not_an_int];}};")).is_err());
}

TEST(SerializationRegressionTest, ZeroCopyBuildIndexConcurrentAccessIsRaceFree) {
    value_container src;
    src.set_message_type("zc_test");
    for (int i = 0; i < 32; ++i) {
        src.set("field_" + std::to_string(i), "val_" + std::to_string(i));
    }
    const auto serialized = src.serialize_string(value_container::serialization_format::binary).value();
    auto lazy = std::make_shared<value_container>(serialized, true);
    ASSERT_TRUE(lazy->is_zero_copy_mode());

    constexpr int kThreads = 8;
    std::barrier start_barrier(kThreads);
    std::atomic<int> failures{0};
    std::vector<std::thread> threads;

    for (int t = 0; t < kThreads; ++t) {
        threads.emplace_back([&]() {
            start_barrier.arrive_and_wait();
            lazy->ensure_index_built();
            for (int i = 0; i < 32; ++i) {
                auto view = lazy->get("field_" + std::to_string(i), as_view);
                if (!view.has_value() ||
                    view->as_string_view() != ("val_" + std::to_string(i))) {
                    ++failures;
                }
            }
        });
    }
    for (auto& th : threads) {
        th.join();
    }
    EXPECT_EQ(failures.load(), 0);
}

TEST(SerializationRegressionTest, ConcurrentContainerSerializeAndMutateIsSafe) {
    value_container c;
    c.set_source("s1", "s2");
    c.set_target("t1", "t2");
    c.set_message_type("concurrent_ser");
    for (int i = 0; i < 40; ++i) {
        c.set("k_" + std::to_string(i), i);
    }

    std::atomic<bool> stop{false};
    std::atomic<int> errors{0};

    std::thread writer([&]() {
        for (int iter = 0; iter < 500; ++iter) {
            c.set("k_" + std::to_string(iter % 40), iter);
            if (iter % 25 == 0) {
                c.set_message_type(iter % 50 == 0 ? "concurrent_ser" : "data_container");
            }
        }
        stop.store(true, std::memory_order_release);
    });

    std::vector<std::thread> readers;
    for (int r = 0; r < 4; ++r) {
        readers.emplace_back([&]() {
            while (!stop.load(std::memory_order_acquire)) {
                auto b = c.serialize(value_container::serialization_format::binary);
                auto j = c.serialize(value_container::serialization_format::json);
                auto x = c.serialize(value_container::serialization_format::xml);
                auto m = c.serialize(value_container::serialization_format::msgpack);
                auto d = c.datas();
                if (!b.is_ok() || !j.is_ok() || !x.is_ok() || !m.is_ok() || d.empty()) {
                    ++errors;
                }
                (void)c.get("k_10");
                (void)c.contains("k_20");
            }
        });
    }

    writer.join();
    for (auto& th : readers) {
        th.join();
    }
    EXPECT_EQ(errors.load(), 0);
}

// ============================================================================
// Issue #602: value TOCTOU & AB-BA deadlock, array O(N), value_store, SIMD, pool
// ============================================================================

TEST(ValueConcurrencyRegressionTest, CopyMoveAssignmentAvoidsABBADeadlock) {
    value a("shared", int32_t{1});
    value b("shared", std::string("two"));

    constexpr int kIterations = 5000;
    std::barrier sync(2);

    std::thread t1([&]() {
        sync.arrive_and_wait();
        for (int i = 0; i < kIterations; ++i) {
            a = b;
            a.set(int32_t{i});
        }
    });

    std::thread t2([&]() {
        sync.arrive_and_wait();
        for (int i = 0; i < kIterations; ++i) {
            b = a;
            b.set(std::string("val_" + std::to_string(i)));
        }
    });

    t1.join();
    t2.join();
    SUCCEED();
}

TEST(ValueConcurrencyRegressionTest, ToJsonAndSerializeAreConsistentUnderMutation) {
    value v("dynamic", int32_t{0});
    std::atomic<bool> stop{false};
    std::atomic<int> errors{0};

    std::thread writer([&]() {
        for (int i = 0; i < 2000; ++i) {
            if (i % 3 == 0) {
                v.set(int32_t{i});
            } else if (i % 3 == 1) {
                v.set(std::string("str_" + std::to_string(i)));
            } else {
                v.set(std::vector<uint8_t>{0x0a, 0x0b, static_cast<uint8_t>(i & 0xFF)});
            }
        }
        stop.store(true, std::memory_order_release);
    });

    std::vector<std::thread> readers;
    for (int r = 0; r < 3; ++r) {
        readers.emplace_back([&]() {
            while (!stop.load(std::memory_order_acquire)) {
                auto wire = v.serialize();
                auto decoded = value::deserialize(std::span<const uint8_t>(wire));
                if (!decoded.has_value()) {
                    ++errors;
                }
                auto json = v.to_json();
                if (json.empty() || json.front() != '{' || json.back() != '}') {
                    ++errors;
                }
            }
        });
    }

    writer.join();
    for (auto& th : readers) {
        th.join();
    }
    EXPECT_EQ(errors.load(), 0);
}

TEST(ValueArrayRegressionTest, LargeArrayDeserializesInLinearTime) {
    std::vector<std::shared_ptr<value>> elements;
    elements.reserve(1000);
    for (int i = 0; i < 1000; ++i) {
        if (i % 2 == 0) {
            elements.push_back(std::make_shared<value>(
                "e_" + std::to_string(i), int32_t{i}));
        } else {
            elements.push_back(std::make_shared<value>(
                "e_" + std::to_string(i), "text_" + std::to_string(i)));
        }
    }

    auto arr_val = factory::make_array("big_array", std::move(elements));
    auto bytes = arr_val.serialize();
    auto restored = value::deserialize(std::span<const uint8_t>(bytes));
    ASSERT_TRUE(restored.has_value());

    auto arr = restored->get<array_variant>();
    ASSERT_TRUE(arr.has_value());
    ASSERT_EQ(arr->values.size(), 1000u);
    EXPECT_EQ(arr->values[0]->get<int32_t>(), std::optional<int32_t>(0));
    EXPECT_EQ(arr->values[1]->get<std::string>(), std::optional<std::string>("text_1"));
    EXPECT_EQ(arr->values[998]->get<int32_t>(), std::optional<int32_t>(998));
    EXPECT_EQ(arr->values[999]->get<std::string>(), std::optional<std::string>("text_999"));
}

TEST(ValueStoreTransparentLookupTest, StringViewAndCStringOverloadsWorkWithoutAmbiguity) {
    value_store store;
    const std::string backing = "prefix_alpha_key_suffix";
    const std::string_view sv_key = std::string_view(backing).substr(7, 9); // "alpha_key", non-null-terminated
    const std::string str_key = "beta_key";

    store.add(sv_key, value(sv_key, int32_t{10}));
    store.add(str_key, value(str_key, std::string("beta")));
    store.add("gamma_key", value("gamma_key", true));

    EXPECT_TRUE(store.contains(sv_key));
    EXPECT_TRUE(store.contains(str_key));
    EXPECT_TRUE(store.contains("gamma_key"));
    EXPECT_FALSE(store.contains(std::string_view("missing")));

    auto g1 = store.get(sv_key);
    ASSERT_TRUE(g1.has_value());
    EXPECT_EQ(g1->get<int32_t>(), std::optional<int32_t>(10));

    // Update via string_view without ambiguity
    store.add(sv_key, value(sv_key, int32_t{20}));
    EXPECT_EQ(store.get("alpha_key")->get<int32_t>(), std::optional<int32_t>(20));

    EXPECT_TRUE(store.remove(sv_key));
    EXPECT_FALSE(store.contains("alpha_key"));
    EXPECT_TRUE(store.remove("gamma_key"));
    EXPECT_FALSE(store.remove("gamma_key"));
}

TEST(SimdRegressionTest, VectorizedSumDoublesAndNonCopyingSpanPaths) {
    using namespace kcenon::container::simd;

    const std::vector<size_t> test_sizes{0, 1, 2, 3, 4, 5, 7, 8, 9, 15, 16, 17, 64, 513};
    simd_ops<scalar_simd_policy> scalar_ops;
    simd_ops<> default_ops;

    for (size_t n : test_sizes) {
        std::vector<double> d_vec(n);
        std::vector<float> f_vec(n);
        std::vector<ValueVariant> variant_doubles;
        std::vector<ValueVariant> variant_floats;
        variant_doubles.reserve(n);
        variant_floats.reserve(n);

        for (size_t i = 0; i < n; ++i) {
            const double dv = (static_cast<double>(i) - 25.0) * 0.5;
            const float fv = static_cast<float>(dv);
            d_vec[i] = dv;
            f_vec[i] = fv;
            variant_doubles.emplace_back(dv);
            variant_floats.emplace_back(fv);
        }

        const double expected_d = scalar_ops.sum_doubles(std::span<const double>(d_vec));
        EXPECT_NEAR(default_ops.sum_doubles(std::span<const double>(d_vec)), expected_d, 1e-9);
        EXPECT_NEAR(simd_processor::sum_doubles(std::span<const double>(d_vec)), expected_d, 1e-9);
        EXPECT_NEAR(simd_processor::sum_doubles(variant_doubles), expected_d, 1e-9);

        const float expected_f = scalar_ops.sum_floats(std::span<const float>(f_vec));
        EXPECT_NEAR(default_ops.sum_floats(std::span<const float>(f_vec)), expected_f, 1e-3f);
        EXPECT_NEAR(simd_processor::sum_floats(std::span<const float>(f_vec)), expected_f, 1e-3f);
        EXPECT_NEAR(simd_processor::sum_floats(variant_floats), expected_f, 1e-3f);

        auto min_span = simd_processor::min_float(std::span<const float>(f_vec));
        auto max_span = simd_processor::max_float(std::span<const float>(f_vec));
        auto min_var = simd_processor::min_float(variant_floats);
        auto max_var = simd_processor::max_float(variant_floats);
        if (n == 0) {
            EXPECT_FALSE(min_span.has_value());
            EXPECT_FALSE(max_span.has_value());
            EXPECT_FALSE(min_var.has_value());
            EXPECT_FALSE(max_var.has_value());
        } else {
            ASSERT_TRUE(min_span.has_value() && max_span.has_value());
            ASSERT_TRUE(min_var.has_value() && max_var.has_value());
            EXPECT_FLOAT_EQ(*min_span, *min_var);
            EXPECT_FLOAT_EQ(*max_span, *max_var);
            EXPECT_FLOAT_EQ(default_ops.min_float(std::span<const float>(f_vec)), *min_span);
            EXPECT_FLOAT_EQ(default_ops.max_float(std::span<const float>(f_vec)), *max_span);
        }
    }
}

TEST(MemoryPoolRegressionTest, SortedChunkBoundsValidatesMultiChunkAndRejectsInvalidPointers) {
    internal::fixed_block_pool pool(64, 8);
    std::vector<void*> ptrs;
    // Allocate across 32 chunks (256 blocks)
    for (int i = 0; i < 256; ++i) {
        void* p = pool.allocate();
        ASSERT_NE(p, nullptr);
        ptrs.push_back(p);
    }

    EXPECT_EQ(pool.get_statistics().total_chunks, 32u);

    // Reject unaligned interior pointer and stack pointer
    int stack_val = 0;
    EXPECT_FALSE(pool.deallocate(&stack_val));
    EXPECT_FALSE(pool.deallocate(static_cast<uint8_t*>(ptrs[0]) + 1));

    // Deallocate in reverse / interleaved order
    for (size_t i = ptrs.size(); i > 0; --i) {
        EXPECT_TRUE(pool.deallocate(ptrs[i - 1]));
    }
    EXPECT_EQ(pool.get_statistics().allocated_blocks, 0u);
}

TEST(EpochManagerRegressionTest, Arm64OrderedEnterCriticalAndConcurrentGC) {
    auto& em = epoch_manager::instance();
    em.force_gc();

    std::atomic<int*> published{new int(100)};
    std::atomic<bool> stop{false};
    std::atomic<int> bad_reads{0};

    constexpr int kReaders = 4;
    std::vector<std::thread> readers;
    for (int r = 0; r < kReaders; ++r) {
        readers.emplace_back([&]() {
            while (!stop.load(std::memory_order_acquire)) {
                epoch_guard guard;
                int* p = published.load(std::memory_order_acquire);
                if (p == nullptr || *p < 100) {
                    ++bad_reads;
                }
            }
        });
    }

    for (int i = 1; i <= 400; ++i) {
        int* next = new int(100 + i);
        int* old = published.exchange(next, std::memory_order_release);
        em.defer_delete(old);
        em.try_gc();
    }

    stop.store(true, std::memory_order_release);
    for (auto& th : readers) {
        th.join();
    }

    delete published.load(std::memory_order_relaxed);
    em.force_gc();
    EXPECT_EQ(bad_reads.load(), 0);
}
