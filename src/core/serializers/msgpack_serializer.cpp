// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

#include <kcenon/container/serializers/msgpack_serializer.h>
#include <kcenon/container/container.h>
#include <kcenon/container/error_codes.h>
#include <kcenon/container/msgpack.h>

#include <shared_mutex>

namespace kcenon::container
{

#if CONTAINER_HAS_RESULT

namespace
{
	template<typename EncodeFn>
	void write_variant_to_encoder(msgpack_encoder& encoder,
								  value_types type,
								  const value_variant& data,
								  EncodeFn&& encode_nested)
	{
		switch (type)
		{
		case value_types::null_value:
			encoder.write_nil();
			break;

		case value_types::bool_value:
			encoder.write_bool(std::get<bool>(data));
			break;

		case value_types::short_value:
			encoder.write_int(std::get<short>(data));
			break;

		case value_types::ushort_value:
			encoder.write_uint(std::get<unsigned short>(data));
			break;

		case value_types::int_value:
			encoder.write_int(std::get<int>(data));
			break;

		case value_types::uint_value:
			encoder.write_uint(std::get<unsigned int>(data));
			break;

		case value_types::long_value:
			encoder.write_int(std::get<long>(data));
			break;

		case value_types::ulong_value:
			encoder.write_uint(std::get<unsigned long>(data));
			break;

		case value_types::llong_value:
			encoder.write_int(std::get<long long>(data));
			break;

		case value_types::ullong_value:
			encoder.write_uint(std::get<unsigned long long>(data));
			break;

		case value_types::float_value:
			encoder.write_float(std::get<float>(data));
			break;

		case value_types::double_value:
			encoder.write_double(std::get<double>(data));
			break;

		case value_types::string_value:
			encoder.write_string(std::get<std::string>(data));
			break;

		case value_types::bytes_value:
			encoder.write_binary(std::get<std::vector<uint8_t>>(data));
			break;

		case value_types::container_value:
			{
				const auto& nested = std::get<std::shared_ptr<value_container>>(data);
				if (nested)
				{
					encoder.write_binary(encode_nested(*nested));
				}
				else
				{
					encoder.write_nil();
				}
			}
			break;

		case value_types::array_value:
			{
				const auto& arr = std::get<std::shared_ptr<array_values>>(data);
				if (arr && !arr->items.empty())
				{
					encoder.write_array_header(static_cast<uint32_t>(arr->items.size()));
					for (const auto& item : arr->items)
					{
						write_variant_to_encoder(
							encoder,
							static_cast<value_types>(item.index()),
							item,
							encode_nested);
					}
				}
				else
				{
					encoder.write_array_header(0);
				}
			}
			break;

		default:
			encoder.write_nil();
			break;
		}
	}
} // anonymous namespace

std::vector<uint8_t> msgpack_serializer::serialize_container_impl(
	const value_container& container, size_t depth)
{
	constexpr size_t kMaxDepth = 64;
	if (depth >= kMaxDepth)
	{
		throw std::runtime_error("Maximum container nesting depth exceeded during MessagePack serialization");
	}

	std::shared_lock<std::shared_mutex> lock(container.mutex_);

	msgpack_encoder encoder;

	size_t est = 160 + container.optimized_units_.size() * 32;
	for (const auto& unit : container.optimized_units_)
	{
		est += unit.name.size();
		if (unit.type == value_types::string_value)
		{
			est += std::get<std::string>(unit.data).size();
		}
		else if (unit.type == value_types::bytes_value)
		{
			est += std::get<std::vector<uint8_t>>(unit.data).size();
		}
	}
	encoder.reserve(est);

	// Outer map with 2 entries ("header", "values")
	encoder.write_map_header(2);
	encoder.write_string("header");

	const bool has_routing = (container.message_type_ != "data_container");
	const size_t header_count = has_routing ? 6 : 2;
	encoder.write_map_header(header_count);

	if (has_routing)
	{
		encoder.write_string("target_id");
		encoder.write_string(container.target_id_);

		encoder.write_string("target_sub_id");
		encoder.write_string(container.target_sub_id_);

		encoder.write_string("source_id");
		encoder.write_string(container.source_id_);

		encoder.write_string("source_sub_id");
		encoder.write_string(container.source_sub_id_);
	}

	encoder.write_string("message_type");
	encoder.write_string(container.message_type_);

	encoder.write_string("version");
	encoder.write_string(container.version_);

	encoder.write_string("values");
	encoder.write_map_header(container.optimized_units_.size());

	auto encode_nested = [depth, &container](const value_container& nested) -> std::vector<uint8_t> {
		if (&nested == &container)
		{
			throw std::runtime_error("Circular container reference detected during MessagePack serialization");
		}
		return serialize_container_impl(nested, depth + 1);
	};

	for (const auto& unit : container.optimized_units_)
	{
		encoder.write_string(unit.name);
		write_variant_to_encoder(encoder, unit.type, unit.data, encode_nested);
	}

	return encoder.finish();
}

kcenon::common::Result<std::vector<uint8_t>>
msgpack_serializer::serialize(const value_container& container) const noexcept
{
	try
	{
		auto data = serialize_container_impl(container, 0);
		return kcenon::common::ok(std::move(data));
	}
	catch (const std::bad_alloc&)
	{
		return kcenon::common::Result<std::vector<uint8_t>>(
			kcenon::common::error_info{
				error_codes::memory_allocation_failed,
				"Memory allocation failed during MessagePack serialization",
				"msgpack_serializer"});
	}
	catch (const std::exception& e)
	{
		return kcenon::common::Result<std::vector<uint8_t>>(
			kcenon::common::error_info{
				error_codes::serialization_failed,
				std::string("MessagePack serialization failed: ") + e.what(),
				"msgpack_serializer"});
	}
}
#endif

} // namespace kcenon::container
