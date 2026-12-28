#pragma once

#include <DearModdingUI/MCM/Compatibility.h>
#include <DearModdingUI/MCM/ImageRendering.h>

#include <DearModdingUI/Fields.h>

#include <string>
#include <vector>

namespace DearModdingUI::MCM
{
	// The bridge's only client-kit consumer: draws and declares one bound page.
	class PageAdapter
	{
	public:
		// Build after binding; the page, its rows, and the catalog stay put.
		PageAdapter(
			MappedPage& a_page,
			const Support::TextCatalog& a_catalog,
			PageClips a_clips);

		PageAdapter(const PageAdapter&) = delete;
		PageAdapter& operator=(const PageAdapter&) = delete;

		// For Client::AddPage, which needs it for as long as the client.
		[[nodiscard]] const dmui::Fields<MappedPage>& Fields() const noexcept
		{
			return fields_;
		}

		void Draw();
		// Releases what the page holds only while it is open.
		void Close();

	private:
		enum class Slot : uint8_t
		{
			kNone,
			kSection,
			kDeclared,
			kText,
			kImage,
			kReadOnly,
			kKeybind,
			kLocalToggle,
			kUnsupported,
			kAction
		};

		struct Entry
		{
			Slot slot{ Slot::kNone };
			// Unique within the mod, which declared fields must be.
			std::string id;
		};

		void Declare(size_t a_index);
		void DrawSection(
			size_t a_begin,
			size_t a_end,
			const std::vector<RowView>& a_views);
		void DrawRow(size_t a_index, const RowView& a_view);
		void DrawDeclared(size_t a_index, const RowView& a_view);
		void DrawText(const MappedRow& a_row, const RowView& a_view) const;
		void DrawReadOnly(
			size_t a_index,
			const RowView& a_view) const;
		void DrawKeybind(size_t a_index, const RowView& a_view) const;
		void DrawLocalToggle(
			size_t a_index,
			const RowView& a_view) const;
		void DrawUnsupported(
			size_t a_index,
			const RowView& a_view) const;
		void DrawAction(size_t a_index, const RowView& a_view) const;

		MappedPage& page_;
		const Support::TextCatalog& catalog_;
		PageClips clips_;
		std::vector<Entry> entries_;
		dmui::Fields<MappedPage> fields_;
	};
}
