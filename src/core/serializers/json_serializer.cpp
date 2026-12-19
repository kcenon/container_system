// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

#include <kcenon/container/serializers/json_serializer.h>
#include <kcenon/container/container.h>
#include <kcenon/container/error_codes.h>
#include <kcenon/container/variant_helpers.h>

#include <charconv>
#include <cstdio>
#include <shared_mutex>

namespace kcenon::container
{

namespace
{
	void append_json_escaped(std::string& out, std::string_view input)
	{
		for (char c : input)
		{
			switch (c)
			{
			case '"':
				out.append("\\\"");
				break;
			case '\\':
				out.append("\\\\");
				break;
			case '\b':
				out.append("\\b");
				break;
			case '\f':
				out.append("\\f");
				break;
			case '\n':
				out.append("\\n");
				break;
			case '\r':
				out.append("\\r");
				break;
			case '\t':
				out.append("\\t");
				break;
			default:
				if (static_cast<unsigned char>(c) < 0x20)
				{
					char buf[8];
					std::snprintf(buf, sizeof(buf), "\\u%04x",
								  static_cast<unsigned char>(c));
					out.append(buf);
				}
				else
				{
					out.push_back(c);
				}
				break;
			}
		}
	}

	void append_int_json(std::string& out, long long v)
	{
		char buf[32];
		auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), v);
		if (ec == std::errc{})
		{
			out.append(buf, static_cast<size_t>(ptr - buf));
		}
	}

	void append_uint_json(std::string& out, unsigned long long v)
	{
		char buf[32];
		auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), v);
		if (ec == std::errc{})
		{
			out.append(buf, static_cast<size_t>(ptr - buf));
		}
	}

	void append_json_value(std::string& out, const optimized_value& u)
	{
		if (u.type == value_types::string_value)
		{
			out.push_back('"');
			append_json_escaped(out, std::get<std::string>(u.data));
			out.push_back('"');
			return;
		}
		if (u.type == value_types::bytes_value)
		{
			out.append("\"\"");
			return;
		}

		switch (u.type)
		{
		case value_types::null_value:
			break;
		case value_types::bool_value:
			out.append(std::get<bool>(u.data) ? "true" : "false");
			break;
		case value_types::short_value:
			append_int_json(out, std::get<short>(u.data));
			break;
		case value_types::ushort_value:
			append_uint_json(out, std::get<unsigned short>(u.data));
			break;
		case value_types::int_value:
			append_int_json(out, std::get<int>(u.data));
			break;
		case value_types::uint_value:
			append_uint_json(out, std::get<unsigned int>(u.data));
			break;
		case value_types::long_value:
			append_int_json(out, std::get<long>(u.data));
			break;
		case value_types::ulong_value:
			append_uint_json(out, std::get<unsigned long>(u.data));
			break;
		case value_types::llong_value:
			append_int_json(out, std::get<long long>(u.data));
			break;
		case value_types::ullong_value:
			append_uint_json(out, std::get<unsigned long long>(u.data));
			break;
		case value_types::float_value:
			out.append(std::to_string(std::get<float>(u.data)));
			break;
		case value_types::double_value:
			out.append(std::to_string(std::get<double>(u.data)));
			break;
		default:
			break;
		}
	}
} // anonymous namespace

#if CONTAINER_HAS_RESULT
kcenon::common::Result<std::vector<uint8_t>>
json_serializer::serialize(const value_container& container) const noexcept
{
	try
	{
		auto str = serialize_to_string(container);
		return kcenon::common::ok(std::vector<uint8_t>(str.begin(), str.end()));
	}
	catch (const std::bad_alloc&)
	{
		return kcenon::common::Result<std::vector<uint8_t>>(
			kcenon::common::error_info{
				error_codes::memory_allocation_failed,
				"Memory allocation failed during JSON serialization",
				"json_serializer"});
	}
	catch (const std::exception& e)
	{
		return kcenon::common::Result<std::vector<uint8_t>>(
			kcenon::common::error_info{
				error_codes::serialization_failed,
				std::string("JSON serialization failed: ") + e.what(),
				"json_serializer"});
	}
}

std::string json_serializer::serialize_to_string(const value_container& container) const
{
	std::shared_lock<std::shared_mutex> lock(container.mutex_);

	size_t est_size = 160 + container.optimized_units_.size() * 48;
	for (const auto& u : container.optimized_units_)
	{
		est_size += u.name.size();
		if (u.type == value_types::string_value)
		{
			est_size += std::get<std::string>(u.data).size();
		}
	}

	std::string result;
	result.reserve(est_size);

	result.append("{\"header\":{");
	if (container.message_type_ != "data_container")
	{
		result.append("\"target_id\":\"");
		append_json_escaped(result, container.target_id_);
		result.append("\",\"target_sub_id\":\"");
		append_json_escaped(result, container.target_sub_id_);
		result.append("\",\"source_id\":\"");
		append_json_escaped(result, container.source_id_);
		result.append("\",\"source_sub_id\":\"");
		append_json_escaped(result, container.source_sub_id_);
		result.append("\",");
	}
	result.append("\"message_type\":\"");
	append_json_escaped(result, container.message_type_);
	result.append("\",\"version\":\"");
	append_json_escaped(result, container.version_);
	result.append("\"},\"values\":{");

	bool first = true;
	for (const auto& u : container.optimized_units_)
	{
		if (!first)
		{
			result.push_back(',');
		}
		result.push_back('"');
		append_json_escaped(result, u.name);
		result.append("\":");
		append_json_value(result, u);
		first = false;
	}
	result.append("}}");

	return result;
}
#endif

} // namespace kcenon::container
