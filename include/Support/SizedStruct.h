#pragma once

#include <algorithm>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <optional>

// ABI structs start with structSize, set by whoever allocated them. Each side
// touches only the bytes inside that size, so a minor version can append fields.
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

	// An array of structs, walked by its first element's structSize.
	template <SizedStruct T>
	class SizedArray
	{
	public:
		[[nodiscard]] static std::optional<SizedArray> Read(
			const T* a_first,
			size_t a_count) noexcept
		{
			if (a_count == 0)
				return SizedArray{};
			if (!a_first || a_first->structSize < kIntroducedSize<T>)
				return std::nullopt;
			return SizedArray{ a_first, a_count, a_first->structSize };
		}

		[[nodiscard]] size_t size() const noexcept { return m_count; }

		[[nodiscard]] T operator[](size_t a_index) const noexcept
		{
			auto value = MakeSized<T>();
			std::memcpy(
				static_cast<void*>(&value),
				reinterpret_cast<const std::byte*>(m_first) + a_index * m_stride,
				(std::min<size_t>)(m_stride, sizeof(T)));
			value.structSize = sizeof(T);
			return value;
		}

	private:
		SizedArray() noexcept = default;
		SizedArray(const T* a_first, size_t a_count, uint32_t a_stride) noexcept :
			m_first(a_first), m_count(a_count), m_stride(a_stride)
		{}

		const T* m_first{};
		size_t m_count{};
		uint32_t m_stride{};
	};
}
