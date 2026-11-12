#pragma once

#include <Support/SizedStruct.h>

#include <cstddef>
#include <optional>
#include <span>
#include <vector>

namespace DearModdingUI
{
	// A client's sized structs as we know them: borrowed if the same size, else copied.
	template <Support::SizedStruct T>
	class SizedList
	{
	public:
		// Nothing for a null array or a struct smaller than the first minor's.
		[[nodiscard]] static std::optional<SizedList> Read(const T* a_first, size_t a_count)
		{
			const auto array = Support::SizedArray<T>::Read(a_first, a_count);
			if (!array)
				return std::nullopt;
			SizedList list;
			if (a_count == 0 || a_first->structSize == sizeof(T))
			{
				list.m_view = { a_first, a_count };
				return list;
			}
			list.m_copy.reserve(a_count);
			for (size_t index = 0; index < a_count; ++index)
				list.m_copy.push_back((*array)[index]);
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
