#include <DearModdingUI/host/Status.h>

#include <DearModdingUI/localization/Localization.h>

#include <algorithm>
#include <limits>
#include <memory>
#include <type_traits>

namespace DearModdingUI
{
	const ClientStatus* FindClientStatus(
		std::span<const ClientStatus> a_statuses,
		DMUI_ClientHandle a_client) noexcept
	{
		const auto found = std::ranges::find(
			a_statuses,
			a_client,
			&ClientStatus::client);
		return found == a_statuses.end() ? nullptr : std::to_address(found);
	}

	const char* StatusSeverityLabel(
		DMUI_Severity a_severity,
		bool a_localized) noexcept
	{
		switch (a_severity)
		{
		case DMUI_SEVERITY_INFO:
			return Localization::Text({ "$DMUI_Status_SeverityInfo", "Info" }, a_localized);
		case DMUI_SEVERITY_SUCCESS:
			return Localization::Text({ "$DMUI_Status_SeveritySuccess", "Success" }, a_localized);
		case DMUI_SEVERITY_WARNING:
			return Localization::Text({ "$DMUI_Status_SeverityWarning", "Warning" }, a_localized);
		case DMUI_SEVERITY_ERROR:
			return Localization::Text({ "$DMUI_Status_SeverityError", "Error" }, a_localized);
		default:
			return Localization::Text({ "$DMUI_Status_SeverityUnknown", "Unknown" }, a_localized);
		}
	}

	const char* ClientStatusLabel(
		bool a_callbackFailed,
		const ClientStatus* a_status,
		bool a_localized) noexcept
	{
		if (a_callbackFailed)
			return Localization::Text({ "$DMUI_Status_ClientUnavailable", "Unavailable" }, a_localized);
		if (a_status)
			return StatusSeverityLabel(a_status->severity, a_localized);
		return Localization::Text({ "$DMUI_Status_ClientReady", "Ready" }, a_localized);
	}

	std::vector<ClientStatus> RollupClientStatuses(
		std::span<const ClientStatus> a_statuses)
	{
		std::vector<ClientStatus> rollups;
		for (const auto& status : a_statuses)
		{
			if (status.client == DMUI_INVALID_CLIENT_HANDLE ||
				!IsValidStatusSeverity(status.severity))
				continue;
			const auto found = std::ranges::find(
				rollups,
				status.client,
				&ClientStatus::client);
			if (found == rollups.end())
				rollups.push_back(status);
			else if (status.severity > found->severity)
				found->severity = status.severity;
		}
		std::ranges::sort(rollups, {}, &ClientStatus::client);
		return rollups;
	}

	DMUI_Result StatusModel::Set(
		StatusOwnerKind a_ownerKind,
		std::string_view a_owner,
		DMUI_Severity a_severity,
		std::string_view a_message,
		StatusClock::time_point a_now) noexcept
	{
		return SetImpl(
			a_ownerKind,
			DMUI_INVALID_CLIENT_HANDLE,
			{},
			a_owner,
			a_severity,
			a_message,
			a_now);
	}

	DMUI_Result StatusModel::SetClient(
		DMUI_ClientHandle a_client,
		std::string_view a_clientId,
		std::string_view a_owner,
		DMUI_Severity a_severity,
		std::string_view a_message,
		StatusClock::time_point a_now) noexcept
	{
		if (a_client == DMUI_INVALID_CLIENT_HANDLE)
			return DMUI_RESULT_INVALID_ARGUMENT;
		return SetImpl(
			StatusOwnerKind::kClient,
			a_client,
			a_clientId,
			a_owner,
			a_severity,
			a_message,
			a_now);
	}

	DMUI_Result StatusModel::SetImpl(
		StatusOwnerKind a_ownerKind,
		DMUI_ClientHandle a_client,
		std::string_view a_clientId,
		std::string_view a_owner,
		DMUI_Severity a_severity,
		std::string_view a_message,
		StatusClock::time_point a_now) noexcept
	{
		if (a_owner.empty() ||
			a_message.empty() ||
			!IsValidStatusSeverity(a_severity))
			return DMUI_RESULT_INVALID_ARGUMENT;

		try
		{
			StatusMessage next;
			next.ownerKind = a_ownerKind;
			next.severity = a_severity;
			next.clientId.assign(a_clientId);
			next.owner.assign(a_owner);
			next.message.assign(a_message);
			next.createdAt = a_now;
			next.persistent = IsPersistentStatus(a_severity);

			const std::scoped_lock lock{ m_mutex };
			const auto nextGeneration =
				m_generation == (std::numeric_limits<uint64_t>::max)() ?
				uint64_t{ 1 } :
				m_generation + 1;
			next.generation = nextGeneration;

			static_assert(std::is_nothrow_move_constructible_v<StatusMessage> &&
				std::is_nothrow_move_assignable_v<StatusMessage>);
			if (a_client != DMUI_INVALID_CLIENT_HANDLE)
			{
				// Prepare the only extra copy before committing either published status.
				auto clientStatus = next;
				const auto found = std::ranges::find(
					m_clientStatuses,
					a_client,
					&std::pair<DMUI_ClientHandle, StatusMessage>::first);
				if (found == m_clientStatuses.end())
					m_clientStatuses.emplace_back(a_client, std::move(clientStatus));
				else
					found->second = std::move(clientStatus);
			}

			m_generation = nextGeneration;
			m_current = std::move(next);
			m_revision.Advance();
			return DMUI_RESULT_OK;
		}
		catch (...)
		{
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
	}

	std::optional<StatusMessage> StatusModel::Snapshot(
		StatusClock::time_point a_now) noexcept
	{
		try
		{
			const std::scoped_lock lock{ m_mutex };
			if (m_current &&
				!m_current->persistent &&
				a_now >= m_current->createdAt + kTransientStatusLifetime)
			{
				m_current.reset();
				m_revision.Advance();
			}
			auto shown = m_current;
			if (shown)
			{
				Localization::Translate(shown->owner, shown->clientId);
				Localization::Translate(shown->message, shown->clientId);
				shown->attributedText = shown->owner + ": " + shown->message;
			}
			return shown;
		}
		catch (...)
		{
			return std::nullopt;
		}
	}

	std::vector<ClientStatus> StatusModel::SnapshotClientStatuses(
		StatusClock::time_point a_now) noexcept
	{
		try
		{
			const std::scoped_lock lock{ m_mutex };
			if (std::erase_if(m_clientStatuses, [&](const auto& a_entry) {
					return !a_entry.second.persistent &&
						a_now >= a_entry.second.createdAt + kTransientStatusLifetime;
				}))
				m_revision.Advance();
			std::vector<ClientStatus> statuses;
			statuses.reserve(m_clientStatuses.size());
			for (const auto& [client, message] : m_clientStatuses)
				statuses.push_back({ client, message.severity });
			return RollupClientStatuses(statuses);
		}
		catch (...)
		{
			return {};
		}
	}

	bool StatusModel::Dismiss(uint64_t a_generation) noexcept
	{
		const std::scoped_lock lock{ m_mutex };
		if (!m_current ||
			!m_current->persistent ||
			m_current->generation != a_generation)
			return false;
		std::erase_if(m_clientStatuses, [&](const auto& a_entry) {
			return a_entry.second.generation == a_generation;
		});
		m_current.reset();
		m_revision.Advance();
		return true;
	}

	uint64_t StatusModel::Revision() const noexcept
	{
		return m_revision.Current();
	}
}
