#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>
#include <span>
#include <vector>

// Each side touches only the bytes inside structSize, so a minor can append.
namespace DearModdingUI::Support
{
	template <class T>
	concept SizedStruct = requires(T a_value) {
		{ a_value.structSize } -> std::same_as<uint32_t&>;
	} && offsetof(T, structSize) == 0;

	// The size a type had when it was introduced; a smaller struct is malformed.
	template <SizedStruct T>
	inline constexpr uint32_t kIntroducedSize{ sizeof(T) };

	template <SizedStruct T>
	[[nodiscard]] constexpr T MakeSized() noexcept
	{
		T value{};
		value.structSize = sizeof(T);
		return value;
	}

	// A caller's struct as this build knows it; fields the caller lacks are zero.
	template <SizedStruct T>
	[[nodiscard]] std::optional<T> ReadSized(const T* a_source) noexcept
	{
		if (!a_source || a_source->structSize < kIntroducedSize<T>)
			return std::nullopt;
		auto value = MakeSized<T>();
		std::memcpy(
			static_cast<void*>(&value),
			a_source,
			(std::min<size_t>)(a_source->structSize, sizeof(T)));
		value.structSize = sizeof(T);
		return value;
	}

	// Fills a caller's struct inside its own size and zeroes what this build lacks.
	template <SizedStruct T>
	[[nodiscard]] bool WriteSized(T* a_target, const T& a_value) noexcept
	{
		if (!a_target || a_target->structSize < kIntroducedSize<T>)
			return false;
		const auto size = a_target->structSize;
		const auto known = (std::min<size_t>)(size, sizeof(T));
		std::memcpy(static_cast<void*>(a_target), &a_value, known);
		std::memset(reinterpret_cast<std::byte*>(a_target) + known, 0, size - known);
		a_target->structSize = size;
		return true;
	}

	// A caller's array as this build knows it: borrowed at our size, else copied.
	template <SizedStruct T>
	class SizedList
	{
	public:
		// Nothing for a null array or elements smaller than the type began with.
		[[nodiscard]] static std::optional<SizedList> Read(const T* a_first, size_t a_count)
		{
			SizedList list;
			if (a_count == 0)
				return list;
			if (!a_first || a_first->structSize < kIntroducedSize<T>)
				return std::nullopt;
			const size_t stride{ a_first->structSize };
			if (stride == sizeof(T))
			{
				list.m_view = { a_first, a_count };
				return list;
			}
			list.m_copy.resize(a_count, MakeSized<T>());
			for (size_t index = 0; index < a_count; ++index)
			{
				std::memcpy(
					static_cast<void*>(&list.m_copy[index]),
					reinterpret_cast<const std::byte*>(a_first) + index * stride,
					(std::min)(stride, sizeof(T)));
				list.m_copy[index].structSize = sizeof(T);
			}
			list.m_view = list.m_copy;
			return list;
		}

		SizedList(const SizedList&) = delete;
		SizedList& operator=(const SizedList&) = delete;
		SizedList(SizedList&&) noexcept = default;
		SizedList& operator=(SizedList&&) noexcept = default;

		[[nodiscard]] std::span<const T> View() const noexcept { return m_view; }

	private:
		SizedList() noexcept = default;

		std::vector<T> m_copy;
		std::span<const T> m_view;
	};
}
