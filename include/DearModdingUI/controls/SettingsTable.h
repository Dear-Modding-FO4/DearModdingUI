#pragma once

#include <DearModdingUI/API.h>
#include <DearModdingUI/presentation/VisualDecisions.h>

#include <cstdint>
#include <string_view>

namespace DearModdingUI::SettingsTable
{
	enum class Phase : uint32_t
	{
		kIdle,
		kTable,
		kRow
	};

	class BracketState
	{
	public:
		[[nodiscard]] constexpr DMUI_Result BeginTable(
			DMUI_ClientHandle a_owner) noexcept
		{
			if (m_phase != Phase::kIdle)
				return DMUI_RESULT_UNBALANCED_SCOPE;
			m_owner = a_owner;
			m_phase = Phase::kTable;
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] constexpr DMUI_Result BeginRow(
			DMUI_ClientHandle a_owner) noexcept
		{
			if (m_phase != Phase::kTable || m_owner != a_owner)
				return DMUI_RESULT_UNBALANCED_SCOPE;
			m_phase = Phase::kRow;
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] constexpr DMUI_Result EndRow(
			DMUI_ClientHandle a_owner) noexcept
		{
			if (m_phase != Phase::kRow || m_owner != a_owner)
				return DMUI_RESULT_UNBALANCED_SCOPE;
			m_phase = Phase::kTable;
			return DMUI_RESULT_OK;
		}

		[[nodiscard]] constexpr DMUI_Result EndTable(
			DMUI_ClientHandle a_owner) noexcept
		{
			if (m_phase != Phase::kTable || m_owner != a_owner)
				return DMUI_RESULT_UNBALANCED_SCOPE;
			Reset();
			return DMUI_RESULT_OK;
		}

		constexpr void Reset() noexcept
		{
			m_owner = DMUI_INVALID_CLIENT_HANDLE;
			m_phase = Phase::kIdle;
		}

		[[nodiscard]] constexpr Phase CurrentPhase() const noexcept
		{
			return m_phase;
		}

		[[nodiscard]] constexpr DMUI_ClientHandle Owner() const noexcept
		{
			return m_owner;
		}

	private:
		DMUI_ClientHandle m_owner{ DMUI_INVALID_CLIENT_HANDLE };
		Phase m_phase{ Phase::kIdle };
	};

	[[nodiscard]] constexpr float ResolveResetColumnWidth(
		bool a_hasGlyph,
		float a_labelWidth,
		float a_buttonExtent,
		float a_framePaddingX) noexcept
	{
		return ActionButtonWidth(
			a_hasGlyph,
			a_labelWidth,
			a_buttonExtent,
			a_framePaddingX);
	}

	struct BeginResult
	{
		DMUI_Result result{ DMUI_RESULT_OK };
		bool visible{ false };
	};

	struct FieldEndOptions
	{
		bool resetVisible{ true };
		bool resetEnabled{ false };
	};

	enum class RowLayout : uint32_t
	{
		kLabelValue,
		kFullSpan
	};

	class ClientCallbackGuard
	{
	public:
		explicit ClientCallbackGuard(
			DMUI_ClientHandle a_client,
			bool a_settingsAllowed = true) noexcept;
		~ClientCallbackGuard() noexcept;

		ClientCallbackGuard(const ClientCallbackGuard&) = delete;
		ClientCallbackGuard(ClientCallbackGuard&&) = delete;
		ClientCallbackGuard& operator=(const ClientCallbackGuard&) = delete;
		ClientCallbackGuard& operator=(ClientCallbackGuard&&) = delete;
	};

	[[nodiscard]] bool AcceptsClient(DMUI_ClientHandle a_client) noexcept;
	[[nodiscard]] bool AcceptsFieldClient(
		DMUI_ClientHandle a_client) noexcept;
	[[nodiscard]] BeginResult Begin(
		DMUI_ClientHandle a_owner,
		const char* a_id) noexcept;
	[[nodiscard]] BeginResult BeginRow(
		DMUI_ClientHandle a_owner,
		const char* a_id,
		const char* a_label,
		const char* a_description,
		RowLayout a_layout = RowLayout::kLabelValue) noexcept;
	[[nodiscard]] DMUI_Result EndRow(
		DMUI_ClientHandle a_owner,
		const FieldEndOptions& a_options,
		bool& a_resetPressed) noexcept;
	[[nodiscard]] DMUI_Result End(
		DMUI_ClientHandle a_owner) noexcept;
	[[nodiscard]] BeginResult BeginField(
		DMUI_ClientHandle a_owner,
		const char* a_id,
		const char* a_label,
		const char* a_description,
		RowLayout a_layout) noexcept;
	[[nodiscard]] DMUI_Result SetFieldFeedback(
		DMUI_ClientHandle a_owner,
		DMUI_Severity a_severity,
		std::string_view a_message) noexcept;
	[[nodiscard]] DMUI_Result EndField(
		DMUI_ClientHandle a_owner,
		const FieldEndOptions& a_options,
		bool& a_resetPressed) noexcept;
	void ResetBracketState() noexcept;
}
