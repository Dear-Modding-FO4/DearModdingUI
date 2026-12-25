#include "../support/D3DTestResources.h"
#include "../support/PresentationTestSupport.h"
#include "../support/DearModdingUITestSupport.h"
#include "../../src/DearModdingUI/presentation/notifications/Queue.h"
#include <DearModdingUI/presentation/PresentationServices.h>
#include <imgui/imgui_internal.h>
#include <atomic>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

namespace vmm_tests
{
	using namespace DearModdingUI;
	using support::CreateImageResources;
	using support::presentation::ImGuiFrame;

	void run_presentation_overlay_notification_plot_checks(Runner& runner)
	{
		runner.test("managed overlay settings restore defaults reset and retain absent mods", [] {
			constexpr auto settings =
				"[DMUIOverlay][6d6f64/66726565]\nAnchor=4\nOffset=900,600\nSize=320,200\n\n"
				"[DMUIOverlay][6d6f64/636f726e6572]\nAnchor=3\nOffset=400,300\nSize=320,200\n\n"
				"[DMUIOverlay][6d6f64/6c6567616379]\nOffset=900,600\nSize=320,200\n\n"
				"[DMUIOverlay][6d6f64/687564]\nAnchor=4\nOffset=140,120\nSize=560,300\n\n"
				"[DMUIOverlay][616273656e74/687564]\nOffset=20,30\nSize=200,100\n\n";
			std::string written;
			{
				support::ImGuiTestContext imgui;
				PresentationServices::RegisterOverlaySettings();
				ImGui::LoadIniSettingsFromMemory(settings);
				const struct
				{
					const char* id;
					DMUI_OverlayAnchor anchor;
					DMUI_Vec2 expected;
				} cases[]{
					{ "free", DMUI_OVERLAY_ANCHOR_BOTTOM_RIGHT, { 935, 485 } },
					{ "corner", DMUI_OVERLAY_ANCHOR_FREE, { 25, 35 } },
					{ "legacy", DMUI_OVERLAY_ANCHOR_FREE, { 25, 35 } }
				};
				imgui.BeginWindow("##SavedAnchorTest");
				for (size_t index = 0; index < std::size(cases); ++index)
				{
					const auto& test = cases[index];
					const DMUI_ManagedOverlayOptions options{
						.anchor = test.anchor, .offset = { 25, 35 }, .size = { 200, 100 },
						.opacity = 1, .contentScale = 1
					};
					const auto page = static_cast<DMUI_PageHandle>(120 + index);
					require(PresentationServices::ConfigureOverlay(90, page, &options, "mod", test.id) ==
						DMUI_RESULT_OK, "anchor overlay configure failed");
					const auto label = std::string{ "Anchor overlay " } + std::to_string(index);
					(void)PresentationServices::BeginManagedOverlay(90, page, label, PresentationServices::ManagedOverlayInput::kPassive);
					PresentationServices::EndManagedOverlay();
					DMUI_ManagedOverlayPlacement placement{};
					require(PresentationServices::QueryOverlay(90, page, &placement) == DMUI_RESULT_OK &&
						placement.size.x == 320 && placement.size.y == 200 &&
						placement.position.x == test.expected.x && placement.position.y == test.expected.y &&
						placement.offset.x == 25 && placement.offset.y == 35,
						"saved anchor changed the author's inset or discarded arranged size");
				}
				imgui.EndWindow();

				ImGui::GetIO().FontGlobalScale = 1.5f;
				DMUI_ManagedOverlayOptions options{
					.anchor = DMUI_OVERLAY_ANCHOR_FREE, .offset = { 60, 80 },
					.size = { 520, 260 }, .minimumSize = { 80, 80 }, .opacity = 1,
					.contentScale = 1.25f, .backgroundVisible = 1, .borderVisible = 1,
					.allowArrangement = 1
				};
				const auto configure = [&] {
					require(PresentationServices::ConfigureOverlay(90, 110, &options, "mod", "hud") ==
						DMUI_RESULT_OK, "persisted overlay configure failed");
				};
				const auto draw = [&](DMUI_Vec2 a_position, DMUI_Vec2 a_size) {
					require(PresentationServices::BeginManagedOverlay(90, 110, "Saved overlay", PresentationServices::ManagedOverlayInput::kArrangement) ==
						PresentationServices::ManagedOverlayBeginResult::kVisible, "saved overlay did not open");
					PresentationServices::EndManagedOverlay();
					DMUI_ManagedOverlayPlacement placement{};
					require(PresentationServices::QueryOverlay(90, 110, &placement) == DMUI_RESULT_OK &&
						placement.position.x == a_position.x && placement.position.y == a_position.y &&
						placement.size.x == a_size.x && placement.size.y == a_size.y,
						"saved or default geometry was not applied");
				};
				configure();
				imgui.BeginWindow("##SavedOverlayTest");
				draw({ 210, 180 }, { 560, 300 });
				imgui.EndWindow();

				options.offset = { 100, 100 };
				options.size = { 640, 340 };
				configure();
				DMUI_ManagedOverlayPlacement beforeDraw{};
				require(PresentationServices::QueryOverlay(90, 110, &beforeDraw) == DMUI_RESULT_OK &&
					beforeDraw.size.x == 560 && beforeDraw.size.y == 300,
					"configuration replaced reported geometry before presentation");
				imgui.BeginWindow("##SavedOverlayTest");
				draw({ 150, 150 }, options.size);
				imgui.EndWindow();

				imgui.BeginWindow("##SavedOverlayTest");
				ImGui::SetWindowPos("Saved overlay", { 240, 210 });
				ImGui::SetWindowSize("Saved overlay", { 600, 320 });
				configure();
				draw({ 240, 210 }, { 600, 320 });
				imgui.EndWindow();

				GImGui->SettingsDirtyTimer = 0;
				require(PresentationServices::ResetOverlay(91, 110) == DMUI_RESULT_PAGE_NOT_FOUND &&
					PresentationServices::ResetOverlay(90, 110) == DMUI_RESULT_OK,
					"overlay reset rejected its owner or accepted a foreign owner");
				require(GImGui->SettingsDirtyTimer > 0, "reset did not dirty settings");
				imgui.BeginWindow("##SavedOverlayTest");
				draw({ 150, 150 }, options.size);
				imgui.EndWindow();
				written = ImGui::SaveIniSettingsToMemory();
			}

			support::ImGuiTestContext imgui;
			PresentationServices::RegisterOverlaySettings();
			ImGui::LoadIniSettingsFromMemory(written.c_str());
			const DMUI_ManagedOverlayOptions options{
				.anchor = DMUI_OVERLAY_ANCHOR_FREE, .offset = { 60, 80 },
				.size = { 520, 260 }, .opacity = 1, .contentScale = 1
			};
			imgui.BeginWindow("##ReloadOverlayTest");
			for (const bool absent : { false, true })
			{
				const DMUI_PageHandle page = absent ? 131 : 130;
				require(PresentationServices::ConfigureOverlay(90, page, &options, absent ? "absent" : "mod", "hud") ==
					DMUI_RESULT_OK, "reloaded overlay configure failed");
				(void)PresentationServices::BeginManagedOverlay(90, page, absent ? "Absent" : "Reset",
					PresentationServices::ManagedOverlayInput::kPassive);
				PresentationServices::EndManagedOverlay();
				DMUI_ManagedOverlayPlacement placement{};
				require(PresentationServices::QueryOverlay(90, page, &placement) == DMUI_RESULT_OK &&
					placement.position.x == options.offset.x && placement.position.y == options.offset.y &&
					placement.size.x == (absent ? 200 : 520) && placement.size.y == (absent ? 100 : 260),
					"reset retained its record or write dropped an absent mod");
			}
			imgui.EndWindow();
		});

		runner.test("worker toasts own their payload and request a frame for presentation", [] {
			using namespace support::host;
			Registry registry;
			CallbackState state;
			const auto client = AddClient(registry, "toast.mod", "Registered Mod", state);
			auto resources = CreateImageResources();
			PresentationServices::SetDevice(resources.device.Get());
			std::string message = std::string(1000, '\n') + "Worker message";
			const auto expected = message;
			const DMUI_NotificationDescriptor descriptor{
				DMUI_STATUS_SEVERITY_INFO, message.c_str(), 250, "Optional title"
			};
			std::atomic<size_t> failures{};
			std::vector<std::jthread> workers;
			for (int index = 0; index < 4; ++index)
				workers.emplace_back([&] {
					for (int post = 0; post < 25; ++post)
					{
						if (PresentationServices::PostNotification(registry, client, &descriptor) != DMUI_RESULT_OK)
							++failures;
						(void)PresentationServices::HasFrameDemand();
					}
				});
			workers.clear();
			for (auto& byte : message)
				byte = 'x';
			const auto snapshot = PresentationServices::Notifications::Snapshot();
			require(failures == 0 && snapshot.Pending().size() == 1 &&
					snapshot.Pending().front().count == 100 &&
					snapshot.Pending().front().clientName == "Registered Mod" &&
					snapshot.Pending().front().title == "Optional title" &&
					snapshot.Pending().front().message == expected,
				"concurrent posting lost entries, attribution, or the copied payload");
			require(PresentationServices::HasFrameDemand(), "queued toast did not request a frame");
			{
				ImGuiFrame frame;
				PresentationServices::DrawNotifications(false);
				const auto drawn = PresentationServices::Notifications::Snapshot();
				require(!drawn.Visible().empty() && drawn.Visible().front().lastUpdate.has_value(),
					"toast was not presented");
			}
			PresentationServices::InvalidateDevice();
			require(!PresentationServices::HasFrameDemand(),
				"backend teardown retained presentation demand");
			PresentationServices::SetDevice(resources.device.Get());
			require(!PresentationServices::HasFrameDemand(),
				"backend recovery revived a discarded notification");
			PresentationServices::InvalidateDevice();
		});
	}
}
