/**
 * @file fuzz_msgpack_deserialize.cpp
 * @brief Fuzz target for MessagePack deserialization (msgpack_decoder & value_container)
 */

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include <kcenon/container/container.h>
#include <kcenon/container/msgpack.h>

using namespace kcenon::container;

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    std::vector<uint8_t> input(data, data + size);

    try {
        // 1. Exercise low-level msgpack_decoder token peeking/reading
        msgpack_decoder decoder(input);
        int steps = 0;
        while (!decoder.eof() && steps < 256) {
            ++steps;
            auto t = decoder.peek_type();
            switch (t) {
                case msgpack_type::nil:
                    (void)decoder.read_nil();
                    break;
                case msgpack_type::boolean:
                    (void)decoder.read_bool();
                    break;
                case msgpack_type::positive_int:
                    (void)decoder.read_uint();
                    break;
                case msgpack_type::negative_int:
                    (void)decoder.read_int();
                    break;
                case msgpack_type::float32:
                    (void)decoder.read_float();
                    break;
                case msgpack_type::float64:
                    (void)decoder.read_double();
                    break;
                case msgpack_type::str:
                    (void)decoder.read_string();
                    break;
                case msgpack_type::bin:
                    (void)decoder.read_binary();
                    break;
                case msgpack_type::array:
                    (void)decoder.read_array_header();
                    break;
                case msgpack_type::map:
                    (void)decoder.read_map_header();
                    break;
                default:
                    steps = 256;
                    break;
            }
        }
    } catch (const std::exception&) {
    } catch (...) {
    }

#if CONTAINER_HAS_COMMON_RESULT
    try {
        // 2. Exercise value_container MessagePack deserialization
        auto container = std::make_shared<value_container>();
        auto res = container->deserialize(
            std::span<const uint8_t>(data, size),
            value_container::serialization_format::msgpack);
        if (res.is_ok()) {
            (void)container->serialize(value_container::serialization_format::msgpack);
        }
    } catch (const std::exception&) {
    } catch (...) {
    }
#endif

    return 0;
}
