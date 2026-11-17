#include "Scenarios.h"

#include <DearModdingUI/Client.h>

#include <algorithm>
#include <array>
#include <format>
#include <memory>
#include <string>
#include <vector>

namespace DearModdingUIPreview
{
	namespace
	{
		struct StressPage
		{
			std::string id;
			std::string name;
			std::string category;
			std::string categoryName;
			std::string summary;
		};

		struct BridgedClient
		{
			const char* id;
			const char* name;
			const char* source;
		};

		constexpr const char* kLongSource = "A Very Long Navigation Bridge Source Label for Layout Stress";
		constexpr const char* kScriptSource = "Synthetic Configuration Bridge";

		constexpr std::array kBridged{
			BridgedClient{ "preview.navigation.long-a", "Navigation Long Source Alpha", kLongSource },
			BridgedClient{ "preview.navigation.long-b", "Navigation Long Source Beta", kLongSource },
			BridgedClient{ "preview.navigation.long-c", "Navigation Long Source Gamma", kLongSource },
			BridgedClient{ "preview.navigation.long-d", "Navigation Long Source Delta", kLongSource },
			BridgedClient{ "preview.navigation.script-a", "Navigation Script Alpha", kScriptSource },
			BridgedClient{ "preview.navigation.script-b", "Navigation Script Beta", kScriptSource },
			BridgedClient{ "preview.navigation.script-c", "Navigation Script Gamma", kScriptSource },
			BridgedClient{ "preview.navigation.script-d", "Navigation Script Delta", kScriptSource },
			BridgedClient{ "preview.navigation.script-e", "Navigation Script Epsilon", kScriptSource }
		};

		const std::vector<StressPage> kBridgedPages{
			{ "overview", "Overview", "", "", "Synthetic navigation-only bridge." },
			{ "tuning", "Tuning", "configuration", "Configuration", "Generic bridged configuration controls." },
			{ "diagnostics", "Diagnostics", "diagnostics", "Diagnostics", "A category intentionally matching its page name." }
		};

		constexpr std::array kCategoryIds{ "general", "gameplay", "controls", "visuals", "advanced" };
		constexpr std::array kCategoryNames{ "General", "Gameplay", "Controls", "Visuals", "Advanced" };
		constexpr std::array kIcons{
			"gear", "wrench", "puzzle-piece", "sliders", "heart", "map-trifold",
			"shield", "crosshair", "speaker-high", "leaf", "flask", "sparkle"
		};

		// Clients live as long as the process; the host keeps their pointers.
		std::vector<std::unique_ptr<dmui::Client>> g_clients;

		void AddPages(dmui::Client& a_client, const std::vector<StressPage>& a_pages)
		{
			std::vector<std::string> categories;
			for (const auto& page : a_pages)
			{
				if (page.category.empty() || std::ranges::contains(categories, page.category))
					continue;
				a_client.AddCategory({ .id = page.category, .name = page.categoryName,
					.sortKey = static_cast<int32_t>(categories.size()) });
				categories.push_back(page.category);
			}
			int32_t sortKey{};
			for (const auto& page : a_pages)
			{
				a_client.AddPage({ .id = page.id, .name = page.name, .category = page.category,
						.summary = page.summary, .sortKey = sortKey },
					[page] {
						namespace ui = dmui::ui;
						if (ui::Section section{ "page", { .title = page.name.c_str() } })
							ui::Text(page.summary, { .tone = ui::Tone::kMuted });
					});
				sortKey += 10;
			}
		}

		dmui::Client& Connect(dmui::ClientInfo a_info)
		{
			auto& client = *g_clients.emplace_back(std::make_unique<dmui::Client>(std::move(a_info)));
			(void)client.Connect();
			return client;
		}
	}

	void Scenarios::RegisterNavigationStress()
	{
		for (const auto& bridged : kBridged)
			AddPages(Connect({ .id = bridged.id, .name = bridged.name, .version = { 0, 1 },
				.icon = "share-network", .bridgeSource = bridged.source }), kBridgedPages);

		std::vector<StressPage> pages;
		for (size_t index = 0; index < 40; ++index)
		{
			const auto category = index / 8;
			pages.push_back({ std::format("page-{:02}", index + 1),
				std::format("{} options {:02}", kCategoryNames[category], index + 1),
				kCategoryIds[category], kCategoryNames[category], "48 mods with 40 pages each." });
		}
		for (size_t index = 0; index < 48; ++index)
			AddPages(Connect({ .id = std::format("preview.navigation.mod-{:02}", index + 1),
				.name = std::format("Example Mod {:02}", index + 1), .version = { 0, 1 },
				.icon = kIcons[index % kIcons.size()] }), pages);
	}
}
