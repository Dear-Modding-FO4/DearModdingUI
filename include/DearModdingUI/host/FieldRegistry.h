#pragma once

#include <DearModdingUI/API.h>

#include <cstdint>
#include <deque>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace DearModdingUI
{
	struct DeclaredSection
	{
		std::string id;
		std::string title;
	};

	// One declared field, with everything it points to copied.
	struct DeclaredField
	{
		DeclaredField() = default;
		// The descriptor points into this object, so it stays where it was built.
		DeclaredField(const DeclaredField&) = delete;
		DeclaredField& operator=(const DeclaredField&) = delete;

		DMUI_FieldKind kind{};
		DMUI_FieldDeclarationFlags flags{};
		std::string id;
		std::string label;
		std::string help;
		std::string pageId;
		std::string searchWords;
		// TEXT only.
		std::string defaultText;
		// Outermost first.
		std::vector<DeclaredSection> sections;
		DMUI_NumericValue acceptedMinimum{};
		DMUI_NumericValue acceptedMaximum{};
		// The kind's descriptor in this build's layout; its value is the default.
		std::variant<
			DMUI_ToggleDescriptor,
			DMUI_NumericDescriptor,
			DMUI_ChoiceDescriptor,
			DMUI_ColorEditDescriptor,
			DMUI_VectorDescriptor,
			DMUI_KeyCaptureDescriptor,
			DMUI_TextInputOptions> descriptor;
		// What the descriptor's pointers point at.
		std::vector<DMUI_ChoiceOption> options;
		std::vector<DMUI_ColorPreset> presets;
		std::deque<std::string> strings;
	};

	// One client's whole list; replaced as a whole, never edited.
	struct ClientFields
	{
		DMUI_ClientHandle client{ DMUI_INVALID_CLIENT_HANDLE };
		std::string clientId;
		std::deque<DeclaredField> fields;

		[[nodiscard]] const DeclaredField* Find(std::string_view a_id) const noexcept;
	};

	// Any thread. A list a reader holds stays valid after it is replaced.
	namespace FieldRegistry
	{
		// Replaces the client's list; a failure leaves the list it had.
		[[nodiscard]] DMUI_Result Declare(
			DMUI_ClientHandle a_client,
			std::string_view a_clientId,
			const DMUI_FieldDeclaration* a_fields,
			uint32_t a_count) noexcept;
		// Null for a client that declared nothing.
		[[nodiscard]] std::shared_ptr<const ClientFields> Fields(DMUI_ClientHandle a_client) noexcept;
		[[nodiscard]] std::vector<std::shared_ptr<const ClientFields>> All() noexcept;
		// Advances whenever any client's list is replaced.
		[[nodiscard]] uint64_t Revision() noexcept;
	}
}
