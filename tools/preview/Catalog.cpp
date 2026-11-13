#include <DearModdingUI/Client.h>

#include <array>
#include <string>
#include <vector>

// One client that draws every row, section, and control, for looking at them.
namespace
{
	namespace ui = dmui::ui;

	enum class Quality
	{
		kLow,
		kMedium,
		kHigh
	};

	struct State
	{
		bool enabled{ true };
		bool labeled{};
		float strength{ 0.8f };
		int32_t samples{ 8 };
		float distance{ 1200.0f };
		double gain{ 1.0 };
		Quality quality{ Quality::kMedium };
		Quality filter{ Quality::kLow };
		Quality mode{ Quality::kHigh };
		uint32_t tint{ 0x8899AAFF };
		uint32_t accent{ 0x33CC66FF };
		std::string key{ "Ctrl+F5" };
		std::string padKey;
		std::array<float, 3> offset{ 0.0f, 1.0f, 2.0f };
		std::array<int32_t, 2> size{ 1920, 1080 };
		std::vector<std::string> names{ "Sanctuary", "Diamond City" };
	};

	constexpr float kDefaultStrength{ 0.5f };
	State g_state;
	dmui::Client g_client{ { .id = "preview_catalog", .name = "Control Catalog",
		.version = { 1, 0 }, .icon = "squares-four" } };

	const std::array kQualities{
		ui::ChoiceOption<Quality>{ Quality::kLow, "Low" },
		ui::ChoiceOption<Quality>{ Quality::kMedium, "Medium", "Balanced cost." },
		ui::ChoiceOption<Quality>{ Quality::kHigh, "High", "Needs a fast card.", false }
	};

	void DrawRows()
	{
		ui::Text("Rows stand alone and still line up.", { .tone = ui::Tone::kMuted });
		if (ui::Field field{ "plain", { .label = "Plain row" } })
			ui::Text("Client content");
		if (ui::Field field{ "help", { .label = "With help", .help = "A second line under the label that wraps when it is long." } })
			ui::Toggle("value", g_state.enabled);
		if (ui::Field field{ "changed", { .label = "Changed, with Reset",
				.changed = g_state.strength != kDefaultStrength,
				.onReset = [] { g_state.strength = kDefaultStrength; } } })
			ui::Numeric("value", g_state.strength, { .min = 0, .max = 1 });
		if (ui::Field field{ "restart", { .label = "Needs a restart", .restartRequired = true } })
			ui::Toggle("value", g_state.labeled, { .label = "Labeled toggle" });

		ui::Text("A note between rows starts a new run.", { .tone = ui::Tone::kMuted });
		if (ui::Field field{ "info", { .label = "Info feedback" } })
		{
			ui::Text("Value");
			field.Feedback(dmui::Severity::kInfo, "Applies after the menu reopens.");
		}
		if (ui::Field field{ "warning", { .label = "Warning feedback" } })
		{
			ui::Text("Value");
			field.Feedback(dmui::Severity::kWarning, "This option may affect gameplay timing.");
		}
		if (ui::Field field{ "error", { .label = "Error feedback" } })
		{
			ui::Text("Value");
			field.Feedback(dmui::Severity::kError, "Minimum cannot exceed maximum.");
		}
		if (ui::Field field{ "span", { .label = "Full span", .fullSpan = true } })
			ui::Text("The client's content takes the whole width under the label.");
		if (ui::Field field{ "bare", { .fullSpan = true } })
			ui::Text("A full-span row with no label is all the client's.");
	}

	void DrawSections()
	{
		if (ui::Section section{ "titled", { .title = "Titled" } })
		{
			if (ui::Field field{ "a", { .label = "First" } })
				ui::Toggle("value", g_state.enabled);
			if (ui::Field field{ "b", { .label = "Second" } })
				ui::Toggle("value", g_state.enabled);
		}
		if (ui::Section section{ "counted", { .title = "Counted and collapsible", .icon = "list", .count = 2, .collapsible = true } })
		{
			if (ui::Field field{ "a", { .label = "First" } })
				ui::Toggle("value", g_state.enabled);
			if (ui::Section inner{ "nested", { .title = "Nested", .collapsible = true } })
			{
				if (ui::Field field{ "a", { .label = "Inside the nested section" } })
					ui::Toggle("value", g_state.enabled);
			}
		}
		if (ui::Section section{ "closed", { .title = "Starts collapsed", .collapsible = true, .collapsed = true } })
			ui::Text("Hidden until opened.");
		if (ui::Section section{ "rule" })
			ui::Text("A section with no title is a plain rule.");
	}

	void DrawControls()
	{
		if (ui::Section section{ "numbers", { .title = "Numbers" } })
		{
			if (ui::Field field{ "slider", { .label = "Slider" } })
				ui::Numeric("value", g_state.strength, { .min = 0, .max = 1, .format = "%.2f" });
			if (ui::Field field{ "stepped", { .label = "Stepped slider", .help = "Whole steps of 2." } })
				ui::Numeric("value", g_state.samples, { .min = 2, .max = 32, .step = 2 });
			if (ui::Field field{ "drag", { .label = "Drag with a unit" } })
				ui::Numeric("value", g_state.distance, { .min = 0, .format = "%.0f", .unit = "m", .style = ui::NumericStyle::kDrag, .dragSpeed = 10 });
			if (ui::Field field{ "input", { .label = "Typed input" } })
				ui::Numeric("value", g_state.gain, { .style = ui::NumericStyle::kInput });
			if (ui::Field field{ "vector3", { .label = "Vector of three" } })
				ui::Vector("value", g_state.offset, { .format = "%.1f" });
			if (ui::Field field{ "vector2", { .label = "Vector of two", .help = "Whole numbers with a unit." } })
				ui::Vector("value", g_state.size, { .min = 1, .unit = "px" });
		}
		if (ui::Section section{ "choices", { .title = "Choices" } })
		{
			if (ui::Field field{ "dropdown", { .label = "Dropdown" } })
				ui::Choice("value", g_state.quality, kQualities);
			if (ui::Field field{ "buttons", { .label = "Buttons" } })
				ui::Choice("value", g_state.filter, kQualities, { .style = ui::ChoiceStyle::kButtons });
			if (ui::Field field{ "list", { .label = "List" } })
				ui::Choice("value", g_state.mode, kQualities, { .style = ui::ChoiceStyle::kList });
			if (ui::Field field{ "toggle", { .label = "Toggle" } })
				ui::Toggle("value", g_state.enabled);
		}
		if (ui::Section section{ "colors", { .title = "Colors" } })
		{
			if (ui::Field field{ "alpha", { .label = "With alpha" } })
				ui::ColorEdit("value", g_state.tint, { .alpha = true });
			static const std::array kPresets{
				ui::ColorPreset{ "Pip-Boy green", 0x33CC66FF },
				ui::ColorPreset{ "Amber", 0xFFB642FF, "The New Vegas look." },
				ui::ColorPreset{ "Blue", 0x2ECFFFFF }
			};
			if (ui::Field field{ "presets", { .label = "With presets" } })
				ui::ColorEdit("value", g_state.accent, { .presets = kPresets, .presetsLabel = "Presets" });
		}
		if (ui::Section section{ "keys", { .title = "Keys and lists" } })
		{
			if (ui::Field field{ "key", { .label = "Key capture" } })
				ui::KeyCapture("value", g_state.key, { .allowClear = true });
			if (ui::Field field{ "pad", { .label = "Controller capture", .help = "Unbound." } })
				ui::KeyCapture("value", g_state.padKey, { .gamepad = true });
			if (ui::Field field{ "conflict", { .label = "Key capture with a warning" } })
				ui::KeyCapture("value", g_state.key, { .warning = "Also bound to Quick Save.", .readOnly = true });
			if (ui::Field field{ "names", { .label = "String list", .fullSpan = true } })
				ui::StringList("value", g_state.names, { .addHint = "Add a place" });
		}
	}
}

void RegisterPreviewCatalog()
{
	if (!g_client.Connect())
		return;
	g_client.AddPage({ .id = "rows", .name = "Rows", .icon = "rows" }, DrawRows);
	g_client.AddPage({ .id = "sections", .name = "Sections", .icon = "list" }, DrawSections);
	g_client.AddPage({ .id = "controls", .name = "Controls", .icon = "sliders" }, DrawControls);
}
