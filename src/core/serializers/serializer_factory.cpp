// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

#include <kcenon/container/serializers/serializer_factory.h>
#include <kcenon/container/serializers/binary_serializer.h>
#include <kcenon/container/serializers/json_serializer.h>
#include <kcenon/container/serializers/xml_serializer.h>
#include <kcenon/container/serializers/msgpack_serializer.h>

namespace kcenon::container
{

std::unique_ptr<serializer_strategy>
serializer_factory::create(serialization_format fmt) noexcept
{
	try
	{
		switch (fmt)
		{
			case serialization_format::binary:
				return std::make_unique<binary_serializer>();

			case serialization_format::json:
				return std::make_unique<json_serializer>();

			case serialization_format::xml:
				return std::make_unique<xml_serializer>();

			case serialization_format::msgpack:
				return std::make_unique<msgpack_serializer>();

			case serialization_format::auto_detect:
			case serialization_format::unknown:
			default:
				return nullptr;
		}
	}
	catch (const std::bad_alloc&)
	{
		return nullptr;
	}
}

bool serializer_factory::is_supported(serialization_format fmt) noexcept
{
	switch (fmt)
	{
		case serialization_format::binary:
		case serialization_format::json:
		case serialization_format::xml:
		case serialization_format::msgpack:
			return true;

		case serialization_format::auto_detect:
		case serialization_format::unknown:
		default:
			return false;
	}
}

} // namespace kcenon::container
