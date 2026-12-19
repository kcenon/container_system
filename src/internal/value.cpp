/*****************************************************************************
SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception

Copyright (c) 2024, 🍀☀🌕🌥 🌊
All rights reserved.
*****************************************************************************/

#include <kcenon/container/internal/value.h>
#include <kcenon/container/internal/thread_safe_container.h>
#include <sstream>
#include <iomanip>
#include <cstring>
#include <stdexcept>
#include <set>

namespace kcenon::container
{
    namespace detail {
        // Shared by array and nested-container recursion, including legacy
        // constructors. RAII restores the per-thread budget on every exit.
        thread_local size_t deserialization_depth = 0;

        class deserialization_guard {
        public:
            deserialization_guard()
                : active_(deserialization_depth < value::max_deserialization_depth) {
                if (active_) ++deserialization_depth;
            }

            ~deserialization_guard() {
                if (active_) --deserialization_depth;
            }

            deserialization_guard(const deserialization_guard&) = delete;
            deserialization_guard& operator=(const deserialization_guard&) = delete;
            bool active() const { return active_; }

        private:
            bool active_ = false;
        };

        // Thread-local set for detecting circular references during serialization
        thread_local std::set<const void*> serializing_containers;

        struct circular_ref_guard {
            const void* ptr;
            bool inserted;

            explicit circular_ref_guard(const thread_safe_container* container)
                : ptr(container), inserted(false) {
                if (ptr) {
                    auto result = serializing_containers.insert(ptr);
                    inserted = result.second;
                }
            }

            ~circular_ref_guard() {
                if (inserted && ptr) {
                    serializing_containers.erase(ptr);
                }
            }

            bool is_circular() const { return ptr && !inserted; }
        };
    }
    // ============================================================================
    // array_variant implementation
    // ============================================================================

    array_variant::array_variant(const array_variant& other) {
        values.reserve(other.values.size());
        for (const auto& val : other.values) {
            if (val) {
                values.push_back(std::make_shared<value>(*val));
            }
        }
    }

    array_variant& array_variant::operator=(const array_variant& other) {
        if (this != &other) {
            values.clear();
            values.reserve(other.values.size());
            for (const auto& val : other.values) {
                if (val) {
                    values.push_back(std::make_shared<value>(*val));
                }
            }
        }
        return *this;
    }

    bool array_variant::operator==(const array_variant& other) const {
        if (values.size() != other.values.size()) return false;
        for (size_t i = 0; i < values.size(); ++i) {
            if (!values[i] && !other.values[i]) continue;
            if (!values[i] || !other.values[i]) return false;
            if (*values[i] != *other.values[i]) return false;
        }
        return true;
    }

    bool array_variant::operator<(const array_variant& other) const {
        return values.size() < other.values.size();
    }

    // ============================================================================
    // value implementation
    // ============================================================================

    value::value(std::string_view name,
                                       value_types type,
                                       const std::vector<uint8_t>& raw_data)
        : name_(name), data_(std::in_place_index<0>)
    {
        // Construct variant from legacy type and raw data
        size_t offset = 0;
        if (!deserialize_data(*this, type, raw_data, offset)) {
            // Failed to deserialize, reset to null
            data_.emplace<0>();
        }
    }

    value::value(const value& other)
        : name_(other.name_)
    {
        std::shared_lock lock(other.mutex_);
        data_ = other.data_;
    }

    value::value(value&& other) noexcept
        : name_(other.name_)
    {
        std::unique_lock lock(other.mutex_);
        data_ = std::move(other.data_);
        read_count_ = other.read_count_.load();
        write_count_ = other.write_count_.load();
        other.read_count_ = 0;
        other.write_count_ = 0;
    }

    value& value::operator=(const value& other) {
        if (this != &other) {
            std::scoped_lock lock(mutex_, other.mutex_);
            data_ = other.data_;
            write_count_.fetch_add(1, std::memory_order_relaxed);
        }
        return *this;
    }

    value& value::operator=(value&& other) noexcept {
        if (this != &other) {
            std::scoped_lock lock(mutex_, other.mutex_);
            data_ = std::move(other.data_);
            write_count_.fetch_add(1, std::memory_order_relaxed);
        }
        return *this;
    }

    value_types value::type() const {
        std::shared_lock lock(mutex_);
        // Direct mapping: variant index == value_types enum value
        // Positions 6-9 now use unaliased fundamental types (long, unsigned long,
        // long long, unsigned long long) so direct index cast is always correct.
        return static_cast<value_types>(data_.index());
    }

    std::string value::to_string() const {
        return visit([](auto&& value) -> std::string {
            using T = std::decay_t<decltype(value)>;

            if constexpr (std::is_same_v<T, std::monostate>) {
                return "null";
            }
            else if constexpr (std::is_same_v<T, bool>) {
                return value ? "true" : "false";
            }
            else if constexpr (std::is_same_v<T, std::vector<uint8_t>>) {
                std::ostringstream oss;
                oss << std::hex << std::setfill('0');
                for (auto byte : value) {
                    oss << std::setw(2) << static_cast<int>(byte);
                }
                return oss.str();
            }
            else if constexpr (std::is_arithmetic_v<T>) {
                return std::to_string(value);
            }
            else if constexpr (std::is_same_v<T, std::string>) {
                return value;
            }
            else if constexpr (std::is_same_v<T, std::shared_ptr<thread_safe_container>>) {
                return value ? value->to_json() : "null";
            }
            else if constexpr (std::is_same_v<T, array_variant>) {
                std::string result = "[";
                for (size_t i = 0; i < value.values.size(); ++i) {
                    if (i > 0) result += ",";
                    result += value.values[i] ? value.values[i]->to_string() : "null";
                }
                result += "]";
                return result;
            }
            return "";
        });
    }

    std::string value::to_json() const {
        std::shared_lock lock(mutex_);
        read_count_.fetch_add(1, std::memory_order_relaxed);

        const auto var_type = static_cast<value_types>(data_.index());
        const auto& var_name = name_;

        return std::visit([&var_name, var_type](auto&& val) -> std::string {
            using T = std::decay_t<decltype(val)>;

            // Manual JSON header formatting (no std::format dependency)
            std::string result;
            result.reserve(48 + var_name.size());
            result += "{\"name\":\"";
            result += var_name;
            result += "\",\"type\":";
            result += std::to_string(static_cast<int>(var_type));
            result += ",\"value\":";

            if constexpr (std::is_same_v<T, std::monostate>) {
                result += "null";
            }
            else if constexpr (std::is_same_v<T, bool>) {
                result += val ? "true" : "false";
            }
            else if constexpr (std::is_same_v<T, std::vector<uint8_t>>) {
                static constexpr char kHex[] = "0123456789abcdef";
                result.reserve(result.size() + val.size() * 2 + 3);
                result.push_back('"');
                for (uint8_t byte : val) {
                    result.push_back(kHex[(byte >> 4) & 0x0f]);
                    result.push_back(kHex[byte & 0x0f]);
                }
                result.push_back('"');
            }
            else if constexpr (std::is_arithmetic_v<T>) {
                result += std::to_string(val);
            }
            else if constexpr (std::is_same_v<T, std::string>) {
                // Escape string for JSON
                result.reserve(result.size() + val.size() + 3);
                result.push_back('"');
                for (char c : val) {
                    switch (c) {
                        case '"': result += "\\\""; break;
                        case '\\': result += "\\\\"; break;
                        case '\b': result += "\\b"; break;
                        case '\f': result += "\\f"; break;
                        case '\n': result += "\\n"; break;
                        case '\r': result += "\\r"; break;
                        case '\t': result += "\\t"; break;
                        default:
                            if (c >= 0x20 && c <= 0x7E) {
                                result += c;
                            } else {
                                // Manual Unicode escape formatting (no std::format dependency)
                                char buf[7];  // "\uXXXX" + null terminator
                                std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned char>(c));
                                result += buf;
                            }
                    }
                }
                result.push_back('"');
            }
            else if constexpr (std::is_same_v<T, std::shared_ptr<thread_safe_container>>) {
                result += val ? val->to_json() : "null";
            }
            else if constexpr (std::is_same_v<T, array_variant>) {
                result.push_back('[');
                for (size_t i = 0; i < val.values.size(); ++i) {
                    if (i > 0) result.push_back(',');
                    result += val.values[i] ? val.values[i]->to_json() : "null";
                }
                result.push_back(']');
            }

            result.push_back('}');
            return result;
        }, data_);
    }

    void value::serialize_data_unlocked(std::vector<uint8_t>& result,
                                        const ValueVariant& data) const {
        std::visit([&result](auto&& val) {
            using T = std::decay_t<decltype(val)>;

            if constexpr (std::is_same_v<T, std::monostate>) {
                // Null val: no data
            }
            else if constexpr (std::is_same_v<T, bool>) {
                result.push_back(val ? 1 : 0);
            }
            else if constexpr (std::is_same_v<T, std::vector<uint8_t>>) {
                // Bytes: [length:4][data:length]
                uint32_t size = static_cast<uint32_t>(val.size());
                result.insert(result.end(),
                             reinterpret_cast<const uint8_t*>(&size),
                             reinterpret_cast<const uint8_t*>(&size) + sizeof(size));
                result.insert(result.end(), val.begin(), val.end());
            }
            else if constexpr (std::is_arithmetic_v<T> && !std::is_same_v<T, bool>) {
                // Numeric: raw bytes
                result.insert(result.end(),
                             reinterpret_cast<const uint8_t*>(&val),
                             reinterpret_cast<const uint8_t*>(&val) + sizeof(T));
            }
            else if constexpr (std::is_same_v<T, std::string>) {
                // String: [length:4][UTF-8 data:length]
                uint32_t size = static_cast<uint32_t>(val.size());
                result.insert(result.end(),
                             reinterpret_cast<const uint8_t*>(&size),
                             reinterpret_cast<const uint8_t*>(&size) + sizeof(size));
                result.insert(result.end(), val.begin(), val.end());
            }
            else if constexpr (std::is_same_v<T, std::shared_ptr<thread_safe_container>>) {
                // Container: [serialized_size:4][serialized_data:size]
                if (val) {
                    // Check for circular reference
                    detail::circular_ref_guard guard(val.get());
                    if (guard.is_circular()) {
                        // Circular reference detected - serialize as null container
                        uint32_t size = 0;
                        result.insert(result.end(),
                                     reinterpret_cast<const uint8_t*>(&size),
                                     reinterpret_cast<const uint8_t*>(&size) + sizeof(size));
                    } else {
                        auto container_data = val->serialize();
                        uint32_t size = static_cast<uint32_t>(container_data.size());
                        result.insert(result.end(),
                                     reinterpret_cast<const uint8_t*>(&size),
                                     reinterpret_cast<const uint8_t*>(&size) + sizeof(size));
                        result.insert(result.end(), container_data.begin(), container_data.end());
                    }
                } else {
                    uint32_t size = 0;
                    result.insert(result.end(),
                                 reinterpret_cast<const uint8_t*>(&size),
                                 reinterpret_cast<const uint8_t*>(&size) + sizeof(size));
                }
            }
            else if constexpr (std::is_same_v<T, array_variant>) {
                // Array: [count:4][value1_serialized][value2_serialized]...
                uint32_t count = static_cast<uint32_t>(val.values.size());
                result.insert(result.end(),
                             reinterpret_cast<const uint8_t*>(&count),
                             reinterpret_cast<const uint8_t*>(&count) + sizeof(count));

                for (const auto& elem : val.values) {
                    if (elem) {
                        auto elem_data = elem->serialize();
                        result.insert(result.end(), elem_data.begin(), elem_data.end());
                    } else {
                        // Null element: serialize as null_value with empty name
                        kcenon::container::value null_elem("");
                        auto null_data = null_elem.serialize();
                        result.insert(result.end(), null_data.begin(), null_data.end());
                    }
                }
            }
        }, data);
    }

    std::vector<uint8_t> value::serialize() const {
        std::shared_lock lock(mutex_);
        read_count_.fetch_add(1, std::memory_order_relaxed);

        std::vector<uint8_t> result;
        result.reserve(sizeof(uint32_t) + name_.size() + 1 + 16);

        // Header: [name_length:4][name:UTF-8][type:1]
        uint32_t name_len = static_cast<uint32_t>(name_.size());
        result.insert(result.end(),
                     reinterpret_cast<const uint8_t*>(&name_len),
                     reinterpret_cast<const uint8_t*>(&name_len) + sizeof(name_len));
        result.insert(result.end(), name_.begin(), name_.end());

        // Type byte: use value_types enum value (0-15)
        uint8_t type_byte = static_cast<uint8_t>(data_.index());
        result.push_back(type_byte);

        // Data: type-specific serialization under the same lock (no TOCTOU)
        serialize_data_unlocked(result, data_);

        return result;
    }

    bool value::deserialize_data(value& result,
                                 value_types type,
                                 std::span<const uint8_t> data,
                                 size_t& offset) {
        detail::deserialization_guard guard;
        if (!guard.active()) return false;

        switch (type) {
            case value_types::null_value:
                result.data_.emplace<0>();  // null is at index 0
                return true;

            case value_types::bool_value:
                if (offset >= data.size()) return false;
                result.data_ = (data[offset++] != 0);
                return true;

            case value_types::short_value: {
                if (offset + sizeof(int16_t) > data.size()) return false;
                int16_t value;
                std::memcpy(&value, data.data() + offset, sizeof(value));
                offset += sizeof(value);
                result.data_ = value;
                return true;
            }

            case value_types::ushort_value: {
                if (offset + sizeof(uint16_t) > data.size()) return false;
                uint16_t value;
                std::memcpy(&value, data.data() + offset, sizeof(value));
                offset += sizeof(value);
                result.data_ = value;
                return true;
            }

            case value_types::int_value: {
                if (offset + sizeof(int32_t) > data.size()) return false;
                int32_t value;
                std::memcpy(&value, data.data() + offset, sizeof(value));
                offset += sizeof(value);
                result.data_ = value;
                return true;
            }

            case value_types::uint_value: {
                if (offset + sizeof(uint32_t) > data.size()) return false;
                uint32_t value;
                std::memcpy(&value, data.data() + offset, sizeof(value));
                offset += sizeof(value);
                result.data_ = value;
                return true;
            }

            case value_types::long_value: {
                // Match the fundamental type and native width used by serialize_data.
                if (offset + sizeof(long) > data.size()) return false;
                long value;
                std::memcpy(&value, data.data() + offset, sizeof(value));
                offset += sizeof(value);
                result.data_ = value;
                return true;
            }

            case value_types::llong_value: {
                // Match the fundamental type and native width used by serialize_data.
                if (offset + sizeof(long long) > data.size()) return false;
                long long value;
                std::memcpy(&value, data.data() + offset, sizeof(value));
                offset += sizeof(value);
                result.data_ = value;
                return true;
            }

            case value_types::ulong_value: {
                // Match the fundamental type and native width used by serialize_data.
                if (offset + sizeof(unsigned long) > data.size()) return false;
                unsigned long value;
                std::memcpy(&value, data.data() + offset, sizeof(value));
                offset += sizeof(value);
                result.data_ = value;
                return true;
            }

            case value_types::ullong_value: {
                // Match the fundamental type and native width used by serialize_data.
                if (offset + sizeof(unsigned long long) > data.size()) return false;
                unsigned long long value;
                std::memcpy(&value, data.data() + offset, sizeof(value));
                offset += sizeof(value);
                result.data_ = value;
                return true;
            }

            case value_types::float_value: {
                if (offset + sizeof(float) > data.size()) return false;
                float value;
                std::memcpy(&value, data.data() + offset, sizeof(value));
                offset += sizeof(value);
                result.data_ = value;
                return true;
            }

            case value_types::double_value: {
                if (offset + sizeof(double) > data.size()) return false;
                double value;
                std::memcpy(&value, data.data() + offset, sizeof(value));
                offset += sizeof(value);
                result.data_ = value;
                return true;
            }

            case value_types::bytes_value: {
                if (offset + sizeof(uint32_t) > data.size()) return false;
                uint32_t size;
                std::memcpy(&size, data.data() + offset, sizeof(size));
                offset += sizeof(size);
                if (offset + size > data.size()) return false;
                std::vector<uint8_t> bytes(data.begin() + offset,
                                          data.begin() + offset + size);
                offset += size;
                result.data_ = std::move(bytes);
                return true;
            }

            case value_types::string_value: {
                if (offset + sizeof(uint32_t) > data.size()) return false;
                uint32_t size;
                std::memcpy(&size, data.data() + offset, sizeof(size));
                offset += sizeof(size);
                if (offset + size > data.size()) return false;
                std::string str(data.begin() + offset, data.begin() + offset + size);
                offset += size;
                result.data_ = std::move(str);
                return true;
            }

            case value_types::container_value: {
                if (offset + sizeof(uint32_t) > data.size()) return false;
                uint32_t size;
                std::memcpy(&size, data.data() + offset, sizeof(size));
                offset += sizeof(size);
                if (size == 0) {
                    result.data_ = std::shared_ptr<thread_safe_container>(nullptr);
                    return true;
                }
                if (offset + size > data.size()) return false;
                std::vector<uint8_t> container_data(data.begin() + offset,
                                                    data.begin() + offset + size);
                offset += size;
                auto container = thread_safe_container::deserialize(container_data);
                if (!container) return false;
                result.data_ = container;
                return true;
            }

            case value_types::array_value: {
                if (offset + sizeof(uint32_t) > data.size()) return false;
                uint32_t count;
                std::memcpy(&count, data.data() + offset, sizeof(count));
                offset += sizeof(count);

                // Every child needs at least a name length and a type byte.
                // Validate before reserve() to reject impossible allocations.
                constexpr size_t minimum_value_size = sizeof(uint32_t) + sizeof(uint8_t);
                if (count > (data.size() - offset) / minimum_value_size) return false;

                array_variant arr;
                arr.values.reserve(count);

                for (uint32_t i = 0; i < count; ++i) {
                    auto elem = deserialize_at(data, offset);
                    if (!elem) return false;

                    arr.values.push_back(std::make_shared<value>(std::move(*elem)));
                }

                result.data_ = std::move(arr);
                return true;
            }

            default:
                return false;
        }
    }

    std::optional<value> value::deserialize_at(std::span<const uint8_t> data,
                                               size_t& offset) {
        if (offset > data.size() || data.size() - offset < sizeof(uint32_t) + 1) {
            return std::nullopt;  // Too small: need at least name_len + type
        }

        // Read name length
        uint32_t name_len;
        std::memcpy(&name_len, data.data() + offset, sizeof(name_len));
        offset += sizeof(name_len);

        if (name_len > data.size() - offset - 1) {
            return std::nullopt;  // Invalid name length
        }

        // Read name
        std::string name(reinterpret_cast<const char*>(data.data() + offset), name_len);
        offset += name_len;

        // Read type byte
        uint8_t type_byte = data[offset++];
        value_types type = static_cast<value_types>(type_byte);

        // Validate type range
        if (type_byte > 15) {
            return std::nullopt;  // Invalid type
        }

        // Create result with name
        kcenon::container::value result(name);

        // Deserialize data based on type (advances offset by exact bytes consumed)
        if (!deserialize_data(result, type, data, offset)) {
            return std::nullopt;
        }

        return result;
    }

    std::optional<value> value::deserialize(std::span<const uint8_t> data) {
        size_t offset = 0;
        return deserialize_at(data, offset);
    }

    std::optional<value> value::deserialize(const std::vector<uint8_t>& data) {
        return deserialize(std::span<const uint8_t>(data));
    }

    bool value::operator==(const value& other) const {
        if (this == &other) return true;
        std::scoped_lock lock(mutex_, other.mutex_);
        return name_ == other.name_ && data_ == other.data_;
    }

    bool value::operator<(const value& other) const {
        if (this == &other) return false;
        std::scoped_lock lock(mutex_, other.mutex_);
        if (name_ != other.name_) return name_ < other.name_;
        return data_ < other.data_;
    }

} // namespace kcenon::container
