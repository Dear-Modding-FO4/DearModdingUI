#include "Catalog.h"

#include <DearModdingUI/Client.h>
#include <DearModdingUI/Draw.h>
#include <DearModdingUI/ImGui.h>
#include <DearModdingUI/TextInput.h>
#include <DearModdingUI/TextView.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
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
		bool popup{ true };
		uint32_t imageSize{ 64 };
		bool imagesCreated{};
		std::string dialogResult{ "No dialog answered yet." };
		dmui::TextLog log{ 200 };
		ui::TextViewState logView;
		dmui::TextLog console{ 200 };
		ui::TextViewState consoleView;
		dmui::TextInputValue command{ "player.setav health 100" };
	};

	constexpr float kDefaultStrength{ 0.5f };
	State g_state;
	dmui::Client g_client{ { .id = "preview_catalog", .name = "Control Catalog",
		.version = { 1, 0 }, .icon = "squares-four" } };

	// After g_client: both must go before the client they belong to.
	dmui::Image g_pixels;
	dmui::Image g_missing;
	dmui::DialogSession g_confirm;
	dmui::DialogSession g_entry;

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
		if (ui::Field field{ "restart", { .label = "Read at startup" } })
		{
			ui::Toggle("value", g_state.labeled, { .label = "Labeled toggle" });
			if (g_state.labeled)
				field.Feedback(dmui::Severity::kWarning, "Restart the game to apply this change.");
		}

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
		if (ui::Field field{ "long", { .label = "Long warning" } })
		{
			ui::Text("Value");
			field.Feedback(dmui::Severity::kWarning,
				"Changing this while a quest stage is running can leave scripts waiting on an event "
				"that never arrives, so the quest stalls until you reload an earlier save. Set it "
				"from the main menu, or before you start the quest, and keep a backup save.");
		}
		if (ui::Field field{ "span", { .label = "Full span", .fullSpan = true } })
			ui::Text("The client's content takes the whole width under the label.");
		if (ui::Field field{ "bare", { .fullSpan = true } })
			ui::Text("A full-span row with no label is all the client's.");

		{
			const ui::Disabled disabled;
			const ui::Id id{ "scoped" };
			if (ui::Field field{ "greyed", { .label = "Disabled, in an id scope" } })
				ui::Toggle("value", g_state.enabled);
		}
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
		if (ui::Section section{ "detail", { .title = "With text on the right", .detail = "2026 - 12 - 28", .collapsible = true } })
			ui::Text("The text stays while the section is closed.");
		if (ui::Section section{ "closed", { .title = "Starts collapsed", .collapsible = true, .collapsed = true } })
		{
			ui::Text("Hidden until opened.");
			if (ui::Field field{ "hidden", { .label = "A row in a closed section" } })
				ui::Toggle("value", g_state.enabled);
		}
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
		if (ui::Section section{ "tooltip", { .title = "Tooltip" } })
		{
			ui::Button({ .label = "Hover or focus this button" });
			if (ui::Tooltip tooltip{})
				ui::Text("A tooltip for the last piece drawn.");
		}
	}

	void DrawLayouts()
	{
		if (ui::Section section{ "line", { .title = "A line of cells" } })
		{
			ui::Text("Fit, fit, fill, and 8 units.", { .tone = ui::Tone::kMuted });
			if (ui::Layout line{ "kinds", { ui::Fit(), ui::Fit(), ui::Fill(), ui::Units(8) } })
			{
				line.Next();
				ui::Button({ .label = "Fit" });
				line.Next();
				ui::Button({ .label = "Also fit" });
				line.Next();
				ui::Button({ .label = "Fill takes the rest" });
				line.Next();
				ui::Button({ .label = "8 units" });
			}
			ui::Text("Fill weights 1 and 3.", { .tone = ui::Tone::kMuted });
			if (ui::Layout line{ "weights", { ui::Fill(1), ui::Fill(3) } })
			{
				line.Next();
				ui::ProgressBar(0.25f, { .overlayText = "1" });
				line.Next();
				ui::ProgressBar(0.75f, { .overlayText = "3" });
			}
			ui::Text("Seven cells in three columns: cells past the last start a new line.", { .tone = ui::Tone::kMuted });
			if (ui::Layout grid{ "grid", { ui::Fill(), ui::Fill(), ui::Fill() } })
			{
				for (int index = 0; index < 7; ++index)
				{
					const ui::Id id{ index };
					grid.Next();
					ui::Button({ .label = "Cell" });
				}
			}
			ui::Text("Six cells of 12 units: cells that do not fit wrap.", { .tone = ui::Tone::kMuted });
			if (ui::Layout wrap{ "wrap", { ui::Units(12), ui::Units(12), ui::Units(12), ui::Units(12), ui::Units(12), ui::Units(12) } })
			{
				for (int index = 0; index < 6; ++index)
				{
					const ui::Id id{ index };
					wrap.Next();
					ui::Button({ .label = "12 units" });
				}
			}
		}
		if (ui::Section section{ "heights", { .title = "Heights on a line" } })
		{
			ui::Text("Cells are centered on their line; panels reach its bottom.", { .tone = ui::Tone::kMuted });
			if (ui::Layout line{ "panels", { ui::Fit(), ui::Fill(), ui::Fill() } })
			{
				line.Next();
				ui::Text("Centered");
				line.Next();
				if (ui::Panel panel{ "short" })
					ui::Text("One line.");
				line.Next();
				if (ui::Panel panel{ "tall" })
				{
					ui::Text("Three");
					ui::Text("lines");
					ui::Text("here.");
				}
			}
		}
		if (ui::Section section{ "column", { .title = "A column in a panel 16 units tall" } })
		{
			if (ui::Panel panel{ "console", { .heightUnits = 16 } })
			{
				if (ui::Layout column{ "column", ui::kVertical, { ui::Units(2), ui::Fill(), ui::Fit() } })
				{
					column.Next();
					ui::Text("A 2 unit cell, a fill cell, and a fit cell.", { .tone = ui::Tone::kMuted });
					column.Next();
					ui::TextView("log", g_state.log, g_state.logView);
					column.Next();
					ui::Button({ .label = "The fit cell stays under the fill cell" });
				}
			}
		}
	}

	// Words in different styles, joined into one line.
	struct StyledLine
	{
		std::string text;
		std::vector<ui::TextSpan> spans;

		StyledLine& Add(std::string_view a_text, const ui::SpanStyle& a_style = {})
		{
			spans.push_back(ui::MakeSpan(text.size(), a_text.size(), a_style));
			text += a_text;
			return *this;
		}
	};

	std::span<const ui::TextSpan> StyleCommand(std::string_view a_text)
	{
		static std::vector<ui::TextSpan> spans;
		spans.clear();
		const std::array styles{
			ui::SpanStyle{ .color = 0x7FC8FFFF, .bold = true },
			ui::SpanStyle{ .color = 0xE8C07DFF, .italic = true },
			ui::SpanStyle{ .color = 0xB5E890FF }
		};
		size_t word{};
		for (size_t begin = 0; begin < a_text.size() && word < styles.size(); ++word)
		{
			const auto end = (std::min)(a_text.find(' ', begin), a_text.size());
			spans.push_back(ui::MakeSpan(begin, end - begin, styles[word]));
			begin = end + 1;
		}
		return spans;
	}

	void DrawText()
	{
		StyledLine line;
		line.Add("It is ").Add("IMPORTANT", { .bold = true }).Add(" to restart after toggling.");
		ui::Text(line.text, { .spans = line.spans });
		line = {};
		line.Add("Plain, ").Add("bold", { .bold = true }).Add(", ").Add("italic", { .italic = true })
			.Add(", ").Add("both", { .bold = true, .italic = true })
			.Add(", ").Add("a bold warning", { .tone = ui::Tone::kWarning, .bold = true })
			.Add(", ").Add("an italic error", { .tone = ui::Tone::kError, .italic = true })
			.Add(", ").Add("bold and underlined", { .bold = true, .underline = true })
			.Add(", ").Add("any color", { .color = 0xC792EAFF, .bold = true }).Add(".");
		ui::Text(line.text, { .wrap = true, .spans = line.spans });
		if (ui::Section section{ "console", { .title = "Console" } })
		{
			if (ui::Panel panel{ "output", { .heightUnits = 8 } })
				ui::TextView("console", g_state.console, g_state.consoleView);
			ui::TextInput("command", g_state.command, { .styler = StyleCommand });
		}
	}

	void FillConsole()
	{
		const ui::SpanStyle command{ .color = 0x7FC8FFFF, .bold = true };
		const ui::SpanStyle note{ .tone = ui::Tone::kMuted, .italic = true };
		StyledLine line;
		line.Add("> ", { .tone = ui::Tone::kMuted }).Add("player.getav", command).Add(" ")
			.Add("health", { .color = 0xE8C07DFF, .italic = true });
		g_state.console.Add(line.text, line.spans);
		line = {};
		line.Add("GetActorValue: ").Add("Health", { .bold = true }).Add(" >> ")
			.Add("115.00", { .color = 0xB5E890FF, .bold = true }).Add("  base value", note);
		g_state.console.Add(line.text, line.spans);
		line = {};
		line.Add("Warning", { .tone = ui::Tone::kWarning, .bold = true }).Add(": ")
			.Add("MyMod.esp", { .color = 0xC792EAFF }).Add(" is ").Add("missing", { .tone = ui::Tone::kError, .bold = true });
		g_state.console.Add(line.text, line.spans);
	}

	void DrawTables()
	{
		if (ui::Section section{ "sorted", { .title = "Sortable, 500 rows, 10 units tall" } })
		{
			if (ui::Table table{ "rows", { .rowCount = 500, .heightUnits = 10, .sortable = true,
					.columns = { { .label = "Row", .cell = ui::Units(6), .defaultSort = true },
						{ .label = "Name" }, { .label = "Action", .cell = ui::Fit() } } } })
			{
				for (const auto row : table.Rows())
				{
					const auto shown = table.SortDescending() ? 499 - row : row;
					const ui::Id id{ shown };
					table.Next();
					ui::Text(std::to_string(shown));
					table.Next(shown % 5 == 0 ? ui::CellOptions{ .background = 0x33CC6640 } : ui::CellOptions{});
					ui::Text("Settlement " + std::to_string(shown));
					table.Next();
					ui::Button({ .label = "Visit" });
				}
			}
		}
		if (ui::Section section{ "plain", { .title = "No header, every row drawn" } })
		{
			if (ui::Table table{ "facts", { .noHeader = true,
					.columns = { { .label = "Key", .cell = ui::Units(10) }, { .label = "Value" } } } })
			{
				for (const auto* key : { "Units column", "Fill column" })
				{
					const ui::Id id{ key };
					table.Next();
					ui::Text(key);
					table.Next();
					ui::Button({ .label = "A button fills a fill column" });
				}
			}
		}
		if (ui::Section section{ "popup", { .title = "Popup" } })
		{
			if (ui::Button({ .label = "Open the popup" }))
				g_state.popup = true;
			if (ui::Popup popup{ "menu", g_state.popup })
			{
				ui::Text("Opens under the last piece.", { .tone = ui::Tone::kMuted });
				if (ui::Selectable("Close"))
					g_state.popup = false;
			}
		}
	}

	// RGBA8 gradient with a checker, so a resize and the image's size both show.
	std::vector<uint8_t> MakePixels(uint32_t a_size)
	{
		std::vector<uint8_t> pixels(size_t{ a_size } * a_size * 4);
		for (uint32_t y = 0; y < a_size; ++y)
		{
			for (uint32_t x = 0; x < a_size; ++x)
			{
				auto* texel = &pixels[(size_t{ y } * a_size + x) * 4];
				texel[0] = static_cast<uint8_t>(x * 255 / a_size);
				texel[1] = static_cast<uint8_t>(y * 255 / a_size);
				texel[2] = ((x * 8 / a_size + y * 8 / a_size) & 1) ? 255 : 90;
				texel[3] = 255;
			}
		}
		return pixels;
	}

	void MakePixelImage()
	{
		const auto pixels = MakePixels(g_state.imageSize);
		const dmui::Pixels description{ .width = g_state.imageSize, .height = g_state.imageSize,
			.data = pixels.data(), .byteCount = pixels.size() };
		if (g_pixels)
			g_pixels.Update(description);
		else
			g_pixels = g_client.CreateImage(description);
	}

	// Images need the host ready, so the first page that wants one makes them.
	void EnsureImages()
	{
		if (g_state.imagesCreated)
			return;
		g_state.imagesCreated = true;
		MakePixelImage();
		g_missing = g_client.CreateImageFromFile("preview_catalog/does-not-exist.png");
	}

	void DrawServices()
	{
		EnsureImages();
		if (ui::Section section{ "toasts", { .title = "Toasts" } })
		{
			struct Toast
			{
				const char* label;
				dmui::Severity severity;
			};
			static constexpr std::array kToasts{
				Toast{ "Info", dmui::Severity::kInfo },
				Toast{ "Success", dmui::Severity::kSuccess },
				Toast{ "Warning", dmui::Severity::kWarning },
				Toast{ "Error", dmui::Severity::kError }
			};
			if (ui::Layout line{ "toasts", { ui::Fit(), ui::Fit(), ui::Fit(), ui::Fit() } })
			{
				for (const auto& toast : kToasts)
				{
					const ui::Id id{ toast.label };
					line.Next();
					if (ui::Button({ .label = toast.label }))
						g_client.PostNotification({ .message = "A notification the host shows for a few seconds.",
							.title = toast.label, .severity = toast.severity });
				}
			}
		}
		if (ui::Section section{ "dialogs", { .title = "Dialogs" } })
		{
			if (ui::Layout line{ "dialogs", { ui::Fit(), ui::Fit() } })
			{
				line.Next();
				if (ui::Button({ .label = "Confirm" }))
					g_confirm.Open(g_client, { .title = "Delete this preset?", .body = "It cannot be restored.",
						.acceptLabel = "Delete", .cancelLabel = "Keep" },
						[](std::string_view) {
							g_state.dialogResult = "Confirmed.";
							return std::nullopt;
						});
				line.Next();
				if (ui::Button({ .label = "Name a preset" }))
					g_entry.Open(g_client, { .title = "Name the preset", .acceptLabel = "Save", .cancelLabel = "Cancel",
						.maxBytes = 32, .hint = "Anything but \"taken\"", .initialText = "My preset" },
						[](std::string_view a_text) -> std::optional<std::string> {
							if (a_text == "taken")
								return "That name is already used.";
							g_state.dialogResult = "Saved as " + std::string{ a_text } + ".";
							return std::nullopt;
						});
			}
			g_confirm.Poll();
			g_entry.Poll();
			ui::Text(g_state.dialogResult, { .tone = ui::Tone::kMuted });
		}
		if (ui::Section section{ "images", { .title = "Images" } })
		{
			if (ui::Field field{ "pixels", { .label = "Generated pixels", .help = "Resize replaces the whole image." } })
			{
				if (ui::Layout line{ "pixels", { ui::Fit(), ui::Fill() } })
				{
					line.Next();
					if (ui::Button({ .label = g_state.imageSize == 64 ? "Resize to 128" : "Resize to 64" }))
					{
						g_state.imageSize = g_state.imageSize == 64 ? 128 : 64;
						MakePixelImage();
					}
					line.Next();
					ui::Text(std::to_string(g_state.imageSize) + " x " + std::to_string(g_state.imageSize) + " pixels");
				}
				ui::Image(g_pixels, { .heightUnits = 6 });
			}
			if (ui::Field field{ "missing", { .label = "A file that does not exist" } })
			{
				const auto info = g_missing.Info();
				if (!ui::Image(g_missing, { .heightUnits = 6 }))
					ui::Text(info.status == DMUI_IMAGE_STATUS_FAILED ?
						std::string{ "Failed: " } + DMUI_ResultToString(info.failure) : "Not ready yet.",
						{ .tone = ui::Tone::kError });
			}
		}
	}

	void DrawDrawing()
	{
		EnsureImages();
		const auto theme = ui::Theme();
		if (ui::Section section{ "canvas", { .title = "A canvas 10 units tall" } })
		{
			const auto area = ui::Canvas("shapes", { .heightUnits = 10 });
			ui::Draw([&](ui::Shapes& a_shapes) {
				a_shapes.RectFilled(area.min, area.max, theme.rowAlt, 6.0f);
				a_shapes.Rect(area.min, area.max, theme.muted, 6.0f);
				a_shapes.PushClip(area.min, area.max);
				for (int line = 1; line < 4; ++line)
					a_shapes.Line(area.At(0.0f, line * 0.25f), area.At(1.0f, line * 0.25f), theme.disabled);
				std::array<ui::Vec2, 48> wave;
				for (size_t point = 0; point < wave.size(); ++point)
				{
					const auto across = static_cast<float>(point) / static_cast<float>(wave.size() - 1);
					wave[point] = area.At(across, 0.5f - 0.3f * std::sin(across * 12.0f));
				}
				a_shapes.Polyline(wave, theme.accent, 2.0f);
				a_shapes.Bezier(area.At(0.05f, 0.9f), area.At(0.3f, 0.0f), area.At(0.6f, 1.0f),
					area.At(0.95f, 0.15f), theme.info, 2.0f);
				a_shapes.CircleFilled(area.At(0.15f, 0.3f), 12.0f, theme.success);
				a_shapes.Circle(area.At(0.25f, 0.3f), 12.0f, theme.warning, 2.0f);
				a_shapes.TriangleFilled(area.At(0.4f, 0.4f), area.At(0.45f, 0.15f), area.At(0.5f, 0.4f), theme.error);
				a_shapes.Triangle(area.At(0.52f, 0.4f), area.At(0.57f, 0.15f), area.At(0.62f, 0.4f), theme.text, 2.0f);
				const std::array arrow{ area.At(0.7f, 0.25f), area.At(0.8f, 0.25f), area.At(0.8f, 0.15f),
					area.At(0.88f, 0.3f), area.At(0.8f, 0.45f), area.At(0.8f, 0.35f), area.At(0.7f, 0.35f) };
				a_shapes.PolygonFilled(arrow, theme.accentMuted);
				a_shapes.Text(area.At(0.02f, 0.04f), theme.text, "Shapes the page draws");
				a_shapes.Text(area.At(0.02f, 0.78f), theme.muted, "Text at 24 pixels", 24.0f);
				const auto corner = area.At(0.82f, 0.08f);
				a_shapes.Image(g_pixels, corner, { corner.x + 64.0f, corner.y + 64.0f });
				// Half of this one is outside the canvas, and the clip cuts it.
				a_shapes.CircleFilled(area.At(1.0f, 0.75f), 40.0f, theme.accent);
				a_shapes.PopClip();
				if (area.hovered)
					a_shapes.Circle(area.pointer, 6.0f, theme.text);
			});
		}
		if (ui::Section section{ "targets", { .title = "Foreground and background targets" } })
		{
			ui::Text("Foreground draws over the whole screen, background under it.", { .tone = ui::Tone::kMuted });
			const auto area = ui::Canvas("targets", { .heightUnits = 3 });
			ui::Draw([&](ui::Shapes& a_shapes) {
				const auto center = area.At(0.5f, 0.5f);
				a_shapes.Circle(center, 24.0f, theme.accent, 3.0f);
				a_shapes.Text({ center.x + 32.0f, center.y - 8.0f }, theme.accent, "Foreground");
			}, ui::DrawTarget::kForeground);
			ui::Draw([&](ui::Shapes& a_shapes) {
				a_shapes.RectFilled({ 8.0f, 8.0f }, { 200.0f, 40.0f }, theme.accentMuted, 4.0f);
				a_shapes.Text({ 16.0f, 16.0f }, theme.text, "Background");
			}, ui::DrawTarget::kBackground);
		}
		if (ui::Section section{ "plot", { .title = "A plot with reference lines" } })
		{
			static const auto samples = [] {
				std::array<float, 90> values;
				for (size_t index = 0; index < values.size(); ++index)
					values[index] = 18.0f + 9.0f * std::sin(static_cast<float>(index) * 0.35f) +
						(index % 17 == 0 ? 14.0f : 0.0f);
				return values;
			}();
			const std::array lines{ ui::PlotLine{ 16.7f, theme.success }, ui::PlotLine{ 33.3f, theme.warning } };
			ui::Plot("frames", samples, { .min = 0, .max = 40, .heightUnits = 6,
				.overlayText = "Frame time in ms, 60 and 30 fps lines", .referenceLines = lines });
		}
		if (ui::Section section{ "row", { .title = "A canvas in a row" } })
		{
			if (ui::Field field{ "curve", { .label = "Response curve", .help = "The canvas takes the control side and can be focused." } })
			{
				const auto area = ui::Canvas("curve", { .heightUnits = 3, .focusable = true });
				ui::Draw([&](ui::Shapes& a_shapes) {
					a_shapes.RectFilled(area.min, area.max, theme.rowAlt, 4.0f);
					a_shapes.Bezier(area.At(0.0f, 1.0f), area.At(0.5f, 1.0f), area.At(0.5f, 0.0f),
						area.At(1.0f, 0.0f), area.focused ? theme.accent : theme.text, 2.0f);
				});
			}
		}
		if (ui::Section section{ "hatch", { .title = "Raw Dear ImGui" } })
		{
			ui::Text("Below this line the page calls ImGui:: itself.", { .tone = ui::Tone::kMuted });
			if (ui::AcquireImGui())
			{
				ImGui::BulletText("The host lends its context and promises nothing.");
				ImGui::SetNextItemWidth(240.0f);
				ImGui::SliderFloat("A raw slider", &g_state.strength, 0.0f, 1.0f);
				ImGui::SameLine();
				ImGui::SmallButton("A raw button");
			}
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
	g_client.AddPage({ .id = "layouts", .name = "Layouts", .icon = "layout" }, DrawLayouts);
	g_client.AddPage({ .id = "tables", .name = "Tables", .icon = "table" }, DrawTables);
	g_client.AddPage({ .id = "text", .name = "Text", .icon = "text-aa" }, DrawText);
	g_client.AddPage({ .id = "drawing", .name = "Drawing", .icon = "pencil" }, DrawDrawing);
	g_client.AddPage({ .id = "services", .name = "Services", .icon = "bell" }, DrawServices);
	for (int line = 1; line <= 40; ++line)
		g_state.log.Add("Log line " + std::to_string(line));
	FillConsole();
}
