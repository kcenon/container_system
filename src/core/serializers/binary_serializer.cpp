// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

#include <kcenon/container/serializers/binary_serializer.h>
#include <kcenon/container/container.h>
#include <kcenon/container/error_codes.h>

#include <shared_mutex>

namespace kcenon::container
{

#if CONTAINER_HAS_RESULT
kcenon::common::Result<std::vector<uint8_t>>
binary_serializer::serialize(const value_container& container) const noexcept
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
				"Memory allocation failed during binary serialization",
				"binary_serializer"});
	}
	catch (const std::exception& e)
	{
		return kcenon::common::Result<std::vector<uint8_t>>(
			kcenon::common::error_info{
				error_codes::serialization_failed,
				std::string("Binary serialization failed: ") + e.what(),
				"binary_serializer"});
	}
}

std::string binary_serializer::serialize_to_string(const value_container& container) const
{
	std::shared_lock<std::shared_mutex> lock(container.mutex_);

	std::string result;
	result.reserve(160 + container.estimate_datas_size_unlocked());

	result.append("@header={{");
	if (container.message_type_ != "data_container")
	{
		result.append("[1,");
		result.append(container.target_id_);
		result.append("];[2,");
		result.append(container.target_sub_id_);
		result.append("];[3,");
		result.append(container.source_id_);
		result.append("];[4,");
		result.append(container.source_sub_id_);
		result.append("];");
	}
	result.append("[5,");
	result.append(container.message_type_);
	result.append("];[6,");
	result.append(container.version_);
	result.append("];}};");

	container.append_datas_unlocked(result);
	return result;
}
#endif

} // namespace kcenon::container
