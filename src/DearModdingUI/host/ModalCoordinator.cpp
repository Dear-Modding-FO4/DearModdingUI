#include <DearModdingUI/host/ModalCoordinator.h>
#include <DearModdingUI/controls/Controls.h>

#include <imgui/imgui_internal.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <string>
#include <vector>

namespace DearModdingUI::ModalCoordinator
{
	namespace
	{
		enum class State { kPending, kOpen, kClosed };
		struct Popup
		{
			Owner owner;
			ImGuiID id;
			State state{ State::kPending };
			// The last frame its page drew, and the last it was begun.
			int frame{};
			int begun{};
			ImVec2 anchor{};
		};
		std::vector<Popup> s_popups;
		DMUI_DialogHandle s_dialog{};
		std::atomic<ImGuiID> s_dialogPopup{};
		bool s_dialogOpened{};
		std::atomic_bool s_closePages{};
		std::atomic_bool s_modalActive{};

		ImGuiID PageSeed(Owner a_owner) noexcept
		{
			auto seed = ImHashData(&a_owner.client, sizeof(a_owner.client));
			return ImHashData(&a_owner.page, sizeof(a_owner.page), seed);
		}

		ImGuiID PopupId(Owner a_owner, const char* a_id) noexcept
		{
			const auto local = ImGui::GetID(a_id);
			return ImHashData(&local, sizeof(local), PageSeed(a_owner));
		}

		bool NativeOpen(ImGuiID a_id) noexcept
		{
			return ImGui::GetCurrentContext() &&
				ImGui::IsPopupOpen(a_id, ImGuiPopupFlags_AnyPopupLevel);
		}

		ImGuiID ModalId(ImGuiID a_id) noexcept
		{
			char label[64]{};
			std::snprintf(label, sizeof(label), "###dmui.modal.%u", a_id);
			return ImHashStr(label);
		}

		void Refresh() noexcept
		{
			for (auto& popup : s_popups)
				if (popup.state == State::kOpen && !NativeOpen(popup.id))
					popup.state = State::kClosed;
			s_modalActive.store(
				s_dialog && (!s_dialogOpened || NativeOpen(DialogPopupId())),
				std::memory_order_release);
		}

		void CloseToLevel(int a_level) noexcept
		{
			auto& stack = GImGui->OpenPopupStack;
			if (a_level < 0 || a_level >= stack.Size)
				return;
			auto* focus = a_level ? stack[a_level - 1].Window : stack[a_level].RestoreNavWindow;
			// Native fallback skips newly appearing parents and can close an extra level.
			ImGui::ClosePopupToLevel(a_level, false);
			if (focus)
				ImGui::FocusWindow(focus, ImGuiFocusRequestFlags_RestoreFocusedChild);
		}

		void CloseNative(ImGuiID a_id) noexcept
		{
			if (auto* context = ImGui::GetCurrentContext())
				for (int level = 0; level < context->OpenPopupStack.Size; ++level)
					if (context->OpenPopupStack[level].PopupId == a_id)
					{
						CloseToLevel(level);
						break;
					}
		}

		bool BeginModal(ImGuiID a_id, const char* a_title, bool* a_open,
			ImGuiWindowFlags a_flags)
		{
			const auto title = std::string(a_title, ImGui::FindRenderedTextEnd(a_title)) +
				"###dmui.modal." + std::to_string(a_id);
			// GetCurrentWindow would mark the implicit Debug window as used.
			auto* parent = GImGui->CurrentWindow;
			const auto seed = parent->IDStack.back();
			// BeginPopupModal hashes its label, whereas OpenPopupEx accepts an ID.
			parent->IDStack.back() = 0;
			ImGui::SetNextWindowBgAlpha(1.0f);
			ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(),
				ImGuiCond_Appearing, { 0.5f, 0.5f });
			const auto visible = BeginPopupModalWithRoundedTitleBarButtons(
				title.c_str(), a_open, a_flags);
			parent->IDStack.back() = seed;
			return visible;
		}

		Popup* Find(Owner a_owner, const char* a_id) noexcept
		{
			const auto id = PopupId(a_owner, a_id);
			const auto found = std::ranges::find(s_popups, id, &Popup::id);
			return found == s_popups.end() ? nullptr : &*found;
		}

	}

	bool ReserveDialog(DMUI_DialogHandle a_dialog) noexcept
	{
		Refresh();
		if (s_dialog || (ImGui::GetCurrentContext() && ImGui::GetTopMostPopupModal()))
			return false;
		s_modalActive.store(true, std::memory_order_release);
		s_dialog = a_dialog;
		s_dialogPopup = 0;
		s_dialogOpened = false;
		return true;
	}

	void ReleaseDialog(DMUI_DialogHandle a_dialog) noexcept
	{
		if (s_dialog != a_dialog)
			return;
		CloseNative(DialogPopupId());
		s_dialog = 0;
		s_dialogPopup = 0;
		s_dialogOpened = false;
		Refresh();
	}

	ImGuiID DialogPopupId() noexcept
	{
		const auto id = s_dialogPopup.load(std::memory_order_acquire);
		return id ? ModalId(id) : 0;
	}

	bool BeginDialog(const char* a_title, bool* a_open)
	{
		if (!s_dialog)
			return false;
		if (!s_dialogOpened)
		{
			s_dialogPopup = ImHashData(&s_dialog, sizeof(s_dialog), ImHashStr("dmui.dialog"));
			ImGui::OpenPopupEx(DialogPopupId());
			s_dialogOpened = true;
		}
		if (!NativeOpen(DialogPopupId()))
		{
			if (a_open)
				*a_open = false;
			return false;
		}
		SetNextWrappedModalWidth();
		return BeginModal(s_dialogPopup, a_title, a_open, ImGuiWindowFlags_AlwaysAutoResize);
	}

	namespace
	{
		void Close(Popup& a_popup) noexcept
		{
			if (a_popup.state == State::kOpen)
				CloseNative(a_popup.id);
			a_popup.state = State::kClosed;
		}

		void Erase(const Popup* a_popup) noexcept
		{
			s_popups.erase(s_popups.begin() + (a_popup - s_popups.data()));
		}
	}

	// An entry the host closed stays until the client's next begin is told.
	bool BeginPopup(
		Owner a_owner, const char* a_id, bool& a_open, const PopupPlacement* a_placement)
	{
		Refresh();
		auto* popup = Find(a_owner, a_id);
		if (!a_open)
		{
			if (popup)
			{
				Close(*popup);
				Erase(popup);
			}
			return false;
		}
		if (popup && popup->state == State::kClosed)
		{
			Erase(popup);
			a_open = false;
			return false;
		}
		if (!popup)
		{
			s_popups.push_back({ a_owner, PopupId(a_owner, a_id) });
			popup = &s_popups.back();
			popup->anchor = { ImGui::GetItemRectMin().x, ImGui::GetItemRectMax().y };
		}
		popup->frame = popup->begun = ImGui::GetFrameCount();
		if (popup->state == State::kPending)
		{
			// A popup waits for a dialog to leave.
			if (s_dialog || ImGui::GetTopMostPopupModal())
				return false;
			ImGui::OpenPopupEx(popup->id);
			popup->state = State::kOpen;
			if (a_placement)
				ImGui::SetNextWindowPos(
					a_placement->position, ImGuiCond_Appearing, a_placement->pivot);
			else
				ImGui::SetNextWindowPos(popup->anchor, ImGuiCond_Appearing);
		}
		return ImGui::BeginPopupEx(
			popup->id,
			ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
				ImGuiWindowFlags_NoSavedSettings);
	}

	void KeepPopup(Owner a_owner, const char* a_id) noexcept
	{
		if (auto* popup = Find(a_owner, a_id))
			popup->begun = ImGui::GetFrameCount();
	}

	void EndPopup() noexcept
	{
		ImGui::EndPopup();
		Refresh();
	}

	void ClosePage(DMUI_PageHandle a_page) noexcept
	{
		for (auto& popup : s_popups)
			if (popup.owner.page == a_page)
				Close(popup);
		Refresh();
	}

	void ClosePages() noexcept
	{
		for (auto& popup : s_popups)
			Close(popup);
		Refresh();
	}

	void NotifyMenuClosed() noexcept
	{
		s_closePages.store(true, std::memory_order_release);
	}

	void BeginFrame() noexcept
	{
		if (s_closePages.exchange(false, std::memory_order_acq_rel))
			ClosePages();
	}

	void TouchPage(DMUI_PageHandle a_page) noexcept
	{
		for (auto& popup : s_popups)
			if (popup.owner.page == a_page)
				popup.frame = ImGui::GetFrameCount();
	}

	void FinishFrame() noexcept
	{
		BeginFrame();
		const auto frame = ImGui::GetFrameCount();
		for (auto& popup : s_popups)
			if (popup.frame != frame || popup.begun != frame)
				Close(popup);
		// A page that drew without its popup no longer wants it.
		std::erase_if(s_popups, [=](const Popup& a_popup) {
			return a_popup.frame == frame && a_popup.begun != frame;
		});
		Refresh();
	}

	void Dismiss(ImGuiID a_id, size_t a_depth) noexcept
	{
		auto* context = ImGui::GetCurrentContext();
		if (context && a_depth &&
			static_cast<size_t>(context->OpenPopupStack.Size) == a_depth &&
			context->OpenPopupStack.back().PopupId == a_id)
			CloseToLevel(static_cast<int>(a_depth - 1));
		Refresh();
	}

	bool HasModal() noexcept
	{
		return s_modalActive.load(std::memory_order_acquire);
	}
}
