// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
// Copyright (c) 2021, 🍀☀🌕🌥 🌊
// See the LICENSE file in the project root for full license information.

#include <kcenon/container/container.h>

#include "utilities/core/formatter.h"
#include "utilities/core/convert_string.h"

#include <kcenon/container/value_types.h>
#include <kcenon/container/internal/value.h>
#include <kcenon/container/internal/pool_allocator.h>
#include <kcenon/container/serializers/serializer_factory.h>
#include <kcenon/container/serializers/binary_serializer.h>
#include <kcenon/container/serializers/json_serializer.h>
#include <kcenon/container/serializers/xml_serializer.h>
#include <kcenon/container/serializers/msgpack_serializer.h>
// Legacy value includes removed - using variant-based storage only

#include <fcntl.h>
#include <wchar.h>

#include <cctype>
#include <cerrno>
#include <charconv>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <type_traits>
#include <unordered_set>

namespace kcenon::container
{
	namespace
	{
		constexpr size_t next_power_of_two(size_t n) noexcept
		{
			size_t p = 1;
			while (p < n) {
				p <<= 1;
			}
			return p;
		}

		[[nodiscard]] inline bool is_word_char(char c) noexcept
		{
			const unsigned char uc = static_cast<unsigned char>(c);
			return std::isalnum(uc) != 0 || c == '_';
		}

		[[nodiscard]] inline bool is_word_token(std::string_view sv) noexcept
		{
			if (sv.empty()) {
				return false;
			}
			for (char c : sv) {
				if (!is_word_char(c)) {
					return false;
				}
			}
			return true;
		}

		[[nodiscard]] inline size_t skip_ws(std::string_view sv, size_t pos) noexcept
		{
			while (pos < sv.size() && std::isspace(static_cast<unsigned char>(sv[pos])) != 0) {
				++pos;
			}
			return pos;
		}

		[[nodiscard]] inline std::string_view trim_ascii_spaces(std::string_view sv) noexcept
		{
			const size_t start = sv.find_first_not_of(' ');
			if (start == std::string_view::npos) {
				return {};
			}
			const size_t end = sv.find_last_not_of(' ');
			return sv.substr(start, end - start + 1);
		}

		[[nodiscard]] inline std::string_view strip_newlines_if_needed(
			std::string_view sv, std::string& scratch)
		{
			if (sv.find_first_of("\r\n") == std::string_view::npos) {
				return sv;
			}
			scratch.clear();
			scratch.reserve(sv.size());
			for (char c : sv) {
				if (c != '\r' && c != '\n') {
					scratch.push_back(c);
				}
			}
			return scratch;
		}

		bool find_tagged_section(std::string_view sv,
								 std::string_view tag,
								 size_t search_from,
								 std::string_view& full_match,
								 std::string_view& inner_view) noexcept
		{
			const size_t tag_pos = sv.find(tag, search_from);
			if (tag_pos == std::string_view::npos) {
				return false;
			}

			size_t p = skip_ws(sv, tag_pos + tag.size());
			if (p >= sv.size() || sv[p] != '{') {
				return false;
			}

			const bool double_brace = (p + 1 < sv.size() && sv[p + 1] == '{');
			const size_t open_braces = double_brace ? 2 : 1;
			p += open_braces;

			const size_t content_start = p;
			size_t close_pos = std::string_view::npos;
			size_t depth = open_braces;

			for (size_t i = content_start; i < sv.size(); ++i) {
				if (sv[i] == '{') {
					++depth;
				} else if (sv[i] == '}') {
					if (depth > 0) {
						--depth;
						if (depth == 0 && i + 1 < sv.size() && sv[i + 1] == ';') {
							close_pos = i + 1 - open_braces;
							break;
						}
					}
				}
			}

			if (close_pos == std::string_view::npos) {
				const std::string_view closer = double_brace ? "}};" : "};";
				const size_t found = (tag == "@data=")
					? sv.rfind(closer)
					: sv.find(closer, content_start);
				if (found == std::string_view::npos || found < content_start) {
					return false;
				}
				close_pos = found;
			}

			const size_t semi_pos = close_pos + open_braces;
			size_t inner_start = skip_ws(sv, content_start);
			size_t inner_end = close_pos;
			while (inner_end > inner_start &&
				   std::isspace(static_cast<unsigned char>(sv[inner_end - 1])) != 0) {
				--inner_end;
			}

			full_match = sv.substr(tag_pos, (semi_pos + 1) - tag_pos);
			inner_view = sv.substr(inner_start, inner_end - inner_start);
			return true;
		}

		template<typename Callback>
		void for_each_data_item(std::string_view inner, Callback&& cb)
		{
			size_t pos = 0;
			while (pos < inner.size()) {
				const size_t item_start = inner.find('[', pos);
				if (item_start == std::string_view::npos) {
					break;
				}

				const size_t comma1 = inner.find(',', item_start + 1);
				if (comma1 == std::string_view::npos) {
					break;
				}
				const std::string_view name_sv =
					inner.substr(item_start + 1, comma1 - (item_start + 1));
				if (!is_word_token(name_sv)) {
					pos = item_start + 1;
					continue;
				}

				const size_t type_start = skip_ws(inner, comma1 + 1);
				const size_t comma2 = inner.find(',', type_start);
				if (comma2 == std::string_view::npos) {
					break;
				}
				const std::string_view type_sv =
					inner.substr(type_start, comma2 - type_start);
				if (!is_word_token(type_sv)) {
					pos = item_start + 1;
					continue;
				}

				const size_t val_start = skip_ws(inner, comma2 + 1);
				const value_types vt = get_type_from_string(type_sv);

				size_t end_pos = std::string_view::npos;
				if (vt == value_types::container_value) {
					size_t bracket_depth = 1;
					for (size_t i = val_start; i < inner.size(); ++i) {
						if (inner[i] == '[') {
							++bracket_depth;
						} else if (inner[i] == ']') {
							if (bracket_depth > 0) {
								--bracket_depth;
								if (bracket_depth == 0 && i + 1 < inner.size() &&
									inner[i + 1] == ';') {
									end_pos = i;
									break;
								}
							}
						}
					}
				}
				if (end_pos == std::string_view::npos) {
					end_pos = inner.find("];", val_start);
				}
				if (end_pos == std::string_view::npos) {
					break;
				}

				const std::string_view val_sv = inner.substr(val_start, end_pos - val_start);
				if (!cb(name_sv, vt, val_sv)) {
					return;
				}
				pos = end_pos + 2;
			}
		}

		template<typename T>
		[[nodiscard]] bool parse_integral_sv(std::string_view sv, T& out) noexcept
		{
			while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())) != 0) {
				sv.remove_suffix(1);
			}
			if (sv.empty()) {
				return false;
			}
			const char* begin = sv.data();
			const char* end = begin + sv.size();
			auto [ptr, ec] = std::from_chars(begin, end, out);
			return ec == std::errc{} && ptr == end;
		}

		template<typename T>
		concept has_float_from_chars = requires(const char* a, const char* b, T& v) {
			std::from_chars(a, b, v);
		};

		template<typename T>
		[[nodiscard]] bool parse_float_sv(std::string_view sv, T& out)
		{
			while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back())) != 0) {
				sv.remove_suffix(1);
			}
			if (sv.empty()) {
				return false;
			}
			if constexpr (has_float_from_chars<T>) {
				const char* begin = sv.data();
				const char* end = begin + sv.size();
				auto [ptr, ec] = std::from_chars(begin, end, out);
				return ec == std::errc{} && ptr == end;
			} else {
				if (std::isspace(static_cast<unsigned char>(sv.front())) != 0) {
					return false;
				}
				char stack_buf[128];
				std::string heap_buf;
				const char* cstr = stack_buf;
				if (sv.size() < sizeof(stack_buf)) {
					std::memcpy(stack_buf, sv.data(), sv.size());
					stack_buf[sv.size()] = '\0';
				} else {
					heap_buf.assign(sv);
					cstr = heap_buf.c_str();
				}
				errno = 0;
				char* endptr = nullptr;
				T parsed{};
				if constexpr (std::is_same_v<T, float>) {
					parsed = std::strtof(cstr, &endptr);
				} else if constexpr (std::is_same_v<T, double>) {
					parsed = std::strtod(cstr, &endptr);
				} else {
					parsed = std::strtold(cstr, &endptr);
				}
				if (errno == ERANGE || endptr != cstr + sv.size()) {
					return false;
				}
				out = parsed;
				return true;
			}
		}

		void append_int_to(std::string& out, long long v)
		{
			char buf[32];
			auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), v);
			if (ec == std::errc{}) {
				out.append(buf, static_cast<size_t>(ptr - buf));
			}
		}

		void append_uint_to(std::string& out, unsigned long long v)
		{
			char buf[32];
			auto [ptr, ec] = std::to_chars(buf, buf + sizeof(buf), v);
			if (ec == std::errc{}) {
				out.append(buf, static_cast<size_t>(ptr - buf));
			}
		}

		void append_variant_text(std::string& out, const value_variant& var, value_types type)
		{
			switch (type) {
			case value_types::null_value:
				break;
			case value_types::bool_value:
				out.append(std::get<bool>(var) ? "true" : "false");
				break;
			case value_types::short_value:
				append_int_to(out, std::get<short>(var));
				break;
			case value_types::ushort_value:
				append_uint_to(out, std::get<unsigned short>(var));
				break;
			case value_types::int_value:
				append_int_to(out, std::get<int>(var));
				break;
			case value_types::uint_value:
				append_uint_to(out, std::get<unsigned int>(var));
				break;
			case value_types::long_value:
				append_int_to(out, std::get<long>(var));
				break;
			case value_types::ulong_value:
				append_uint_to(out, std::get<unsigned long>(var));
				break;
			case value_types::llong_value:
				append_int_to(out, std::get<long long>(var));
				break;
			case value_types::ullong_value:
				append_uint_to(out, std::get<unsigned long long>(var));
				break;
			case value_types::float_value:
				out.append(std::to_string(std::get<float>(var)));
				break;
			case value_types::double_value:
				out.append(std::to_string(std::get<double>(var)));
				break;
			case value_types::string_value:
				out.append(std::get<std::string>(var));
				break;
			default:
				break;
			}
		}
	} // namespace
	// Use integer constants instead of string_view to ensure cross-platform compatibility
	// with fmt library formatting. Linux fmt has issues with string_view arguments.
	inline constexpr int TARGET_ID = 1;
	inline constexpr int TARGET_SUB_ID = 2;
	inline constexpr int SOURCE_ID = 3;
	inline constexpr int SOURCE_SUB_ID = 4;
	inline constexpr int MESSAGE_TYPE = 5;
	inline constexpr int MESSAGE_VERSION = 6;

	using namespace utility_module;

	value_container::value_container()
		: parsed_data_(true)
		, changed_data_(false)
		, data_string_("@data={{}};")
		, source_id_("")
		, source_sub_id_("")
		, target_id_("")
		, target_sub_id_("")
		, message_type_("data_container")
		, version_("1.0.0.0")
	{
	}

	value_container::value_container(const std::string& data_str,
									 bool parse_only_header)
		: value_container()
	{
		// Enable zero-copy mode: store shared pointer to original data
		// This allows lazy parsing and reduces memory copies
		if (parse_only_header)
		{
			raw_data_ptr_ = std::make_shared<const std::string>(data_str);
			zero_copy_mode_ = true;
		}
		deserialize(data_str, parse_only_header);
	}

	value_container::value_container(const std::vector<uint8_t>& data_array,
									 bool parse_only_header)
		: value_container()
	{
		// Enable zero-copy mode: convert to string and store shared pointer
		if (parse_only_header)
		{
			std::string data_str(data_array.begin(), data_array.end());
			raw_data_ptr_ = std::make_shared<const std::string>(std::move(data_str));
			zero_copy_mode_ = true;
			deserialize_impl(std::string_view(*raw_data_ptr_), true);
			return;
		}
		deserialize(data_array, parse_only_header);
	}

	value_container::value_container(const value_container& other)
		: value_container()
	{
		if (metrics_manager::is_enabled())
		{
			metrics_manager::get().operations.copies.fetch_add(1, std::memory_order_relaxed);
		}
		std::shared_lock<std::shared_mutex> lock(other.mutex_);
		parsed_data_ = other.parsed_data_;
		changed_data_ = other.changed_data_;
		data_string_ = other.data_string_;
		raw_data_ptr_ = other.raw_data_ptr_;
		zero_copy_mode_ = other.zero_copy_mode_;
		source_id_ = other.source_id_;
		source_sub_id_ = other.source_sub_id_;
		target_id_ = other.target_id_;
		target_sub_id_ = other.target_sub_id_;
		message_type_ = other.message_type_;
		version_ = other.version_;
		optimized_units_ = other.optimized_units_;
		use_soo_ = other.use_soo_;
		heap_allocations_.store(
			other.heap_allocations_.load(std::memory_order_relaxed),
			std::memory_order_relaxed);
		stack_allocations_.store(
			other.stack_allocations_.load(std::memory_order_relaxed),
			std::memory_order_relaxed);
		validation_errors_ = other.validation_errors_;
	}

	value_container::value_container(const value_container& other,
									 bool parse_only_header)
		: value_container()
	{
		if (metrics_manager::is_enabled())
		{
			metrics_manager::get().operations.copies.fetch_add(1, std::memory_order_relaxed);
		}
		std::shared_lock<std::shared_mutex> lock(other.mutex_);
		source_id_ = other.source_id_;
		source_sub_id_ = other.source_sub_id_;
		target_id_ = other.target_id_;
		target_sub_id_ = other.target_sub_id_;
		message_type_ = other.message_type_;
		version_ = other.version_;
		use_soo_ = other.use_soo_;
		if (!parse_only_header)
		{
			parsed_data_ = other.parsed_data_;
			changed_data_ = other.changed_data_;
			data_string_ = other.data_string_;
			raw_data_ptr_ = other.raw_data_ptr_;
			zero_copy_mode_ = other.zero_copy_mode_;
			optimized_units_ = other.optimized_units_;
			heap_allocations_.store(
				other.heap_allocations_.load(std::memory_order_relaxed),
				std::memory_order_relaxed);
			stack_allocations_.store(
				other.stack_allocations_.load(std::memory_order_relaxed),
				std::memory_order_relaxed);
			validation_errors_ = other.validation_errors_;
		}
	}

	value_container::value_container(std::shared_ptr<value_container> other)
		: value_container()
	{
		if (other)
		{
			*this = *other;
		}
	}

	value_container::value_container(std::shared_ptr<value_container> other,
									 bool parse_only_header)
		: value_container()
	{
		if (other)
		{
			value_container tmp(*other, parse_only_header);
			*this = std::move(tmp);
		}
	}

	value_container& value_container::operator=(const value_container& other)
	{
		if (this == &other)
		{
			return *this;
		}
		if (metrics_manager::is_enabled())
		{
			metrics_manager::get().operations.copies.fetch_add(1, std::memory_order_relaxed);
		}
		std::unique_lock<std::shared_mutex> self_lock(mutex_, std::defer_lock);
		std::shared_lock<std::shared_mutex> other_lock(other.mutex_, std::defer_lock);
		std::lock(self_lock, other_lock);

		invalidate_unit_index_unlocked();
		value_index_.reset();
		index_built_.store(false, std::memory_order_relaxed);

		parsed_data_ = other.parsed_data_;
		changed_data_ = other.changed_data_;
		data_string_ = other.data_string_;
		raw_data_ptr_ = other.raw_data_ptr_;
		zero_copy_mode_ = other.zero_copy_mode_;
		source_id_ = other.source_id_;
		source_sub_id_ = other.source_sub_id_;
		target_id_ = other.target_id_;
		target_sub_id_ = other.target_sub_id_;
		message_type_ = other.message_type_;
		version_ = other.version_;
		optimized_units_ = other.optimized_units_;
		use_soo_ = other.use_soo_;
		heap_allocations_.store(
			other.heap_allocations_.load(std::memory_order_relaxed),
			std::memory_order_relaxed);
		stack_allocations_.store(
			other.stack_allocations_.load(std::memory_order_relaxed),
			std::memory_order_relaxed);
		validation_errors_ = other.validation_errors_;
		return *this;
	}

	// Legacy constructors with value vector parameters removed

	value_container::value_container(value_container&& other) noexcept
		: parsed_data_(other.parsed_data_)
		, changed_data_(other.changed_data_)
		, data_string_(std::move(other.data_string_))
		, raw_data_ptr_(std::move(other.raw_data_ptr_))
		, value_index_(std::move(other.value_index_))
		, index_built_(other.index_built_.exchange(false, std::memory_order_relaxed))
		, zero_copy_mode_(other.zero_copy_mode_)
		, unit_index_slots_(std::move(other.unit_index_slots_))
		, unit_index_count_(other.unit_index_count_)
		, unit_index_built_(other.unit_index_built_.exchange(false, std::memory_order_relaxed))
		, source_id_(std::move(other.source_id_))
		, source_sub_id_(std::move(other.source_sub_id_))
		, target_id_(std::move(other.target_id_))
		, target_sub_id_(std::move(other.target_sub_id_))
		, message_type_(std::move(other.message_type_))
		, version_(std::move(other.version_))
		, optimized_units_(std::move(other.optimized_units_))
		, use_soo_(other.use_soo_)
		, heap_allocations_(other.heap_allocations_.exchange(0, std::memory_order_relaxed))
		, stack_allocations_(other.stack_allocations_.exchange(0, std::memory_order_relaxed))
		, validation_errors_(std::move(other.validation_errors_))
	{
		if (metrics_manager::is_enabled())
		{
			metrics_manager::get().operations.moves.fetch_add(1, std::memory_order_relaxed);
		}
		// Reset other to a valid, empty state
		other.parsed_data_ = true;
		other.changed_data_ = false;
		other.zero_copy_mode_ = false;
		other.value_index_.reset();
		other.unit_index_count_ = 0;
	}

	value_container& value_container::operator=(value_container&& other) noexcept
	{
		if (this != &other)
		{
			parsed_data_ = other.parsed_data_;
			changed_data_ = other.changed_data_;
			data_string_ = std::move(other.data_string_);
			raw_data_ptr_ = std::move(other.raw_data_ptr_);
			value_index_ = std::move(other.value_index_);
			index_built_.store(
				other.index_built_.exchange(false, std::memory_order_relaxed),
				std::memory_order_relaxed);
			zero_copy_mode_ = other.zero_copy_mode_;
			unit_index_slots_ = std::move(other.unit_index_slots_);
			unit_index_count_ = other.unit_index_count_;
			unit_index_built_.store(
				other.unit_index_built_.exchange(false, std::memory_order_relaxed),
				std::memory_order_relaxed);
			source_id_ = std::move(other.source_id_);
			source_sub_id_ = std::move(other.source_sub_id_);
			target_id_ = std::move(other.target_id_);
			target_sub_id_ = std::move(other.target_sub_id_);
			message_type_ = std::move(other.message_type_);
			version_ = std::move(other.version_);
			optimized_units_ = std::move(other.optimized_units_);
			use_soo_ = other.use_soo_;
			heap_allocations_.store(
				other.heap_allocations_.exchange(0, std::memory_order_relaxed),
				std::memory_order_relaxed);
			stack_allocations_.store(
				other.stack_allocations_.exchange(0, std::memory_order_relaxed),
				std::memory_order_relaxed);
			validation_errors_ = std::move(other.validation_errors_);

			// Reset other to a valid, empty state
			other.parsed_data_ = true;
			other.changed_data_ = false;
			other.zero_copy_mode_ = false;
			other.value_index_.reset();
			other.unit_index_count_ = 0;
		}
		return *this;
	}

	value_container::~value_container() {}

	std::shared_ptr<value_container> value_container::get_ptr()
	{
		return shared_from_this();
	}

	void value_container::set_source(std::string_view sid,
									 std::string_view ssubid)
	{
		std::unique_lock<std::shared_mutex> lock(mutex_);
		source_id_ = std::string(sid);
		source_sub_id_ = std::string(ssubid);
	}

	void value_container::set_target(std::string_view tid,
									 std::string_view tsubid)
	{
		std::unique_lock<std::shared_mutex> lock(mutex_);
		target_id_ = std::string(tid);
		target_sub_id_ = std::string(tsubid);
	}

	void value_container::set_message_type(std::string_view msg_type)
	{
		std::unique_lock<std::shared_mutex> lock(mutex_);
		message_type_ = std::string(msg_type);
	}


	void value_container::swap_header(void)
	{
		write_lock_guard lock(this);
		std::swap(source_id_, target_id_);
		std::swap(source_sub_id_, target_sub_id_);
	}

	void value_container::clear_value_unlocked() noexcept
	{
		parsed_data_ = true;
		changed_data_ = false;
		data_string_ = "@data={{}};";
		optimized_units_.clear();
		invalidate_unit_index_unlocked();
	}

	void value_container::clear_value(void)
	{
		write_lock_guard lock(this);
		clear_value_unlocked();
	}

	std::shared_ptr<value_container> value_container::copy(
		bool containing_values)
	{
		if (!containing_values)
		{
			return std::make_shared<value_container>(*this, true);
		}
		return std::make_shared<value_container>(*this);
	}

	std::string value_container::source_id(void) const noexcept {
		std::shared_lock<std::shared_mutex> lock(mutex_);
		return source_id_;
	}

	std::string value_container::source_sub_id(void) const noexcept
	{
		std::shared_lock<std::shared_mutex> lock(mutex_);
		return source_sub_id_;
	}

	std::string value_container::target_id(void) const noexcept {
		std::shared_lock<std::shared_mutex> lock(mutex_);
		return target_id_;
	}

	std::string value_container::target_sub_id(void) const noexcept
	{
		std::shared_lock<std::shared_mutex> lock(mutex_);
		return target_sub_id_;
	}

	std::string value_container::message_type(void) const noexcept
	{
		std::shared_lock<std::shared_mutex> lock(mutex_);
		return message_type_;
	}

	std::string value_container::version(void) const noexcept
	{
		std::shared_lock<std::shared_mutex> lock(mutex_);
		return version_;
	}

	// =======================================================================
	// Unified Getter API Implementation (Issue #309)
	// =======================================================================

	std::optional<optimized_value> value_container::get(std::string_view key) const noexcept
	{
		// Record metrics if enabled
		auto timer = metrics_manager::make_timer(
			metrics_manager::get().read_latency,
			&metrics_manager::get().timing.total_read_ns);
		if (metrics_manager::is_enabled())
		{
			metrics_manager::get().operations.reads.fetch_add(1, std::memory_order_relaxed);
		}

		read_lock_guard lock(this);

		const size_t idx = find_unit_index_locked(key);
		if (idx < optimized_units_.size()) {
			return optimized_units_[idx];
		}
		return std::nullopt;
	}

	std::optional<value_view> value_container::get(std::string_view key, view_tag /*tag*/) const noexcept
	{
		read_lock_guard lock(this);

		// Zero-copy mode requires raw_data_ptr_ to be valid
		if (!zero_copy_mode_ || !raw_data_ptr_) {
			return std::nullopt;
		}

		// Build index if not already built
		if (!index_built_.load(std::memory_order_acquire)) {
			build_index();
		}

		// Search in the index
		if (value_index_) {
			for (const auto& entry : *value_index_) {
				if (entry.name == key) {
					const char* data_ptr = raw_data_ptr_->data();
					return value_view(
						entry.name.data(), entry.name.size(),
						data_ptr + entry.value_offset, entry.value_length,
						entry.type
					);
				}
			}
		}

		return std::nullopt;
	}

	std::vector<std::optional<optimized_value>> value_container::get(
		std::span<const std::string_view> keys,
		batch_options /*opts*/) const noexcept
	{
		std::vector<std::optional<optimized_value>> results;
		results.reserve(keys.size());

		read_lock_guard lock(this);

		for (const auto& key : keys) {
			const size_t idx = find_unit_index_locked(key);
			if (idx < optimized_units_.size()) {
				results.emplace_back(optimized_units_[idx]);
			} else {
				results.emplace_back(std::nullopt);
			}
		}

		return results;
	}

	std::unordered_map<std::string, optimized_value> value_container::get_as_map(
		std::span<const std::string_view> keys) const
	{
		std::unordered_map<std::string, optimized_value> results;
		results.reserve(keys.size());

		read_lock_guard lock(this);

		for (const auto& key : keys) {
			const size_t idx = find_unit_index_locked(key);
			if (idx < optimized_units_.size()) {
				results.emplace(std::string(key), optimized_units_[idx]);
			}
		}

		return results;
	}

	// =======================================================================
	// Lazy hash index helpers for optimized_units_
	// =======================================================================

	void value_container::invalidate_unit_index_unlocked() const noexcept
	{
		unit_index_built_.store(false, std::memory_order_relaxed);
		unit_index_slots_.clear();
		unit_index_count_ = 0;
	}

	void value_container::insert_unit_index_entry_unlocked(
		std::string_view key, size_t idx) const
	{
		if (unit_index_slots_.empty() ||
			(unit_index_count_ + 1) * 2 > unit_index_slots_.size())
		{
			const size_t new_cap = unit_index_slots_.empty()
				? next_power_of_two(std::max<size_t>(32, optimized_units_.size() * 2))
				: unit_index_slots_.size() * 2;
			std::vector<unit_index_slot> new_slots(new_cap);
			const size_t mask = new_cap - 1;
			for (const auto& old_slot : unit_index_slots_) {
				if (old_slot.idx_plus_one == 0) {
					continue;
				}
				size_t pos = old_slot.hash & mask;
				while (new_slots[pos].idx_plus_one != 0) {
					pos = (pos + 1) & mask;
				}
				new_slots[pos] = old_slot;
			}
			unit_index_slots_ = std::move(new_slots);
		}

		const size_t mask = unit_index_slots_.size() - 1;
		const size_t h = std::hash<std::string_view>{}(key);
		size_t pos = h & mask;
		while (unit_index_slots_[pos].idx_plus_one != 0) {
			const size_t existing_idx = unit_index_slots_[pos].idx_plus_one - 1;
			if (unit_index_slots_[pos].hash == h &&
				optimized_units_[existing_idx].name == key)
			{
				return;
			}
			pos = (pos + 1) & mask;
		}
		unit_index_slots_[pos] = unit_index_slot{h, idx + 1};
		++unit_index_count_;
	}

	void value_container::rebuild_unit_index_unlocked() const
	{
		unit_index_slots_.clear();
		unit_index_count_ = 0;
		if (optimized_units_.empty()) {
			return;
		}
		const size_t cap =
			next_power_of_two(std::max<size_t>(32, optimized_units_.size() * 2));
		unit_index_slots_.assign(cap, unit_index_slot{});
		const size_t mask = cap - 1;

		for (size_t i = 0; i < optimized_units_.size(); ++i) {
			const std::string_view key = optimized_units_[i].name;
			const size_t h = std::hash<std::string_view>{}(key);
			size_t pos = h & mask;
			bool duplicate = false;
			while (unit_index_slots_[pos].idx_plus_one != 0) {
				const size_t existing_idx = unit_index_slots_[pos].idx_plus_one - 1;
				if (unit_index_slots_[pos].hash == h &&
					optimized_units_[existing_idx].name == key)
				{
					duplicate = true;
					break;
				}
				pos = (pos + 1) & mask;
			}
			if (!duplicate) {
				unit_index_slots_[pos] = unit_index_slot{h, i + 1};
				++unit_index_count_;
			}
		}
	}

	size_t value_container::find_unit_index_locked(
		std::string_view key) const noexcept
	{
		if (!unit_index_built_.load(std::memory_order_acquire)) {
			if (optimized_units_.size() < kLinearScanThreshold) {
				for (size_t i = 0; i < optimized_units_.size(); ++i) {
					if (optimized_units_[i].name == key) {
						return i;
					}
				}
				return kUnitIndexNpos;
			}
			try {
				std::lock_guard<std::mutex> idx_lock(index_mutex_);
				if (!unit_index_built_.load(std::memory_order_relaxed)) {
					rebuild_unit_index_unlocked();
					unit_index_built_.store(true, std::memory_order_release);
				}
			} catch (...) {
				for (size_t i = 0; i < optimized_units_.size(); ++i) {
					if (optimized_units_[i].name == key) {
						return i;
					}
				}
				return kUnitIndexNpos;
			}
		}

		if (unit_index_slots_.empty()) {
			return kUnitIndexNpos;
		}
		const size_t mask = unit_index_slots_.size() - 1;
		const size_t h = std::hash<std::string_view>{}(key);
		size_t pos = h & mask;
		while (unit_index_slots_[pos].idx_plus_one != 0) {
			const size_t idx = unit_index_slots_[pos].idx_plus_one - 1;
			if (unit_index_slots_[pos].hash == h &&
				optimized_units_[idx].name == key)
			{
				return idx;
			}
			pos = (pos + 1) & mask;
		}
		return kUnitIndexNpos;
	}

	size_t value_container::find_unit_index_unlocked(
		std::string_view key) const noexcept
	{
		if (!unit_index_built_.load(std::memory_order_relaxed)) {
			if (optimized_units_.size() < kLinearScanThreshold) {
				for (size_t i = 0; i < optimized_units_.size(); ++i) {
					if (optimized_units_[i].name == key) {
						return i;
					}
				}
				return kUnitIndexNpos;
			}
			try {
				rebuild_unit_index_unlocked();
				unit_index_built_.store(true, std::memory_order_relaxed);
			} catch (...) {
				for (size_t i = 0; i < optimized_units_.size(); ++i) {
					if (optimized_units_[i].name == key) {
						return i;
					}
				}
				return kUnitIndexNpos;
			}
		}

		if (unit_index_slots_.empty()) {
			return kUnitIndexNpos;
		}
		const size_t mask = unit_index_slots_.size() - 1;
		const size_t h = std::hash<std::string_view>{}(key);
		size_t pos = h & mask;
		while (unit_index_slots_[pos].idx_plus_one != 0) {
			const size_t idx = unit_index_slots_[pos].idx_plus_one - 1;
			if (unit_index_slots_[pos].hash == h &&
				optimized_units_[idx].name == key)
			{
				return idx;
			}
			pos = (pos + 1) & mask;
		}
		return kUnitIndexNpos;
	}

	// =======================================================================
	// Internal implementation method
	// =======================================================================

	void value_container::set_unit_unlocked(const optimized_value& val)
	{
		const size_t existing_idx = find_unit_index_unlocked(val.name);
		if (existing_idx != kUnitIndexNpos) {
			optimized_units_[existing_idx] = val;
			changed_data_ = true;
			return;
		}

		const bool is_stack = use_soo_ && val.is_stack_allocated();
		const size_t new_idx = optimized_units_.size();
		optimized_units_.push_back(val);
		changed_data_ = true;

		if (unit_index_built_.load(std::memory_order_relaxed)) {
			try {
				insert_unit_index_entry_unlocked(
					optimized_units_[new_idx].name, new_idx);
			} catch (...) {
				invalidate_unit_index_unlocked();
				throw;
			}
		} else if (optimized_units_.size() >= kLinearScanThreshold) {
			try {
				rebuild_unit_index_unlocked();
				unit_index_built_.store(true, std::memory_order_relaxed);
			} catch (...) {
				invalidate_unit_index_unlocked();
				throw;
			}
		}

		if (is_stack) {
			stack_allocations_.fetch_add(1, std::memory_order_relaxed);
		} else {
			heap_allocations_.fetch_add(1, std::memory_order_relaxed);
		}
	}

	void value_container::set_unit_unlocked(optimized_value&& val)
	{
		const size_t existing_idx = find_unit_index_unlocked(val.name);
		if (existing_idx != kUnitIndexNpos) {
			optimized_units_[existing_idx] = std::move(val);
			changed_data_ = true;
			return;
		}

		const bool is_stack = use_soo_ && val.is_stack_allocated();
		const size_t new_idx = optimized_units_.size();
		optimized_units_.push_back(std::move(val));
		changed_data_ = true;

		if (unit_index_built_.load(std::memory_order_relaxed)) {
			try {
				insert_unit_index_entry_unlocked(
					optimized_units_[new_idx].name, new_idx);
			} catch (...) {
				invalidate_unit_index_unlocked();
				throw;
			}
		} else if (optimized_units_.size() >= kLinearScanThreshold) {
			try {
				rebuild_unit_index_unlocked();
				unit_index_built_.store(true, std::memory_order_relaxed);
			} catch (...) {
				invalidate_unit_index_unlocked();
				throw;
			}
		}

		if (is_stack) {
			stack_allocations_.fetch_add(1, std::memory_order_relaxed);
		} else {
			heap_allocations_.fetch_add(1, std::memory_order_relaxed);
		}
	}

	void value_container::set_unit_impl(const optimized_value& val)
	{
		// Record metrics if enabled
		auto timer = metrics_manager::make_timer(
			metrics_manager::get().write_latency,
			&metrics_manager::get().timing.total_write_ns);
		if (metrics_manager::is_enabled())
		{
			metrics_manager::get().operations.writes.fetch_add(1, std::memory_order_relaxed);
		}

		write_lock_guard lock(this);
		set_unit_unlocked(val);
	}

	void value_container::set_unit_impl(optimized_value&& val)
	{
		// Record metrics if enabled
		auto timer = metrics_manager::make_timer(
			metrics_manager::get().write_latency,
			&metrics_manager::get().timing.total_write_ns);
		if (metrics_manager::is_enabled())
		{
			metrics_manager::get().operations.writes.fetch_add(1, std::memory_order_relaxed);
		}

		write_lock_guard lock(this);
		set_unit_unlocked(std::move(val));
	}

	// =======================================================================
	// Unified Value Setter API (Issue #207)
	// =======================================================================

	value_container& value_container::set(const optimized_value& val)
	{
		set_unit_impl(val);
		return *this;
	}

	value_container& value_container::set(optimized_value&& val)
	{
		set_unit_impl(std::move(val));
		return *this;
	}

	value_container& value_container::set_all(std::span<const optimized_value> vals)
	{
		if (vals.empty()) {
			return *this;
		}
		auto timer = metrics_manager::make_timer(
			metrics_manager::get().write_latency,
			&metrics_manager::get().timing.total_write_ns);
		if (metrics_manager::is_enabled())
		{
			metrics_manager::get().operations.writes.fetch_add(vals.size(), std::memory_order_relaxed);
		}

		write_lock_guard lock(this);
		optimized_units_.reserve(optimized_units_.size() + vals.size());
		for (const auto& val : vals) {
			set_unit_unlocked(val);
		}
		return *this;
	}

	bool value_container::contains(std::string_view key) const noexcept
	{
		read_lock_guard lock(this);
		return find_unit_index_locked(key) != kUnitIndexNpos;
	}

	// =======================================================================
	// Batch Operation APIs (Issue #229)
	// =======================================================================

	value_container& value_container::bulk_insert(std::vector<optimized_value>&& values)
	{
		if (values.empty()) {
			return *this;
		}

		write_lock_guard lock(this);
		invalidate_unit_index_unlocked();

		// Pre-allocate for efficiency
		optimized_units_.reserve(optimized_units_.size() + values.size());

		// Move all values
		for (auto& val : values) {
			if (use_soo_ && val.is_stack_allocated()) {
				stack_allocations_.fetch_add(1, std::memory_order_relaxed);
			} else {
				heap_allocations_.fetch_add(1, std::memory_order_relaxed);
			}
			optimized_units_.push_back(std::move(val));
		}

		changed_data_ = true;
		return *this;
	}

	value_container& value_container::bulk_insert(
		std::span<const optimized_value> values,
		size_t reserve_hint)
	{
		if (values.empty()) {
			return *this;
		}

		write_lock_guard lock(this);
		invalidate_unit_index_unlocked();

		// Apply reserve hint or use values.size()
		size_t reserve_size = reserve_hint > 0 ? reserve_hint : values.size();
		optimized_units_.reserve(optimized_units_.size() + reserve_size);

		// Copy all values
		for (const auto& val : values) {
			if (use_soo_ && val.is_stack_allocated()) {
				stack_allocations_.fetch_add(1, std::memory_order_relaxed);
			} else {
				heap_allocations_.fetch_add(1, std::memory_order_relaxed);
			}
			optimized_units_.push_back(val);
		}

		changed_data_ = true;
		return *this;
	}


	std::vector<bool> value_container::contains_batch(
		std::span<const std::string_view> keys) const noexcept
	{
		std::vector<bool> results;
		results.reserve(keys.size());

		read_lock_guard lock(this);

		for (const auto& key : keys) {
			results.push_back(find_unit_index_locked(key) != kUnitIndexNpos);
		}

		return results;
	}

	size_t value_container::remove_batch(std::span<const std::string_view> keys)
	{
		if (keys.empty()) {
			return 0;
		}

		write_lock_guard lock(this);

		if (!parsed_data_) {
			deserialize_values(data_string_, false);
		}

		// Build a set of keys for O(1) lookup
		std::unordered_set<std::string_view> key_set(keys.begin(), keys.end());

		// Count and remove matching elements
		size_t original_size = optimized_units_.size();
		optimized_units_.erase(
			std::remove_if(optimized_units_.begin(), optimized_units_.end(),
						   [&key_set](const optimized_value& ov) {
							   return key_set.find(ov.name) != key_set.end();
						   }),
			optimized_units_.end());

		size_t removed = original_size - optimized_units_.size();
		if (removed > 0) {
			invalidate_unit_index_unlocked();
			changed_data_ = true;
		}

		return removed;
	}

	bool value_container::update_if(
		std::string_view key,
		const value_variant& expected,
		value_variant&& new_value)
	{
		write_lock_guard lock(this);

		const size_t idx = find_unit_index_unlocked(key);
		if (idx != kUnitIndexNpos) {
			auto& val = optimized_units_[idx];
			if (val.data == expected) {
				val.data = std::move(new_value);
				val.type = static_cast<value_types>(val.data.index());
				changed_data_ = true;
				return true;
			}
			return false;
		}

		return false;
	}

	std::vector<bool> value_container::update_batch_if(
		std::span<const update_spec> updates)
	{
		std::vector<bool> results;
		results.reserve(updates.size());

		if (updates.empty()) {
			return results;
		}

		write_lock_guard lock(this);

		for (const auto& update : updates) {
			bool updated = false;
			const size_t idx = find_unit_index_unlocked(update.key);
			if (idx != kUnitIndexNpos) {
				auto& val = optimized_units_[idx];
				if (val.data == update.expected) {
					val.data = update.new_value;
					val.type = static_cast<value_types>(val.data.index());
					changed_data_ = true;
					updated = true;
				}
			}
			results.push_back(updated);
		}

		return results;
	}


	std::vector<optimized_value> value_container::get_variant_values() const
	{
		read_lock_guard lock(this);
		return optimized_units_;
	}

	// =======================================================================
	// Zero-Copy Deserialization Implementation (Issue #226)
	// =======================================================================

	void value_container::ensure_index_built() const
	{
		read_lock_guard lock(this);
		if (!index_built_.load(std::memory_order_acquire)) {
			build_index();
		}
	}

	void value_container::build_index() const
	{
		if (index_built_.load(std::memory_order_acquire) || !raw_data_ptr_) {
			return;
		}

		std::lock_guard<std::mutex> idx_lock(index_mutex_);
		if (index_built_.load(std::memory_order_relaxed) || !raw_data_ptr_) {
			return;
		}

		std::vector<value_index_entry> entries;
		const std::string& data = *raw_data_ptr_;
		const std::string_view data_sv(data);

		std::string_view full_match;
		std::string_view inner_view;
		if (find_tagged_section(data_sv, "@data=", 0, full_match, inner_view)) {
			for_each_data_item(inner_view,
				[&data, &entries](std::string_view name_sv,
								  value_types vt,
								  std::string_view val_sv) -> bool {
					value_index_entry entry;
					entry.name = name_sv;
					entry.type = vt;
					entry.value_offset = static_cast<size_t>(val_sv.data() - data.data());
					entry.value_length = val_sv.size();
					entries.push_back(entry);
					return true;
				});
		}

		value_index_ = std::move(entries);
		index_built_.store(true, std::memory_order_release);
	}

	// =======================================================================

	void value_container::initialize_unlocked() noexcept
	{
		source_id_.clear();
		source_sub_id_.clear();
		target_id_.clear();
		target_sub_id_.clear();
		message_type_ = "data_container";
		version_ = "1.0";

		clear_value_unlocked();
	}

	void value_container::initialize(void)
	{
		write_lock_guard lock(this);
		initialize_unlocked();
	}

	// Note: serialize_impl() removed in Issue #315
	// Serialization logic moved to binary_serializer strategy class
	// See: core/serializers/binary_serializer.cpp

	bool value_container::deserialize_impl(std::string_view data_str,
										   bool parse_only_header)
	{
		// Record metrics if enabled
		auto timer = metrics_manager::make_timer(
			metrics_manager::get().deserialize_latency,
			&metrics_manager::get().timing.total_deserialize_ns);
		if (metrics_manager::is_enabled())
		{
			metrics_manager::get().operations.deserializations.fetch_add(1, std::memory_order_relaxed);
		}

		write_lock_guard lock(this);
		initialize_unlocked();
		if (data_str.empty())
		{
			return false;
		}

		std::string scratch;
		const std::string_view clean = strip_newlines_if_needed(data_str, scratch);

		std::string_view header_full;
		std::string_view header_inner;
		size_t data_search_from = 0;
		if (find_tagged_section(clean, "@header=", 0, header_full, header_inner))
		{
			data_search_from =
				static_cast<size_t>((header_full.data() - clean.data()) + header_full.size());

			size_t pos = 0;
			while (pos < header_inner.size())
			{
				const size_t open_br = header_inner.find('[', pos);
				if (open_br == std::string_view::npos)
				{
					break;
				}
				const size_t comma = header_inner.find(',', open_br + 1);
				if (comma == std::string_view::npos)
				{
					break;
				}
				const std::string_view key_sv =
					header_inner.substr(open_br + 1, comma - (open_br + 1));
				if (!is_word_token(key_sv))
				{
					pos = open_br + 1;
					continue;
				}
				const size_t close_br = header_inner.find("];", comma + 1);
				if (close_br == std::string_view::npos)
				{
					break;
				}
				const std::string_view val_sv = trim_ascii_spaces(
					header_inner.substr(comma + 1, close_br - (comma + 1)));

				if (key_sv == "1")
				{
					target_id_.assign(val_sv);
				}
				else if (key_sv == "2")
				{
					target_sub_id_.assign(val_sv);
				}
				else if (key_sv == "3")
				{
					source_id_.assign(val_sv);
				}
				else if (key_sv == "4")
				{
					source_sub_id_.assign(val_sv);
				}
				else if (key_sv == "5")
				{
					message_type_.assign(val_sv);
				}
				else if (key_sv == "6")
				{
					version_.assign(val_sv);
				}

				pos = close_br + 2;
			}
		}

		return deserialize_values(clean.substr(data_search_from), parse_only_header);
	}

	bool value_container::deserialize(const std::string& data_str,
									  bool parse_only_header)
	{
		return deserialize_impl(std::string_view(data_str), parse_only_header);
	}

bool value_container::deserialize(const std::vector<uint8_t>& data_array,
					  bool parse_only_header)
{
	return deserialize_impl(
		std::string_view(reinterpret_cast<const char*>(data_array.data()),
						 data_array.size()),
		parse_only_header);
}

// =============================================================================
// Schema-Validated Deserialization API (Issue #249)
// =============================================================================

const std::vector<validation_error>& value_container::get_validation_errors() const noexcept
{
	return validation_errors_;
}

void value_container::clear_validation_errors() noexcept
{
	validation_errors_.clear();
}

#if CONTAINER_HAS_RESULT
	kcenon::common::VoidResult value_container::deserialize_result(
		const std::string& data_str,
		bool parse_only_header) noexcept
	{
		if (deserialize(data_str, parse_only_header))
		{
			return kcenon::common::ok();
		}
		return kcenon::common::VoidResult(
			kcenon::common::error_info{
				error_codes::deserialization_failed,
				error_codes::make_message(error_codes::deserialization_failed, "string data"),
				"container_system"});
	}

	kcenon::common::VoidResult value_container::deserialize_result(
		const std::vector<uint8_t>& data_array,
		bool parse_only_header) noexcept
	{
		if (deserialize(data_array, parse_only_header))
		{
			return kcenon::common::ok();
		}
		return kcenon::common::VoidResult(
			kcenon::common::error_info{
				error_codes::deserialization_failed,
				error_codes::make_message(error_codes::deserialization_failed, "byte array data"),
				"container_system"});
	}

	// Schema-validated deserialize_result overloads
	kcenon::common::VoidResult value_container::deserialize_result(
		const std::string& data_string,
		const container_schema& schema,
		bool parse_only_header) noexcept
	{
		// Clear previous validation errors
		validation_errors_.clear();

		// First, deserialize the data
		auto deser_result = deserialize_result(data_string, parse_only_header);
		if (!deser_result.is_ok())
		{
			return deser_result;
		}

		// Then validate against the schema
		validation_errors_ = schema.validate_all(*this);
		if (!validation_errors_.empty())
		{
			const auto& first_error = validation_errors_.front();
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					first_error.code,
					first_error.message,
					"container_schema"});
		}
		return kcenon::common::ok();
	}

	kcenon::common::VoidResult value_container::deserialize_result(
		const std::vector<uint8_t>& data_array,
		const container_schema& schema,
		bool parse_only_header) noexcept
	{
		// Clear previous validation errors
		validation_errors_.clear();

		// First, deserialize the data
		auto deser_result = deserialize_result(data_array, parse_only_header);
		if (!deser_result.is_ok())
		{
			return deser_result;
		}

		// Then validate against the schema
		validation_errors_ = schema.validate_all(*this);
		if (!validation_errors_.empty())
		{
			const auto& first_error = validation_errors_.front();
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					first_error.code,
					first_error.message,
					"container_schema"});
		}
		return kcenon::common::ok();
	}

	kcenon::common::Result<optimized_value> value_container::get_result(
		std::string_view key) const noexcept
	{
		read_lock_guard lock(this);

		for (const auto& val : optimized_units_)
		{
			if (val.name == key)
			{
				return kcenon::common::ok(val);
			}
		}

		return kcenon::common::Result<optimized_value>(
			kcenon::common::error_info{
				error_codes::key_not_found,
				error_codes::make_message(error_codes::key_not_found, key),
				"container_system"});
	}

	kcenon::common::VoidResult value_container::set_result(
		const optimized_value& val) noexcept
	{
		try
		{
			if (val.name.empty())
			{
				return kcenon::common::VoidResult(
					kcenon::common::error_info{
						error_codes::empty_key,
						error_codes::make_message(error_codes::empty_key),
						"container_system"});
			}

			set_unit_impl(val);
			return kcenon::common::ok();
		}
		catch (const std::bad_alloc&)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::memory_allocation_failed,
					error_codes::make_message(error_codes::memory_allocation_failed, val.name),
					"container_system"});
		}
		catch (const std::exception& e)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::invalid_value,
					std::string("Failed to set value: ") + e.what(),
					"container_system"});
		}
	}

	kcenon::common::VoidResult value_container::set_all_result(
		std::span<const optimized_value> vals) noexcept
	{
		try
		{
			for (const auto& val : vals)
			{
				if (val.name.empty())
				{
					return kcenon::common::VoidResult(
						kcenon::common::error_info{
							error_codes::empty_key,
							error_codes::make_message(error_codes::empty_key),
							"container_system"});
				}
			}

			if (vals.empty())
			{
				return kcenon::common::ok();
			}

			auto timer = metrics_manager::make_timer(
				metrics_manager::get().write_latency,
				&metrics_manager::get().timing.total_write_ns);
			if (metrics_manager::is_enabled())
			{
				metrics_manager::get().operations.writes.fetch_add(
					vals.size(), std::memory_order_relaxed);
			}

			write_lock_guard lock(this);
			optimized_units_.reserve(optimized_units_.size() + vals.size());
			for (const auto& val : vals)
			{
				set_unit_unlocked(val);
			}
			return kcenon::common::ok();
		}
		catch (const std::bad_alloc&)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::memory_allocation_failed,
					error_codes::make_message(error_codes::memory_allocation_failed),
					"container_system"});
		}
		catch (const std::exception& e)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::invalid_value,
					std::string("Failed to set values: ") + e.what(),
					"container_system"});
		}
	}

	kcenon::common::VoidResult value_container::remove_result(
		std::string_view target_name) noexcept
	{
		try
		{
			write_lock_guard lock(this);

			if (!parsed_data_)
			{
				deserialize_values(data_string_, false);
			}

			if (find_unit_index_unlocked(target_name) == kUnitIndexNpos)
			{
				return kcenon::common::VoidResult(
					kcenon::common::error_info{
						error_codes::key_not_found,
						error_codes::make_message(error_codes::key_not_found, target_name),
						"container_system"});
			}

			// Remove all occurrences
			optimized_units_.erase(
				std::remove_if(optimized_units_.begin(), optimized_units_.end(),
							   [&target_name](const optimized_value& ov)
							   { return (ov.name == target_name); }),
				optimized_units_.end());

			invalidate_unit_index_unlocked();
			changed_data_ = true;
			return kcenon::common::ok();
		}
		catch (const std::exception& e)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::invalid_value,
					std::string("Failed to remove value: ") + e.what(),
					"container_system"});
		}
	}

	kcenon::common::VoidResult value_container::load_packet_result(
		const std::string& file_path) noexcept
	{
		try
		{
			std::ifstream file(file_path, std::ios::binary);
			if (!file)
			{
				return kcenon::common::VoidResult(
					kcenon::common::error_info{
						error_codes::file_not_found,
						error_codes::make_message(error_codes::file_not_found, file_path),
						"container_system"});
			}

			std::string content((std::istreambuf_iterator<char>(file)),
								std::istreambuf_iterator<char>());

			if (file.bad())
			{
				return kcenon::common::VoidResult(
					kcenon::common::error_info{
						error_codes::file_read_error,
						error_codes::make_message(error_codes::file_read_error, file_path),
						"container_system"});
			}

			return deserialize_result(content, false);
		}
		catch (const std::bad_alloc&)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::memory_allocation_failed,
					error_codes::make_message(error_codes::memory_allocation_failed, file_path),
					"container_system"});
		}
		catch (const std::exception& e)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::file_read_error,
					std::string("File read error: ") + e.what(),
					"container_system"});
		}
	}

	kcenon::common::VoidResult value_container::save_packet_result(
		const std::string& file_path) noexcept
	{
		try
		{
			auto serialize_res = serialize_string(serialization_format::binary);
			if (!serialize_res.is_ok())
			{
				return kcenon::common::VoidResult(serialize_res.error());
			}

			std::ofstream file(file_path, std::ios::binary | std::ios::trunc);
			if (!file)
			{
				return kcenon::common::VoidResult(
					kcenon::common::error_info{
						error_codes::file_write_error,
						error_codes::make_message(error_codes::file_write_error, file_path),
						"container_system"});
			}

			const auto& content = serialize_res.value();
			file.write(content.data(), static_cast<std::streamsize>(content.size()));

			if (file.bad())
			{
				return kcenon::common::VoidResult(
					kcenon::common::error_info{
						error_codes::file_write_error,
						error_codes::make_message(error_codes::file_write_error, file_path),
						"container_system"});
			}

			return kcenon::common::ok();
		}
		catch (const std::bad_alloc&)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::memory_allocation_failed,
					error_codes::make_message(error_codes::memory_allocation_failed, file_path),
					"container_system"});
		}
		catch (const std::exception& e)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::file_write_error,
					std::string("File write error: ") + e.what(),
					"container_system"});
		}
	}

	// =======================================================================
	// Batch Operation APIs with Result return type (Issue #229)
	// =======================================================================

	kcenon::common::VoidResult value_container::bulk_insert_result(
		std::vector<optimized_value>&& values) noexcept
	{
		try
		{
			bulk_insert(std::move(values));
			return kcenon::common::ok();
		}
		catch (const std::bad_alloc&)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::memory_allocation_failed,
					error_codes::make_message(error_codes::memory_allocation_failed),
					"container_system"});
		}
		catch (const std::exception& e)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::invalid_value,
					std::string("Bulk insert failed: ") + e.what(),
					"container_system"});
		}
	}

	kcenon::common::Result<std::vector<std::optional<optimized_value>>>
		value_container::get_batch_result(
			std::span<const std::string_view> keys) const noexcept
	{
		try
		{
			return kcenon::common::ok(get(keys));
		}
		catch (const std::bad_alloc&)
		{
			return kcenon::common::Result<std::vector<std::optional<optimized_value>>>(
				kcenon::common::error_info{
					error_codes::memory_allocation_failed,
					error_codes::make_message(error_codes::memory_allocation_failed),
					"container_system"});
		}
		catch (const std::exception& e)
		{
			return kcenon::common::Result<std::vector<std::optional<optimized_value>>>(
				kcenon::common::error_info{
					error_codes::invalid_value,
					std::string("Batch get failed: ") + e.what(),
					"container_system"});
		}
	}

	kcenon::common::Result<size_t> value_container::remove_batch_result(
		std::span<const std::string_view> keys) noexcept
	{
		try
		{
			return kcenon::common::ok(remove_batch(keys));
		}
		catch (const std::bad_alloc&)
		{
			return kcenon::common::Result<size_t>(
				kcenon::common::error_info{
					error_codes::memory_allocation_failed,
					error_codes::make_message(error_codes::memory_allocation_failed),
					"container_system"});
		}
		catch (const std::exception& e)
		{
			return kcenon::common::Result<size_t>(
				kcenon::common::error_info{
					error_codes::invalid_value,
					std::string("Batch remove failed: ") + e.what(),
					"container_system"});
		}
	}
#endif

	// Note: to_xml_impl(), to_json_impl(), to_msgpack_impl() removed in Issue #315
	// Serialization logic moved to respective serializer strategy classes:
	// - core/serializers/xml_serializer.cpp
	// - core/serializers/json_serializer.cpp
	// - core/serializers/msgpack_serializer.cpp

	// =======================================================================
	// MessagePack Internal Deserialization Implementation (Issue #234, #299)
	// =======================================================================

	bool value_container::from_msgpack_parse(std::span<const uint8_t> data, size_t depth)
	{
		constexpr size_t kMaxMsgpackDepth = 64;
		constexpr size_t kMinNestedContainerBytes = 17;

		if (depth >= kMaxMsgpackDepth || data.empty())
		{
			return false;
		}

		msgpack_decoder decoder(data);

		// Expect outer map with exact "header" and "values" schema
		auto outer_count = decoder.read_map_header();
		if (!outer_count || *outer_count != 2)
		{
			return false;
		}

		bool has_header = false;
		bool has_values = false;

		for (size_t i = 0; i < *outer_count; ++i)
		{
			auto key = decoder.read_string();
			if (!key)
			{
				return false;
			}

			if (*key == "header")
			{
				if (has_header)
				{
					return false;
				}
				has_header = true;

				auto header_count = decoder.read_map_header();
				if (!header_count || *header_count > decoder.remaining())
				{
					return false;
				}

				for (size_t j = 0; j < *header_count; ++j)
				{
					auto hkey = decoder.read_string();
					auto hval = decoder.read_string();
					if (!hkey || !hval)
					{
						return false;
					}

					if (*hkey == "target_id")
					{
						target_id_ = std::move(*hval);
					}
					else if (*hkey == "target_sub_id")
					{
						target_sub_id_ = std::move(*hval);
					}
					else if (*hkey == "source_id")
					{
						source_id_ = std::move(*hval);
					}
					else if (*hkey == "source_sub_id")
					{
						source_sub_id_ = std::move(*hval);
					}
					else if (*hkey == "message_type")
					{
						message_type_ = std::move(*hval);
					}
					else if (*hkey == "version")
					{
						version_ = std::move(*hval);
					}
					else
					{
						return false;
					}
				}
			}
			else if (*key == "values")
			{
				if (has_values)
				{
					return false;
				}
				has_values = true;

				auto values_count = decoder.read_map_header();
				if (!values_count || *values_count > decoder.remaining())
				{
					return false;
				}

				optimized_units_.reserve(*values_count);

				for (size_t j = 0; j < *values_count; ++j)
				{
					auto vkey = decoder.read_string();
					if (!vkey)
					{
						return false;
					}

					optimized_value val;
					val.name = std::move(*vkey);

					// Read value based on type
					auto type = decoder.peek_type();
					switch (type)
					{
					case msgpack_type::nil:
						if (!decoder.read_nil())
						{
							return false;
						}
						val.type = value_types::null_value;
						val.data = std::monostate{};
						break;

					case msgpack_type::boolean:
						{
							auto b = decoder.read_bool();
							if (!b)
							{
								return false;
							}
							val.type = value_types::bool_value;
							val.data = *b;
						}
						break;

					case msgpack_type::positive_int:
					case msgpack_type::negative_int:
						{
							auto n = decoder.read_int();
							if (!n)
							{
								return false;
							}
							// Determine best type based on value
							if (*n >= 0 && *n <= INT32_MAX)
							{
								val.type = value_types::int_value;
								val.data = static_cast<int>(*n);
							}
							else if (*n >= INT32_MIN && *n < 0)
							{
								val.type = value_types::int_value;
								val.data = static_cast<int>(*n);
							}
							else
							{
								val.type = value_types::llong_value;
								val.data = static_cast<long long>(*n);
							}
						}
						break;

					case msgpack_type::float32:
						{
							auto f = decoder.read_float();
							if (!f)
							{
								return false;
							}
							val.type = value_types::float_value;
							val.data = *f;
						}
						break;

					case msgpack_type::float64:
						{
							auto d = decoder.read_double();
							if (!d)
							{
								return false;
							}
							val.type = value_types::double_value;
							val.data = *d;
						}
						break;

					case msgpack_type::str:
						{
							auto s = decoder.read_string();
							if (!s)
							{
								return false;
							}
							val.type = value_types::string_value;
							val.data = std::move(*s);
						}
						break;

					case msgpack_type::bin:
						{
							auto b = decoder.read_binary();
							if (!b)
							{
								return false;
							}
							// Only probe as nested container when the blob has a plausible
							// container map header (>=2 entries) and minimum payload size,
							// and require full schema + EOF match before replacing bytes_value.
							bool decoded_nested = false;
							if (b->size() >= kMinNestedContainerBytes &&
								(((*b)[0] >= 0x82 && (*b)[0] <= 0x8f) ||
								 (*b)[0] == msgpack_format::MAP16 ||
								 (*b)[0] == msgpack_format::MAP32))
							{
								value_container nested_candidate;
								nested_candidate.initialize_unlocked();
								if (nested_candidate.from_msgpack_parse(*b, depth + 1))
								{
									val.type = value_types::container_value;
									val.data = std::make_shared<value_container>(
										std::move(nested_candidate));
									decoded_nested = true;
								}
							}
							if (!decoded_nested)
							{
								val.type = value_types::bytes_value;
								val.data = std::move(*b);
							}
						}
						break;

					case msgpack_type::array:
						{
							auto arr_size = decoder.read_array_header();
							if (!arr_size || *arr_size > decoder.remaining())
							{
								return false;
							}
							auto arr = std::make_shared<array_values>();
							arr->items.reserve(*arr_size);
							for (size_t ai = 0; ai < *arr_size; ++ai)
							{
								if (decoder.eof())
								{
									return false;
								}
								auto elem_type = decoder.peek_type();
								value_variant elem_data = std::monostate{};
								switch (elem_type)
								{
								case msgpack_type::nil:
									if (!decoder.read_nil()) return false;
									break;
								case msgpack_type::boolean:
									if (auto bv = decoder.read_bool()) elem_data = *bv;
									else return false;
									break;
								case msgpack_type::positive_int:
								case msgpack_type::negative_int:
									if (auto nv = decoder.read_int()) elem_data = static_cast<long long>(*nv);
									else return false;
									break;
								case msgpack_type::float32:
									if (auto fv = decoder.read_float()) elem_data = *fv;
									else return false;
									break;
								case msgpack_type::float64:
									if (auto dv = decoder.read_double()) elem_data = *dv;
									else return false;
									break;
								case msgpack_type::str:
									if (auto sv = decoder.read_string()) elem_data = *sv;
									else return false;
									break;
								case msgpack_type::bin:
									if (auto bv = decoder.read_binary()) elem_data = *bv;
									else return false;
									break;
								default:
									return false;
								}
								arr->items.push_back(std::move(elem_data));
							}
							val.type = value_types::array_value;
							val.data = arr;
						}
						break;

					default:
						return false;
					}

					optimized_units_.push_back(std::move(val));
				}
			}
			else
			{
				return false;
			}
		}

		if (!has_header || !has_values || !decoder.eof())
		{
			return false;
		}

		parsed_data_ = true;
		changed_data_ = false;
		return true;
	}

	bool value_container::from_msgpack_impl(std::span<const uint8_t> data)
	{
		// Record metrics if enabled
		auto timer = metrics_manager::make_timer(
			metrics_manager::get().deserialize_latency,
			&metrics_manager::get().timing.total_deserialize_ns);
		if (metrics_manager::is_enabled())
		{
			metrics_manager::get().operations.deserializations.fetch_add(1, std::memory_order_relaxed);
		}

		if (data.empty())
		{
			return false;
		}

		value_container parsed;
		parsed.initialize_unlocked();
		if (!parsed.from_msgpack_parse(data, 0))
		{
			return false;
		}

		write_lock_guard lock(this);
		invalidate_unit_index_unlocked();
		value_index_.reset();
		index_built_.store(false, std::memory_order_relaxed);
		raw_data_ptr_.reset();
		zero_copy_mode_ = false;
		parsed_data_ = true;
		changed_data_ = false;
		data_string_ = "@data={{}};";
		source_id_ = std::move(parsed.source_id_);
		source_sub_id_ = std::move(parsed.source_sub_id_);
		target_id_ = std::move(parsed.target_id_);
		target_sub_id_ = std::move(parsed.target_sub_id_);
		message_type_ = std::move(parsed.message_type_);
		version_ = std::move(parsed.version_);
		optimized_units_ = std::move(parsed.optimized_units_);
		return true;
	}

	value_container::serialization_format value_container::detect_format(
		std::span<const uint8_t> data)
	{
		if (data.empty())
		{
			return serialization_format::unknown;
		}

		// Check for MessagePack format
		// MessagePack maps start with 0x80-0x8f (fixmap) or 0xde (map16) or 0xdf (map32)
		uint8_t first_byte = data[0];
		if ((first_byte >= 0x80 && first_byte <= 0x8f) ||  // fixmap
			first_byte == 0xde ||                           // map16
			first_byte == 0xdf)                             // map32
		{
			return serialization_format::msgpack;
		}

		// Check for text-based formats (zero-copy view)
		std::string_view str_view(reinterpret_cast<const char*>(data.data()), data.size());
		return detect_format(str_view);
	}

	value_container::serialization_format value_container::detect_format(
		const std::vector<uint8_t>& data)
	{
		return detect_format(std::span<const uint8_t>(data));
	}

	value_container::serialization_format value_container::detect_format(
		std::string_view data)
	{
		if (data.empty())
		{
			return serialization_format::unknown;
		}

		// Skip leading whitespace
		size_t pos = 0;
		while (pos < data.size() && std::isspace(static_cast<unsigned char>(data[pos])))
		{
			++pos;
		}

		if (pos >= data.size())
		{
			return serialization_format::unknown;
		}

		// Check first non-whitespace character
		char first_char = data[pos];

		// JSON starts with '{' or '['
		if (first_char == '{' || first_char == '[')
		{
			return serialization_format::json;
		}

		// XML starts with '<'
		if (first_char == '<')
		{
			return serialization_format::xml;
		}

		// Binary format starts with "@header"
		if (data.substr(pos, 7) == "@header")
		{
			return serialization_format::binary;
		}

		// Binary format may also start with "@data"
		if (data.substr(pos, 5) == "@data")
		{
			return serialization_format::binary;
		}

		return serialization_format::unknown;
	}

#if CONTAINER_HAS_COMMON_RESULT
	// =======================================================================
	// Unified Serialization API (Issue #286)
	// =======================================================================

	kcenon::common::Result<std::vector<uint8_t>> value_container::serialize(
		serialization_format fmt) const noexcept
	{
		// Record metrics if enabled
		auto timer = metrics_manager::make_timer(
			metrics_manager::get().serialize_latency,
			&metrics_manager::get().timing.total_serialize_ns);
		if (metrics_manager::is_enabled())
		{
			metrics_manager::get().operations.serializations.fetch_add(1, std::memory_order_relaxed);
		}

		// Dispatch directly to stateless stack-allocated serializers
		switch (fmt)
		{
		case serialization_format::binary:
		{
			binary_serializer serializer;
			return serializer.serialize(*this);
		}
		case serialization_format::json:
		{
			json_serializer serializer;
			return serializer.serialize(*this);
		}
		case serialization_format::xml:
		{
			xml_serializer serializer;
			return serializer.serialize(*this);
		}
		case serialization_format::msgpack:
		{
			msgpack_serializer serializer;
			return serializer.serialize(*this);
		}
		case serialization_format::auto_detect:
		case serialization_format::unknown:
		default:
			return kcenon::common::Result<std::vector<uint8_t>>(
				kcenon::common::error_info{
					error_codes::invalid_format,
					"Cannot serialize with auto_detect or unknown format",
					"container_system"});
		}
	}

	kcenon::common::Result<std::string> value_container::serialize_string(
		serialization_format fmt) const noexcept
	{
		// Record metrics if enabled
		auto timer = metrics_manager::make_timer(
			metrics_manager::get().serialize_latency,
			&metrics_manager::get().timing.total_serialize_ns);
		if (metrics_manager::is_enabled())
		{
			metrics_manager::get().operations.serializations.fetch_add(1, std::memory_order_relaxed);
		}

		try
		{
			// Use format-specific serializers with serialize_to_string
			switch (fmt)
			{
			case serialization_format::binary:
			{
				binary_serializer serializer;
				return kcenon::common::ok(serializer.serialize_to_string(*this));
			}
			case serialization_format::json:
			{
				json_serializer serializer;
				return kcenon::common::ok(serializer.serialize_to_string(*this));
			}
			case serialization_format::xml:
			{
				xml_serializer serializer;
				return kcenon::common::ok(serializer.serialize_to_string(*this));
			}
			case serialization_format::msgpack:
			{
				// MessagePack is binary format, convert to string
				msgpack_serializer serializer;
				auto result = serializer.serialize(*this);
				if (!result.is_ok())
				{
					return kcenon::common::Result<std::string>(result.error());
				}
				const auto& bytes = result.value();
				return kcenon::common::ok(std::string(bytes.begin(), bytes.end()));
			}
			case serialization_format::auto_detect:
			case serialization_format::unknown:
			default:
				return kcenon::common::Result<std::string>(
					kcenon::common::error_info{
						error_codes::invalid_format,
						"Cannot serialize with auto_detect or unknown format",
						"container_system"});
			}
		}
		catch (const std::bad_alloc&)
		{
			return kcenon::common::Result<std::string>(
				kcenon::common::error_info{
					error_codes::memory_allocation_failed,
					error_codes::make_message(error_codes::memory_allocation_failed),
					"container_system"});
		}
		catch (const std::exception& e)
		{
			return kcenon::common::Result<std::string>(
				kcenon::common::error_info{
					error_codes::serialization_failed,
					std::string("Serialization failed: ") + e.what(),
					"container_system"});
		}
	}

	kcenon::common::VoidResult value_container::deserialize(
		std::span<const uint8_t> data) noexcept
	{
		// Auto-detect format without copying
		auto fmt = detect_format(data);
		return deserialize(data, fmt);
	}

	kcenon::common::VoidResult value_container::deserialize(
		std::span<const uint8_t> data,
		serialization_format fmt) noexcept
	{
		try
		{
			// Handle auto-detect without copying
			if (fmt == serialization_format::auto_detect)
			{
				fmt = detect_format(data);
			}

			switch (fmt)
			{
			case serialization_format::binary:
			case serialization_format::json:
			case serialization_format::xml:
			{
				const std::string_view sv(
					reinterpret_cast<const char*>(data.data()), data.size());
				if (deserialize_impl(sv, false))
				{
					return kcenon::common::ok();
				}
				return kcenon::common::VoidResult(
					kcenon::common::error_info{
						error_codes::deserialization_failed,
						error_codes::make_message(error_codes::deserialization_failed, "byte span data"),
						"container_system"});
			}
			case serialization_format::msgpack:
			{
				if (from_msgpack_impl(data))
				{
					return kcenon::common::ok();
				}
				return kcenon::common::VoidResult(
					kcenon::common::error_info{
						error_codes::deserialization_failed,
						error_codes::make_message(error_codes::deserialization_failed, "Invalid MessagePack data"),
						"container_system"});
			}
			case serialization_format::unknown:
			default:
				return kcenon::common::VoidResult(
					kcenon::common::error_info{
						error_codes::invalid_format,
						"Unknown or unsupported serialization format",
						"container_system"});
			}
		}
		catch (const std::bad_alloc&)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::memory_allocation_failed,
					error_codes::make_message(error_codes::memory_allocation_failed),
					"container_system"});
		}
		catch (const std::exception& e)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::deserialization_failed,
					std::string("Deserialization failed: ") + e.what(),
					"container_system"});
		}
	}

	kcenon::common::VoidResult value_container::deserialize(
		std::string_view data) noexcept
	{
		// Auto-detect format
		auto fmt = detect_format(data);
		return deserialize(data, fmt);
	}

	kcenon::common::VoidResult value_container::deserialize(
		std::string_view data,
		serialization_format fmt) noexcept
	{
		try
		{
			// Handle auto-detect
			if (fmt == serialization_format::auto_detect)
			{
				fmt = detect_format(data);
			}

			switch (fmt)
			{
			case serialization_format::binary:
			case serialization_format::json:
			case serialization_format::xml:
			{
				if (deserialize_impl(data, false))
				{
					return kcenon::common::ok();
				}
				return kcenon::common::VoidResult(
					kcenon::common::error_info{
						error_codes::deserialization_failed,
						error_codes::make_message(error_codes::deserialization_failed, "string data"),
						"container_system"});
			}
			case serialization_format::msgpack:
			{
				const std::span<const uint8_t> span(
					reinterpret_cast<const uint8_t*>(data.data()), data.size());
				if (from_msgpack_impl(span))
				{
					return kcenon::common::ok();
				}
				return kcenon::common::VoidResult(
					kcenon::common::error_info{
						error_codes::deserialization_failed,
						error_codes::make_message(error_codes::deserialization_failed, "Invalid MessagePack data"),
						"container_system"});
			}
			case serialization_format::unknown:
			default:
				return kcenon::common::VoidResult(
					kcenon::common::error_info{
						error_codes::invalid_format,
						"Unknown or unsupported serialization format",
						"container_system"});
			}
		}
		catch (const std::bad_alloc&)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::memory_allocation_failed,
					error_codes::make_message(error_codes::memory_allocation_failed),
					"container_system"});
		}
		catch (const std::exception& e)
		{
			return kcenon::common::VoidResult(
				kcenon::common::error_info{
					error_codes::deserialization_failed,
					std::string("Deserialization failed: ") + e.what(),
					"container_system"});
		}
	}
#endif

	// =======================================================================

	size_t value_container::estimate_datas_size_unlocked() const noexcept
	{
		if (!parsed_data_)
		{
			return data_string_.size();
		}
		size_t est = 16;
		for (const auto& u : optimized_units_)
		{
			est += u.name.size() + 12;
			if (u.type == value_types::string_value)
			{
				est += std::get<std::string>(u.data).size();
			}
			else if (u.type != value_types::null_value)
			{
				est += 16;
			}
		}
		return est;
	}

	void value_container::append_datas_unlocked(std::string& out) const
	{
		if (!parsed_data_)
		{
			out.append(data_string_);
			return;
		}
		out.append("@data={{");
		for (const auto& u : optimized_units_)
		{
			out.push_back('[');
			out.append(u.name);
			out.push_back(',');
			out.append(get_string_from_type(u.type));
			out.push_back(',');
			append_variant_text(out, u.data, u.type);
			out.append("];");
		}
		out.append("}};");
	}

	std::string value_container::datas(void) const
	{
		read_lock_guard lock(this);
		if (!parsed_data_)
		{
			return data_string_;
		}
		std::string result;
		result.reserve(estimate_datas_size_unlocked());
		append_datas_unlocked(result);
		return result;
	}

	size_t value_container::memory_footprint() const
	{
		std::shared_lock<std::shared_mutex> lock(mutex_);

		size_t total = sizeof(value_container);

		// Add header strings
		total += source_id_.capacity();
		total += source_sub_id_.capacity();
		total += target_id_.capacity();
		total += target_sub_id_.capacity();
		total += message_type_.capacity();
		total += version_.capacity();

		// Add data string
		total += data_string_.capacity();

		// Add traditional value storage (heap-allocated)

		// Add optimized value storage (stack-allocated)
		total += optimized_units_.capacity() * sizeof(optimized_value);
		for (const auto& ov : optimized_units_)
		{
			total += ov.memory_footprint();
		}

		// Add parsed values cache

		return total;
	}

	pool_stats value_container::get_pool_stats()
	{
#if CONTAINER_USE_MEMORY_POOL
		auto& allocator = internal::pool_allocator::instance();
		auto stats = allocator.get_stats();
		auto small_stats = allocator.get_small_pool_stats();
		auto medium_stats = allocator.get_medium_pool_stats();

		return pool_stats(
			stats.pool_hits,
			stats.pool_misses,
			stats.small_pool_allocs,
			stats.medium_pool_allocs,
			stats.deallocations,
			small_stats.free_blocks + medium_stats.free_blocks
		);
#else
		return pool_stats(0, 0, 0);
#endif
	}

	void value_container::clear_pool()
	{
#if CONTAINER_USE_MEMORY_POOL
		internal::pool_allocator::instance().reset_stats();
#endif
	}






	std::ostream& operator<<(std::ostream& out, value_container& other)
	{
		binary_serializer serializer;
		out << serializer.serialize_to_string(other);
		return out;
	}

	std::ostream& operator<<(std::ostream& out,
							 std::shared_ptr<value_container> other)
	{
		if (other)
		{
			binary_serializer serializer;
			out << serializer.serialize_to_string(*other);
		}
		return out;
	}

	std::string& operator<<(std::string& out, value_container& other)
	{
		binary_serializer serializer;
		out = serializer.serialize_to_string(other);
		return out;
	}

	std::string& operator<<(std::string& out,
							std::shared_ptr<value_container> other)
	{
		if (other)
		{
			binary_serializer serializer;
			out = serializer.serialize_to_string(*other);
		}
		else
			out.clear();
		return out;
	}

	// =======================================================================
	// Metrics Export Implementation (Issue #230)
	// =======================================================================

	std::string value_container::metrics_to_json() const
	{
		auto& m = metrics_manager::get();

		std::string result;
		result.reserve(2048);  // Pre-allocate for performance

		result += "{\n";
		result += "  \"operations\": {\n";
		result += "    \"reads\": " + std::to_string(m.operations.reads.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"writes\": " + std::to_string(m.operations.writes.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"serializations\": " + std::to_string(m.operations.serializations.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"deserializations\": " + std::to_string(m.operations.deserializations.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"copies\": " + std::to_string(m.operations.copies.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"moves\": " + std::to_string(m.operations.moves.load(std::memory_order_relaxed)) + "\n";
		result += "  },\n";

		result += "  \"timing\": {\n";
		result += "    \"total_serialize_ns\": " + std::to_string(m.timing.total_serialize_ns.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"total_deserialize_ns\": " + std::to_string(m.timing.total_deserialize_ns.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"total_read_ns\": " + std::to_string(m.timing.total_read_ns.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"total_write_ns\": " + std::to_string(m.timing.total_write_ns.load(std::memory_order_relaxed)) + "\n";
		result += "  },\n";

		result += "  \"latency\": {\n";
		result += "    \"serialize\": {\n";
		result += "      \"p50_ns\": " + std::to_string(m.serialize_latency.p50()) + ",\n";
		result += "      \"p95_ns\": " + std::to_string(m.serialize_latency.p95()) + ",\n";
		result += "      \"p99_ns\": " + std::to_string(m.serialize_latency.p99()) + ",\n";
		result += "      \"p999_ns\": " + std::to_string(m.serialize_latency.p999()) + ",\n";
		result += "      \"max_ns\": " + std::to_string(m.serialize_latency.max_ns.load(std::memory_order_relaxed)) + ",\n";
		result += "      \"avg_ns\": " + std::to_string(m.serialize_latency.avg()) + "\n";
		result += "    },\n";
		result += "    \"deserialize\": {\n";
		result += "      \"p50_ns\": " + std::to_string(m.deserialize_latency.p50()) + ",\n";
		result += "      \"p95_ns\": " + std::to_string(m.deserialize_latency.p95()) + ",\n";
		result += "      \"p99_ns\": " + std::to_string(m.deserialize_latency.p99()) + ",\n";
		result += "      \"p999_ns\": " + std::to_string(m.deserialize_latency.p999()) + ",\n";
		result += "      \"max_ns\": " + std::to_string(m.deserialize_latency.max_ns.load(std::memory_order_relaxed)) + ",\n";
		result += "      \"avg_ns\": " + std::to_string(m.deserialize_latency.avg()) + "\n";
		result += "    },\n";
		result += "    \"read\": {\n";
		result += "      \"p50_ns\": " + std::to_string(m.read_latency.p50()) + ",\n";
		result += "      \"p95_ns\": " + std::to_string(m.read_latency.p95()) + ",\n";
		result += "      \"p99_ns\": " + std::to_string(m.read_latency.p99()) + ",\n";
		result += "      \"p999_ns\": " + std::to_string(m.read_latency.p999()) + ",\n";
		result += "      \"max_ns\": " + std::to_string(m.read_latency.max_ns.load(std::memory_order_relaxed)) + ",\n";
		result += "      \"avg_ns\": " + std::to_string(m.read_latency.avg()) + "\n";
		result += "    },\n";
		result += "    \"write\": {\n";
		result += "      \"p50_ns\": " + std::to_string(m.write_latency.p50()) + ",\n";
		result += "      \"p95_ns\": " + std::to_string(m.write_latency.p95()) + ",\n";
		result += "      \"p99_ns\": " + std::to_string(m.write_latency.p99()) + ",\n";
		result += "      \"p999_ns\": " + std::to_string(m.write_latency.p999()) + ",\n";
		result += "      \"max_ns\": " + std::to_string(m.write_latency.max_ns.load(std::memory_order_relaxed)) + ",\n";
		result += "      \"avg_ns\": " + std::to_string(m.write_latency.avg()) + "\n";
		result += "    }\n";
		result += "  },\n";

		result += "  \"simd\": {\n";
		result += "    \"simd_operations\": " + std::to_string(m.simd.simd_operations.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"scalar_fallbacks\": " + std::to_string(m.simd.scalar_fallbacks.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"bytes_processed_simd\": " + std::to_string(m.simd.bytes_processed_simd.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"utilization_percent\": " + std::to_string(m.simd.utilization()) + "\n";
		result += "  },\n";

		result += "  \"cache\": {\n";
		result += "    \"key_index_hits\": " + std::to_string(m.cache.key_index_hits.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"key_index_misses\": " + std::to_string(m.cache.key_index_misses.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"value_cache_hits\": " + std::to_string(m.cache.value_cache_hits.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"value_cache_misses\": " + std::to_string(m.cache.value_cache_misses.load(std::memory_order_relaxed)) + ",\n";
		result += "    \"key_index_hit_rate_percent\": " + std::to_string(m.cache.key_index_hit_rate()) + ",\n";
		result += "    \"value_cache_hit_rate_percent\": " + std::to_string(m.cache.value_cache_hit_rate()) + "\n";
		result += "  }\n";

		result += "}";

		return result;
	}

	std::string value_container::metrics_to_prometheus() const
	{
		auto& m = metrics_manager::get();

		std::string result;
		result.reserve(4096);  // Pre-allocate for performance

		// Operation counters
		result += "# HELP container_operations_total Total number of container operations\n";
		result += "# TYPE container_operations_total counter\n";
		result += "container_operations_total{operation=\"read\"} " + std::to_string(m.operations.reads.load(std::memory_order_relaxed)) + "\n";
		result += "container_operations_total{operation=\"write\"} " + std::to_string(m.operations.writes.load(std::memory_order_relaxed)) + "\n";
		result += "container_operations_total{operation=\"serialize\"} " + std::to_string(m.operations.serializations.load(std::memory_order_relaxed)) + "\n";
		result += "container_operations_total{operation=\"deserialize\"} " + std::to_string(m.operations.deserializations.load(std::memory_order_relaxed)) + "\n";
		result += "container_operations_total{operation=\"copy\"} " + std::to_string(m.operations.copies.load(std::memory_order_relaxed)) + "\n";
		result += "container_operations_total{operation=\"move\"} " + std::to_string(m.operations.moves.load(std::memory_order_relaxed)) + "\n";

		// Timing totals
		result += "# HELP container_operation_duration_nanoseconds_total Total time spent in operations\n";
		result += "# TYPE container_operation_duration_nanoseconds_total counter\n";
		result += "container_operation_duration_nanoseconds_total{operation=\"serialize\"} " + std::to_string(m.timing.total_serialize_ns.load(std::memory_order_relaxed)) + "\n";
		result += "container_operation_duration_nanoseconds_total{operation=\"deserialize\"} " + std::to_string(m.timing.total_deserialize_ns.load(std::memory_order_relaxed)) + "\n";
		result += "container_operation_duration_nanoseconds_total{operation=\"read\"} " + std::to_string(m.timing.total_read_ns.load(std::memory_order_relaxed)) + "\n";
		result += "container_operation_duration_nanoseconds_total{operation=\"write\"} " + std::to_string(m.timing.total_write_ns.load(std::memory_order_relaxed)) + "\n";

		// Latency percentiles - serialize
		result += "# HELP container_serialize_latency_nanoseconds Serialize operation latency percentiles\n";
		result += "# TYPE container_serialize_latency_nanoseconds summary\n";
		result += "container_serialize_latency_nanoseconds{quantile=\"0.5\"} " + std::to_string(m.serialize_latency.p50()) + "\n";
		result += "container_serialize_latency_nanoseconds{quantile=\"0.95\"} " + std::to_string(m.serialize_latency.p95()) + "\n";
		result += "container_serialize_latency_nanoseconds{quantile=\"0.99\"} " + std::to_string(m.serialize_latency.p99()) + "\n";
		result += "container_serialize_latency_nanoseconds{quantile=\"0.999\"} " + std::to_string(m.serialize_latency.p999()) + "\n";
		result += "container_serialize_latency_nanoseconds_max " + std::to_string(m.serialize_latency.max_ns.load(std::memory_order_relaxed)) + "\n";
		result += "container_serialize_latency_nanoseconds_count " + std::to_string(m.serialize_latency.sample_count.load(std::memory_order_relaxed)) + "\n";

		// Latency percentiles - deserialize
		result += "# HELP container_deserialize_latency_nanoseconds Deserialize operation latency percentiles\n";
		result += "# TYPE container_deserialize_latency_nanoseconds summary\n";
		result += "container_deserialize_latency_nanoseconds{quantile=\"0.5\"} " + std::to_string(m.deserialize_latency.p50()) + "\n";
		result += "container_deserialize_latency_nanoseconds{quantile=\"0.95\"} " + std::to_string(m.deserialize_latency.p95()) + "\n";
		result += "container_deserialize_latency_nanoseconds{quantile=\"0.99\"} " + std::to_string(m.deserialize_latency.p99()) + "\n";
		result += "container_deserialize_latency_nanoseconds{quantile=\"0.999\"} " + std::to_string(m.deserialize_latency.p999()) + "\n";
		result += "container_deserialize_latency_nanoseconds_max " + std::to_string(m.deserialize_latency.max_ns.load(std::memory_order_relaxed)) + "\n";
		result += "container_deserialize_latency_nanoseconds_count " + std::to_string(m.deserialize_latency.sample_count.load(std::memory_order_relaxed)) + "\n";

		// Latency percentiles - read
		result += "# HELP container_read_latency_nanoseconds Read operation latency percentiles\n";
		result += "# TYPE container_read_latency_nanoseconds summary\n";
		result += "container_read_latency_nanoseconds{quantile=\"0.5\"} " + std::to_string(m.read_latency.p50()) + "\n";
		result += "container_read_latency_nanoseconds{quantile=\"0.95\"} " + std::to_string(m.read_latency.p95()) + "\n";
		result += "container_read_latency_nanoseconds{quantile=\"0.99\"} " + std::to_string(m.read_latency.p99()) + "\n";
		result += "container_read_latency_nanoseconds{quantile=\"0.999\"} " + std::to_string(m.read_latency.p999()) + "\n";
		result += "container_read_latency_nanoseconds_max " + std::to_string(m.read_latency.max_ns.load(std::memory_order_relaxed)) + "\n";
		result += "container_read_latency_nanoseconds_count " + std::to_string(m.read_latency.sample_count.load(std::memory_order_relaxed)) + "\n";

		// Latency percentiles - write
		result += "# HELP container_write_latency_nanoseconds Write operation latency percentiles\n";
		result += "# TYPE container_write_latency_nanoseconds summary\n";
		result += "container_write_latency_nanoseconds{quantile=\"0.5\"} " + std::to_string(m.write_latency.p50()) + "\n";
		result += "container_write_latency_nanoseconds{quantile=\"0.95\"} " + std::to_string(m.write_latency.p95()) + "\n";
		result += "container_write_latency_nanoseconds{quantile=\"0.99\"} " + std::to_string(m.write_latency.p99()) + "\n";
		result += "container_write_latency_nanoseconds{quantile=\"0.999\"} " + std::to_string(m.write_latency.p999()) + "\n";
		result += "container_write_latency_nanoseconds_max " + std::to_string(m.write_latency.max_ns.load(std::memory_order_relaxed)) + "\n";
		result += "container_write_latency_nanoseconds_count " + std::to_string(m.write_latency.sample_count.load(std::memory_order_relaxed)) + "\n";

		// SIMD metrics
		result += "# HELP container_simd_operations_total Total SIMD operations performed\n";
		result += "# TYPE container_simd_operations_total counter\n";
		result += "container_simd_operations_total " + std::to_string(m.simd.simd_operations.load(std::memory_order_relaxed)) + "\n";
		result += "# HELP container_scalar_fallbacks_total Total scalar fallback operations\n";
		result += "# TYPE container_scalar_fallbacks_total counter\n";
		result += "container_scalar_fallbacks_total " + std::to_string(m.simd.scalar_fallbacks.load(std::memory_order_relaxed)) + "\n";
		result += "# HELP container_simd_bytes_processed_total Total bytes processed via SIMD\n";
		result += "# TYPE container_simd_bytes_processed_total counter\n";
		result += "container_simd_bytes_processed_total " + std::to_string(m.simd.bytes_processed_simd.load(std::memory_order_relaxed)) + "\n";
		result += "# HELP container_simd_utilization_ratio SIMD utilization ratio\n";
		result += "# TYPE container_simd_utilization_ratio gauge\n";
		result += "container_simd_utilization_ratio " + std::to_string(m.simd.utilization() / 100.0) + "\n";

		// Cache metrics
		result += "# HELP container_cache_hits_total Total cache hits\n";
		result += "# TYPE container_cache_hits_total counter\n";
		result += "container_cache_hits_total{cache=\"key_index\"} " + std::to_string(m.cache.key_index_hits.load(std::memory_order_relaxed)) + "\n";
		result += "container_cache_hits_total{cache=\"value\"} " + std::to_string(m.cache.value_cache_hits.load(std::memory_order_relaxed)) + "\n";
		result += "# HELP container_cache_misses_total Total cache misses\n";
		result += "# TYPE container_cache_misses_total counter\n";
		result += "container_cache_misses_total{cache=\"key_index\"} " + std::to_string(m.cache.key_index_misses.load(std::memory_order_relaxed)) + "\n";
		result += "container_cache_misses_total{cache=\"value\"} " + std::to_string(m.cache.value_cache_misses.load(std::memory_order_relaxed)) + "\n";
		result += "# HELP container_cache_hit_ratio Cache hit ratio\n";
		result += "# TYPE container_cache_hit_ratio gauge\n";
		result += "container_cache_hit_ratio{cache=\"key_index\"} " + std::to_string(m.cache.key_index_hit_rate() / 100.0) + "\n";
		result += "container_cache_hit_ratio{cache=\"value\"} " + std::to_string(m.cache.value_cache_hit_rate() / 100.0) + "\n";

		return result;
	}

	bool value_container::deserialize_values(std::string_view data,
											 bool parse_only_header)
	{
		if (!optimized_units_.empty())
		{
			optimized_units_.clear();
		}
		invalidate_unit_index_unlocked();
		changed_data_ = false;

		std::string_view full_match;
		std::string_view inner_view;
		if (!find_tagged_section(data, "@data=", 0, full_match, inner_view))
		{
			data_string_ = "@data={{}}";
			parsed_data_ = true;
			return false;
		}

		if (parse_only_header)
		{
			if (full_match.data() != data_string_.data() ||
				full_match.size() != data_string_.size())
			{
				data_string_.assign(full_match);
			}
			parsed_data_ = false;
			return true;
		}
		parsed_data_ = true;

		bool parse_ok = true;
		for_each_data_item(inner_view,
			[this, &parse_ok](std::string_view name_sv,
							  value_types vt,
							  std::string_view val_sv) -> bool {
				optimized_value ov;
				ov.name.assign(name_sv);
				ov.type = vt;

				switch (vt)
				{
				case value_types::null_value:
					ov.data = std::monostate{};
					break;
				case value_types::bool_value:
					ov.data = (val_sv == "true" || val_sv == "1");
					break;
				case value_types::short_value:
				{
					short v = 0;
					if (!parse_integral_sv(val_sv, v)) { parse_ok = false; return false; }
					ov.data = v;
					break;
				}
				case value_types::ushort_value:
				{
					unsigned short v = 0;
					if (!parse_integral_sv(val_sv, v)) { parse_ok = false; return false; }
					ov.data = v;
					break;
				}
				case value_types::int_value:
				{
					int v = 0;
					if (!parse_integral_sv(val_sv, v)) { parse_ok = false; return false; }
					ov.data = v;
					break;
				}
				case value_types::uint_value:
				{
					unsigned int v = 0;
					if (!parse_integral_sv(val_sv, v)) { parse_ok = false; return false; }
					ov.data = v;
					break;
				}
				case value_types::long_value:
				{
					long v = 0;
					if (!parse_integral_sv(val_sv, v)) { parse_ok = false; return false; }
					ov.data = v;
					break;
				}
				case value_types::ulong_value:
				{
					unsigned long v = 0;
					if (!parse_integral_sv(val_sv, v)) { parse_ok = false; return false; }
					ov.data = v;
					break;
				}
				case value_types::llong_value:
				{
					long long v = 0;
					if (!parse_integral_sv(val_sv, v)) { parse_ok = false; return false; }
					ov.data = v;
					break;
				}
				case value_types::ullong_value:
				{
					unsigned long long v = 0;
					if (!parse_integral_sv(val_sv, v)) { parse_ok = false; return false; }
					ov.data = v;
					break;
				}
				case value_types::float_value:
				{
					float v = 0.0f;
					if (!parse_float_sv(val_sv, v)) { parse_ok = false; return false; }
					ov.data = v;
					break;
				}
				case value_types::double_value:
				{
					double v = 0.0;
					if (!parse_float_sv(val_sv, v)) { parse_ok = false; return false; }
					ov.data = v;
					break;
				}
				case value_types::string_value:
					ov.data = std::string(val_sv);
					break;
				case value_types::bytes_value:
				{
					ov.data = std::vector<uint8_t>(val_sv.begin(), val_sv.end());
					break;
				}
				case value_types::container_value:
				{
					auto nested = std::make_shared<value_container>();
					if (!val_sv.empty() && nested->deserialize_impl(val_sv, false))
					{
						ov.data = std::move(nested);
					}
					else
					{
						ov.data = std::monostate{};
					}
					break;
				}
				default:
					ov.data = std::monostate{};
					break;
				}

				optimized_units_.push_back(std::move(ov));
				return true;
			});

		if (!parse_ok)
		{
			optimized_units_.clear();
			invalidate_unit_index_unlocked();
			data_string_ = "@data={{}}";
			return false;
		}

		// Update data_string_ after inner_view traversal (data may alias data_string_)
		if (full_match.data() != data_string_.data() ||
			full_match.size() != data_string_.size())
		{
			data_string_.assign(full_match);
		}
		return true;
	}

	void value_container::parsing(std::string_view source_name,
								  std::string_view target_name,
								  std::string_view target_value,
								  std::string& target_variable)
	{
		if (source_name == target_name)
		{
			// Optimized trim using string_view operations
			// This avoids creating intermediate strings and multiple erase operations
			if (target_value.empty())
			{
				target_variable.clear();
				return;
			}

			// Find first non-space character
			size_t start = target_value.find_first_not_of(' ');
			if (start == std::string_view::npos)
			{
				// All spaces
				target_variable.clear();
				return;
			}

			// Find last non-space character
			size_t end = target_value.find_last_not_of(' ');

			// Create trimmed string in one operation (reduced memory allocations)
			target_variable = std::string(target_value.substr(start, end - start + 1));
		}
	}
} // namespace kcenon::container
