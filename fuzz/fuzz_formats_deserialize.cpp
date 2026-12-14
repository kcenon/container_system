/**
 * @file fuzz_formats_deserialize.cpp
 * @brief Fuzz target for JSON, XML, binary, and auto-detect container deserialization
 */

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <kcenon/container/container.h>
#include <kcenon/container/messaging/message_container.h>

using namespace kcenon::container;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::vector<uint8_t> vec(data, data + size);
    std::span<const uint8_t> bytes(vec);
    std::string_view text(reinterpret_cast<const char*>(data), size);

    try {
        (void)value_container::detect_format(vec);
        (void)value_container::detect_format(text);
    } catch (const std::exception&) {
    } catch (...) {
    }

#if CONTAINER_HAS_COMMON_RESULT
    const value_container::serialization_format formats[] = {
        value_container::serialization_format::json,
        value_container::serialization_format::xml,
        value_container::serialization_format::binary,
        value_container::serialization_format::auto_detect,
    };

    for (auto fmt : formats) {
        try {
            auto container = std::make_shared<value_container>();
            auto res = container->deserialize(bytes, fmt);
            if (res.is_ok()) {
                (void)container->serialize(fmt == value_container::serialization_format::auto_detect
                                               ? value_container::serialization_format::binary
                                               : fmt);
            }
        } catch (const std::exception&) {
        } catch (...) {
        }
    }

    try {
        auto container = std::make_shared<value_container>();
        (void)container->deserialize(text);
    } catch (const std::exception&) {
    } catch (...) {
    }
#endif

    try {
        auto msg = message_container::deserialize_binary(vec);
        if (msg) {
            (void)msg->serialize_binary();
        }
    } catch (const std::exception&) {
    } catch (...) {
    }

    return 0;
}
