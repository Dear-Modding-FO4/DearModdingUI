#include <DearModdingUI/settings/HostSettingsView.h>

#include "HostSettingsColorControls.h"

#include <DearModdingUI/settings/HostSettings.h>
#include <DearModdingUI/settings/Presets.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/controls/Button.h>
#include <DearModdingUI/controls/Choice.h>
#include <DearModdingUI/controls/ColorEdit.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/FieldRow.h>
#include <DearModdingUI/controls/KeyCapture.h>
#include <DearModdingUI/controls/Numeric.h>
#include <DearModdingUI/controls/Section.h>
#include <DearModdingUI/controls/Table.h>
#include <DearModdingUI/controls/Toggle.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Platform/settings/GameColors.h>
#include <Support/Revision.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <array>
#include <concepts>
#include <cstdio>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace DearModdingUI
{
	namespace
	{
		constexpr Support::Phrase kDefaultGreenText{ "$DMUI_Settings_DefaultGreen", "Default green" };

		[[nodiscard]] DMUI_ColorPreset Preset(
			const char* a_name,
			const char* a_tooltip,
			HostAccentColor a_color) noexcept
		{
			auto preset = Support::MakeSized<DMUI_ColorPreset>();
			preset.name = a_name;
			preset.tooltip = a_tooltip;
			preset.rgba = Theme::PackRGBA(HostAccentToImVec4(a_color));
			return preset;
		}

		[[nodiscard]] std::array<DMUI_ColorPreset, 6> AccentPresets() noexcept
		{
			return {
				Preset(Localization::Text(kDefaultGreenText), nullptr, { 0x42, 0xFA, 0x60 }),
				Preset(
					Localization::Text("$DMUI_Settings_AccessibleBlue", "Accessible blue"),
					Localization::Text(
						"$DMUI_Settings_OkabeBlue",
						"Okabe-Ito blue, distinguishable across common color-vision deficiencies"),
					{ 0x00, 0x72, 0xB2 }),
				Preset(
					Localization::Text("$DMUI_Settings_AccessibleOrange", "Accessible orange"),
					Localization::Text(
						"$DMUI_Settings_OkabeOrange",
						"Okabe-Ito orange, distinguishable across common color-vision deficiencies"),
					{ 0xE6, 0x9F, 0x00 }),
				Preset(
					Localization::Text("$DMUI_Settings_AccessibleSkyBlue", "Accessible sky blue"),
					Localization::Text(
						"$DMUI_Settings_OkabeSkyBlue",
						"Okabe-Ito sky blue, distinguishable across common color-vision deficiencies"),
					{ 0x56, 0xB4, 0xE9 }),
				Preset(
					Localization::Text("$DMUI_Settings_AccessibleVermillion", "Accessible vermillion"),
					Localization::Text(
						"$DMUI_Settings_OkabeVermillion",
						"Okabe-Ito vermillion, distinguishable across common color-vision deficiencies"),
					{ 0xD5, 0x5E, 0x00 }),
				Preset(
					Localization::Text("$DMUI_Settings_AccessiblePurple", "Accessible purple"),
					Localization::Text(
						"$DMUI_Settings_OkabePurple",
						"Okabe-Ito purple, distinguishable across common color-vision deficiencies"),
					{ 0xCC, 0x79, 0xA7 })
			};
		}

		// Edits preview from here until they are saved.
		HostInterfaceSettings g_draft;
		std::optional<uint64_t> g_observedPageRevision;
		// Game colors change only in game menus, so each page visit reads them once.
		std::optional<HostAccentColor> g_hudColor;
		std::optional<HostAccentColor> g_pipboyColor;
		Support::Derived<uint64_t, std::vector<HotkeyActionSnapshot>> g_hotkeys;

		// Reset returns a setting to what the chosen preset gives it.
		[[nodiscard]] HostInterfaceSettings DefaultSettings()
		{
			return HostSettings::PresetSettings(g_draft.preset);
		}

		template <class Draw>
		void DrawPlainRow(
			const char* a_id,
			const char* a_label,
			const char* a_help,
			Draw&& a_draw) noexcept
		{
			if (!FieldRow::Begin({ .id = a_id, .label = a_label, .help = a_help }))
				return;
			a_draw();
			(void)FieldRow::End();
		}

		// a_draw edits the value.
		template <class T, class Draw>
		void DrawValueRow(
			const char* a_id,
			const char* a_label,
			const char* a_help,
			T& a_value,
			const T& a_default,
			Draw&& a_draw) noexcept
		{
			if (!FieldRow::Begin({
					.id = a_id,
					.label = a_label,
					.help = a_help,
					.changed = a_value != a_default
				}))
				return;
			a_draw();
			if (FieldRow::End())
				a_value = a_default;
		}

		void DrawToggleRow(
			const char* a_id,
			const char* a_label,
			const char* a_help,
			bool& a_value,
			bool a_default) noexcept
		{
			DrawValueRow(a_id, a_label, a_help, a_value, a_default, [&]() noexcept {
				auto toggle = Support::MakeSized<DMUI_ToggleDescriptor>();
				toggle.id = "Value";
				toggle.value = a_value ? 1u : 0u;
				a_value = DrawToggle(toggle).value != 0;
			});
		}

		template <class T>
		struct SliderRange
		{
			T minimum;
			T maximum;
			const char* format;
			// The slider shows the value times this.
			T scale{ 1 };
			bool enabled{ true };
		};

		template <class T>
		void DrawSliderRow(
			const char* a_id,
			const char* a_label,
			const char* a_help,
			T& a_value,
			T a_default,
			const SliderRange<T>& a_range) noexcept
		{
			const auto shown = [&](T a_number) noexcept {
				DMUI_NumericValue value{};
				if constexpr (std::floating_point<T>)
					value.f = a_number * a_range.scale;
				else
					value.i = a_number * a_range.scale;
				return value;
			};
			DrawValueRow(a_id, a_label, a_help, a_value, a_default, [&]() noexcept {
				auto numeric = Support::MakeSized<DMUI_NumericDescriptor>();
				numeric.id = "Value";
				numeric.type = std::floating_point<T> ?
					DMUI_NUMERIC_TYPE_FLOAT :
					DMUI_NUMERIC_TYPE_S32;
				numeric.presentation = DMUI_NUMERIC_PRESENTATION_SLIDER;
				numeric.flags = DMUI_NUMERIC_HAS_MINIMUM | DMUI_NUMERIC_HAS_MAXIMUM |
					DMUI_NUMERIC_CLAMP;
				numeric.format = a_range.format;
				numeric.value = shown(a_value);
				numeric.minimum = shown(a_range.minimum);
				numeric.maximum = shown(a_range.maximum);
				ImGui::BeginDisabled(!a_range.enabled);
				const auto result = DrawNumeric(numeric);
				ImGui::EndDisabled();
				if (result.changed == 0)
					return;
				if constexpr (std::floating_point<T>)
					a_value = static_cast<T>(result.value.f) / a_range.scale;
				else
					a_value = static_cast<T>(result.value.i) / a_range.scale;
			});
		}

		[[nodiscard]] DMUI_ChoiceOption ChoiceOption(
			const char* a_label,
			const char* a_tooltip = nullptr) noexcept
		{
			auto option = Support::MakeSized<DMUI_ChoiceOption>();
			option.enabled = 1u;
			option.label = a_label;
			option.tooltip = a_tooltip;
			return option;
		}

		// The index picked this frame; a selection past the end shows a_unmatched.
		[[nodiscard]] std::optional<size_t> DrawChoiceControl(
			std::span<const DMUI_ChoiceOption> a_options,
			size_t a_selected,
			const char* a_unmatched = nullptr,
			DMUI_ChoicePresentation a_presentation = DMUI_CHOICE_PRESENTATION_DROPDOWN) noexcept
		{
			auto choice = Support::MakeSized<DMUI_ChoiceDescriptor>();
			choice.id = "Value";
			choice.unmatchedLabel = a_unmatched;
			choice.selected = a_selected < a_options.size() ? static_cast<int32_t>(a_selected) : -1;
			choice.presentation = a_presentation;
			const auto result = DrawChoice(choice, a_options);
			return result.changed != 0 ?
				std::optional{ static_cast<size_t>(result.selected) } :
				std::nullopt;
		}

		template <class V>
		struct Option
		{
			V value;
			const char* label;
			const char* tooltip{};
		};

		template <class V>
		void DrawChoiceRow(
			const char* a_id,
			const char* a_label,
			const char* a_help,
			V& a_value,
			const V& a_default,
			std::span<const Option<V>> a_options) noexcept
		{
			DrawValueRow(a_id, a_label, a_help, a_value, a_default, [&]() noexcept {
				std::vector<DMUI_ChoiceOption> options;
				options.reserve(a_options.size());
				auto selected = a_options.size();
				for (size_t index = 0; index < a_options.size(); ++index)
				{
					options.push_back(ChoiceOption(a_options[index].label, a_options[index].tooltip));
					if (a_options[index].value == a_value)
						selected = index;
				}
				if (const auto picked = DrawChoiceControl(options, selected))
					a_value = a_options[*picked].value;
			});
		}

		// The icon comes from the English text so it is the same in every language.
		[[nodiscard]] SectionSpec LocalizedSection(
			std::string_view a_key,
			const char* a_english) noexcept
		{
			return {
				.id = a_english,
				.title = Localization::Text(a_key, a_english),
				.glyph = ResolveAutomaticIconGlyph({}, a_english, PhosphorGlyph::kQuestion)
			};
		}

		void DrawHelp(const char* a_text) noexcept
		{
			const Theme::FontGuard font{ Theme::FontRole::kSubtext };
			ImGui::TextDisabled("%s", a_text);
			ImGui::Spacing();
		}

		void PreviewDraft() noexcept
		{
			HostSettings::SetPreview(
				PreviewHostInterfaceSettings(
					g_draft, FindPreset(HostSettings::Presets(), g_draft.preset).look),
				*g_observedPageRevision);
			Theme::ApplyStyle();
		}

		void EnsureDraft() noexcept
		{
			const auto revision = HostSettings::PageRevision();
			if (g_observedPageRevision == revision)
				return;

			g_draft = HostSettings::Current();
			g_observedPageRevision = revision;
			g_hudColor = ReadGameColor(GameColorSource::kHUD);
			g_pipboyColor = ReadGameColor(GameColorSource::kPipboy);
		}

		// True until the widget that changed a value is released.
		[[nodiscard]] bool EditInProgress() noexcept
		{
			const auto& context = *ImGui::GetCurrentContext();
			return context.ActiveId && context.ActiveIdHasBeenEditedBefore;
		}

		void SaveFinishedEdit() noexcept
		{
			const auto changed = g_draft != HostSettings::Current();
			const auto editing = changed && EditInProgress();
			HostSettings::HoldEdit(
				editing ? std::optional{ g_draft } : std::nullopt,
				*g_observedPageRevision);
			if (!changed || editing)
				return;
			// A failed save reports itself; the page returns to the saved values.
			(void)HostSettings::Apply(g_draft);
			g_draft = HostSettings::Current();
		}

		void DrawColorSettingRow(
			const char* a_id,
			const char* a_label,
			const char* a_description,
			HostAccentColor& a_color,
			HostAccentColor a_defaultColor,
			std::span<const DMUI_ColorPreset> a_presets = {}) noexcept
		{
			DrawValueRow(
				a_id, a_label, a_description, a_color, a_defaultColor, [&]() noexcept {
					auto color = Support::MakeSized<DMUI_ColorEditDescriptor>();
					color.id = "Value";
					color.rgba = Theme::PackRGBA(HostAccentToImVec4(a_color));
					color.presetsLabel = a_presets.empty() ?
						nullptr :
						Localization::Text(
							"$DMUI_Settings_ColorVisionPresets",
							"Color-vision-friendly presets");
					const auto result = DrawColorEdit(color, a_presets);
					if (result.changed != 0)
						a_color = HostAccentFromImVec4(Theme::UnpackRGBA(result.rgba));
				});
		}

		void DrawFeedbackExamples() noexcept
		{
			static size_t selected{};
			constexpr std::array severities{
				DMUI_SEVERITY_INFO,
				DMUI_SEVERITY_WARNING,
				DMUI_SEVERITY_ERROR
			};
			const std::array messages{
				Localization::Text(
					"$DMUI_Settings_FeedbackExampleInfo",
					"Changes apply after the menu reopens."),
				Localization::Text(
					"$DMUI_Settings_FeedbackExampleWarning",
					"This option may affect gameplay timing."),
				Localization::Text(
					"$DMUI_Settings_FeedbackExampleError",
					"Minimum cannot exceed maximum.")
			};
			if (!FieldRow::Begin({
					.id = "FeedbackPreview",
					.label = Localization::Text(
						"$DMUI_Settings_FeedbackPreview",
						"Field feedback preview")
				}))
				return;

			std::array<DMUI_ChoiceOption, severities.size()> options{};
			for (size_t index = 0; index < severities.size(); ++index)
				options[index] = ChoiceOption(FieldFeedback::SeverityLabel(severities[index]));
			if (const auto picked = DrawChoiceControl(
					options, selected, nullptr, DMUI_CHOICE_PRESENTATION_BUTTONS))
				selected = *picked;
			FieldRow::SetFeedback(severities[selected], messages[selected]);
			(void)FieldRow::End();
		}

		void DrawPresetRow() noexcept
		{
			const auto& presets = HostSettings::Presets();
			std::vector<Option<std::string>> options;
			options.reserve(presets.size());
			// The game's language may be unknown, and a key is no name to show.
			const auto localized = [](const std::string& a_text) {
				const auto* english = Localization::FindEnglish(Localization::kHostOwner, a_text);
				return Localization::Text(a_text, (english ? *english : a_text).c_str());
			};
			for (const auto& preset : presets)
				options.push_back({ preset.name, localized(preset.label),
					preset.description.empty() ? nullptr : localized(preset.description) });
			auto name = g_draft.preset;
			DrawChoiceRow<std::string>(
				"Preset",
				Localization::Text("$DMUI_Settings_Preset", "Preset"),
				Localization::Text(
					"$DMUI_Settings_PresetHelp",
					"Changes the look of the whole menu. Settings that you changed yourself stay."),
				name,
				std::string{ kDefaultPresetName },
				options);
			if (name != g_draft.preset)
				SwitchPreset(g_draft, HostSettings::PresetSettings(g_draft.preset),
					HostSettings::PresetSettings(name));
		}

		void DrawAppearance() noexcept
		{
			const SectionScope section{ LocalizedSection("$DMUI_Settings_Appearance", "Appearance") };
			auto& settings = g_draft;
			const auto& defaults = DefaultSettings();
			const auto accentPresets = AccentPresets();

			DrawPresetRow();

			const auto* selectedLayout =
				FindUserSidebarLayout(settings.sidebarLayout);
			if (!selectedLayout)
				selectedLayout = FindUserSidebarLayout(DEFAULT_SIDEBAR_LAYOUT);
			std::vector<Option<SidebarLayoutKind>> layouts;
			for (const auto& layout : SIDEBAR_LAYOUTS)
			{
				if (layout.production)
					layouts.push_back({
						layout.kind,
						SidebarLayoutLabel(layout.kind),
						SidebarLayoutDescription(layout.kind)
					});
			}
			DrawChoiceRow<SidebarLayoutKind>(
				"SidebarLayout",
				Localization::Text(
					"$DMUI_Settings_SidebarLayout",
					"Sidebar layout"),
				SidebarLayoutDescription(selectedLayout->kind),
				settings.sidebarLayout,
				defaults.sidebarLayout,
				layouts);

			DrawColorSettingRow(
				"AccentColor",
				Localization::Text(
					"$DMUI_Settings_AccentColor",
					"Accent color"),
				Localization::Text(
					"$DMUI_Settings_AccentColorHelp",
					"Retints selections, controls, links, and every Phosphor menu icon in colored mode."),
				settings.accentColor,
				defaults.accentColor,
				accentPresets);

			DrawPlainRow(
				"SyncGameColor",
				Localization::Text(
					"$DMUI_Settings_SyncAccent",
					"Sync accent with game"),
				Localization::Text(
					"$DMUI_Settings_SyncAccentHelp",
					"Copies the current HUD or Pip-Boy color once."),
				[&]() noexcept {
					HostSettingsViewDetail::DrawGameColorSyncControls(
						settings.accentColor,
						g_hudColor,
						g_pipboyColor);
				});

			const std::array iconModes{
				Option<Theme::IconColorMode>{
					Theme::IconColorMode::kColored,
					Localization::Text("$DMUI_Settings_IconModeColored", "Colored (accent)") },
				Option<Theme::IconColorMode>{
					Theme::IconColorMode::kMonochrome,
					Localization::Text("$DMUI_Settings_IconModeMonochrome", "Monochrome (text)") }
			};
			DrawChoiceRow<Theme::IconColorMode>(
				"IconColorMode",
				Localization::Text(
					"$DMUI_Settings_IconColorMode",
					"Icon color mode"),
				Localization::Text(
					"$DMUI_Settings_IconColorModeHelp",
					"Colored icons use the accent above; monochrome icons use the active text color."),
				settings.iconColorMode,
				defaults.iconColorMode,
				iconModes);

			const std::array logoModes{
				Option<LogoColorMode>{
					LogoColorMode::kOriginal,
					Localization::Text("$DMUI_Settings_LogoOriginalColors", "Original colors") },
				Option<LogoColorMode>{
					LogoColorMode::kAccent,
					Localization::Text("$DMUI_Settings_LogoAccent", "Accent") }
			};
			DrawChoiceRow<LogoColorMode>(
				"LogoColors",
				Localization::Text(
					"$DMUI_Settings_LogoColors",
					"Logo colors"),
				Localization::Text(
					"$DMUI_Settings_LogoColorsHelp",
					"Uses the original logo colors or the current accent, independently of icon color mode."),
				settings.logoColors,
				defaults.logoColors,
				logoModes);

			DrawSliderRow<float>(
				"WindowBackgroundOpacity",
				Localization::Text(
					"$DMUI_Settings_WindowBackgroundOpacity",
					"Window background opacity"),
				Localization::Text(
					"$DMUI_Settings_WindowBackgroundOpacityHelp",
					"Raises or lowers the darkness of the host window without changing client content."),
				settings.windowBackgroundOpacity,
				defaults.windowBackgroundOpacity,
				{ kMinWindowBackgroundOpacity, kMaxWindowBackgroundOpacity, "%.0f%%", 100.0f });

			DrawToggleRow(
				"BackgroundBlur",
				Localization::Text(
					"$DMUI_Settings_BackgroundBlur",
					"Background blur"),
				Localization::Text(
					"$DMUI_Settings_BackgroundBlurHelp",
					"Blurs the game behind the host window; disabling it avoids the blur passes."),
				settings.backgroundBlur,
				defaults.backgroundBlur);

			DrawSliderRow<float>(
				"BackgroundBlurStrength",
				Localization::Text(
					"$DMUI_Settings_BlurStrength",
					"Blur strength"),
				Localization::Text(
					"$DMUI_Settings_BlurStrengthHelp",
					"Adjusts the per-frame blur sample spread without reallocating graphics resources."),
				settings.backgroundBlurStrength,
				defaults.backgroundBlurStrength,
				{ kMinBackgroundBlurStrength, kMaxBackgroundBlurStrength, "%.2f", 1.0f,
					settings.backgroundBlur });

			DrawToggleRow(
				"ReduceAnimations",
				Localization::Text(
					"$DMUI_Settings_ReduceAnimations",
					"Reduce animations"),
				Localization::Text(
					"$DMUI_Settings_ReduceAnimationsHelp",
					"Shows every change at once instead of easing between states."),
				settings.reduceAnimations,
				defaults.reduceAnimations);

			const auto* selectedFeedbackLayout =
				FindFieldFeedbackLayout(settings.feedbackPlacement);
			if (!selectedFeedbackLayout)
				selectedFeedbackLayout = FindFieldFeedbackLayout(
					DEFAULT_FIELD_FEEDBACK_LAYOUT);
			std::array<Option<FieldFeedbackPlacement>, FIELD_FEEDBACK_LAYOUTS.size()> feedbackLayouts{};
			for (size_t index = 0; index < FIELD_FEEDBACK_LAYOUTS.size(); ++index)
			{
				const auto kind = FIELD_FEEDBACK_LAYOUTS[index].kind;
				feedbackLayouts[index] = {
					kind,
					FieldFeedbackLayoutLabel(kind),
					FieldFeedbackLayoutDescription(kind)
				};
			}
			DrawChoiceRow<FieldFeedbackPlacement>(
				"FieldFeedbackLayout",
				Localization::Text(
					"$DMUI_Settings_FeedbackPlacement",
					"Field feedback placement"),
				FieldFeedbackLayoutDescription(selectedFeedbackLayout->kind),
				settings.feedbackPlacement,
				defaults.feedbackPlacement,
				feedbackLayouts);

			DrawColorSettingRow(
				"InfoColor",
				Localization::Text(
					"$DMUI_Settings_InfoColor",
					"Info color"),
				Localization::Text(
					"$DMUI_Settings_InfoColorHelp",
					"Used for information in rows, Health, and notifications."),
				settings.infoColor,
				defaults.infoColor,
				accentPresets);
			DrawColorSettingRow(
				"WarningColor",
				Localization::Text(
					"$DMUI_Settings_WarningColor",
					"Warning color"),
				Localization::Text(
					"$DMUI_Settings_WarningColorHelp",
					"Used for warnings in rows, Health, and notifications."),
				settings.warningColor,
				defaults.warningColor,
				accentPresets);
			DrawColorSettingRow(
				"ErrorColor",
				Localization::Text(
					"$DMUI_Settings_ErrorColor",
					"Error color"),
				Localization::Text(
					"$DMUI_Settings_ErrorColorHelp",
					"Used for errors in rows, Health, and notifications."),
				settings.errorColor,
				defaults.errorColor,
				accentPresets);

			DrawFeedbackExamples();
		}

		void DrawReadability() noexcept
		{
			const SectionScope section{ LocalizedSection("$DMUI_Settings_Readability", "Readability") };
			auto& settings = g_draft;
			const auto& defaults = DefaultSettings();

			DrawSliderRow<float>(
				"UiScale",
				Localization::Text(
					"$DMUI_Settings_UiScale",
					"UI scale"),
				Localization::Text(
					"$DMUI_Settings_UiScaleHelp",
					"Multiplies resolution-derived sizing. Takes effect when the slider is released."),
				settings.uiScale,
				defaults.uiScale,
				{ Theme::kMinUserScale, Theme::kMaxUserScale, "%.2fx" });

			DrawValueRow(
				"BodyFontFamily",
				Localization::Text(
					"$DMUI_Settings_BodyFontFamily",
					"Body font family"),
				Localization::Text(
					"$DMUI_Settings_BodyFontFamilyHelp",
					"Lists font-family folders in Data/F4SE/Plugins/DearModdingUI/Fonts."),
				settings.bodyFontFamily,
				defaults.bodyFontFamily,
				[&]() noexcept {
					const auto& families = Theme::AvailableBodyFontFamilies();
					const auto resolvedFamily =
						Theme::ResolveBodyFontFamily(settings.bodyFontFamily);
					std::vector<DMUI_ChoiceOption> options;
					options.reserve(families.size());
					auto selected = families.size();
					for (size_t index = 0; index < families.size(); ++index)
					{
						options.push_back(ChoiceOption(families[index].c_str()));
						if (families[index] == resolvedFamily)
							selected = index;
					}
					if (const auto picked =
							DrawChoiceControl(options, selected, resolvedFamily.data()))
						settings.bodyFontFamily = families[*picked];
					ImGui::TextDisabled(
						"%s",
						Localization::Format(
							"$DMUI_Settings_AppliedThisFrame",
							"Applied this frame: {}",
							Theme::EffectiveBodyFontFamily()).c_str());
				});
		}

		[[nodiscard]] const char* HotkeyWarning(
			DMUI_ActionBindingState a_state) noexcept
		{
			switch (a_state)
			{
			case DMUI_ACTION_BINDING_UNBOUND_DEFAULT_CONFLICT:
				return Localization::Text(
						"$DMUI_Settings_HotkeyConflictDefault",
						"Conflict: suggested default is already assigned.");
			case DMUI_ACTION_BINDING_UNBOUND_OVERRIDE_CONFLICT:
				return Localization::Text(
						"$DMUI_Settings_HotkeyConflictOverride",
						"Conflict: saved binding is assigned to another action or menu toggle.");
			case DMUI_ACTION_BINDING_UNBOUND_INVALID_OVERRIDE:
				return Localization::Text(
						"$DMUI_Settings_HotkeyInvalidOverride",
						"Invalid: saved binding is not recognized for this input device.");
			default:
				return nullptr;
			}
		}

		void DrawInput() noexcept
		{
			const SectionScope section{
				LocalizedSection("$DMUI_Settings_InputAndBehavior", "Input and behavior")
			};
			DrawHelp(Localization::Text("$DMUI_Settings_TypingNeedsKeyboard", "Typing needs a keyboard."));
			auto& settings = g_draft;
			const auto& defaults = DefaultSettings();
			for (const auto slot : kHotkeySlots)
			{
				const auto gamepad = slot == HotkeySlot::kGamepad;
				auto& binding = gamepad ? settings.menuToggleGamepad : settings.menuToggleKey;
				const auto& defaultBinding = gamepad ? defaults.menuToggleGamepad : defaults.menuToggleKey;
				DrawValueRow(
					gamepad ? "MenuToggleGamepad" : "MenuToggleKey",
					gamepad ?
						Localization::Text("$DMUI_Settings_MenuToggleController", "Menu toggle (controller)") :
						Localization::Text("$DMUI_Settings_MenuToggleKeyboard", "Menu toggle (keyboard)"),
					Localization::Text(
						"$DMUI_Settings_MenuToggleHelp",
						"Opens and closes the shared menu."),
					binding,
					defaultBinding,
					[&]() noexcept {
						if (const auto captured = DrawKeyCapture({
								.id = "##Value",
								.binding = binding.c_str(),
								.slot = slot,
								.allowClear = gamepad }))
							binding = SerializeHotkeyChord(*captured);
					});
			}
			DrawToggleRow(
				"FallSoulsMode",
				Localization::Text(
					"$DMUI_Settings_FallSoulsMode",
					"FallSouls mode"),
				Localization::Text(
					"$DMUI_Settings_FallSoulsModeHelp",
					"Keep the game running while this menu is open. Applies the next time the menu opens."),
				settings.fallSoulsMode,
				defaults.fallSoulsMode);
			DrawToggleRow(
				"MCMMenus",
				Localization::Text(
					"$DMUI_Settings_MCMMenus",
					"MCM menus"),
				Localization::Text(
					"$DMUI_Settings_MCMMenusHelp",
					"Shows menus made for Mod Configuration Menu. Without MCM installed, "
					"this also runs its hotkeys and scripts. Applies after you restart the game."),
				settings.mcmMenus,
				defaults.mcmMenus);
			const auto drawPosition = [&](
				const char* a_id,
				const char* a_label,
				int32_t& a_position,
				int32_t a_default,
				StartMenu a_menu) noexcept {
				const auto aboveSettings = HostSettings::RowAboveSettings(a_menu);
				const auto help = aboveSettings ?
					Localization::Format(
						"$DMUI_Settings_MenuEntryPositionAboveSettings",
						"Row of the entry, counted from the top. Row {} sits directly above Settings.",
						*aboveSettings) :
					std::string{ Localization::Text(
						"$DMUI_Settings_MenuEntryPositionHelp",
						"Row of the entry, counted from the top. Open this menu once to see which row sits directly above Settings.") };
				DrawSliderRow<int32_t>(
					a_id,
					a_label,
					help.c_str(),
					a_position,
					a_default,
					{ 1, kMaxMenuEntryPosition, "%d" });
			};

			const std::array pauseModes{
				Option<PauseMenuEntryMode>{
					PauseMenuEntryMode::kAdd,
					Localization::Text("$DMUI_Settings_PauseMenuEntryAdd", "Add") },
				Option<PauseMenuEntryMode>{
					PauseMenuEntryMode::kReplace,
					Localization::Text("$DMUI_Settings_PauseMenuEntryReplace", "Replace MCM") },
				Option<PauseMenuEntryMode>{
					PauseMenuEntryMode::kOff,
					Localization::Text("$DMUI_Settings_PauseMenuEntryOff", "Off") }
			};
			DrawChoiceRow<PauseMenuEntryMode>(
				"PauseMenuEntry",
				Localization::Text(
					"$DMUI_Settings_PauseMenuEntry",
					"Pause menu entry"),
				Localization::Text(
					"$DMUI_Settings_PauseMenuEntryHelp",
					"Opens this menu from the pause menu. Replace MCM also hides MCM's Mod Config entry."),
				settings.pauseMenuEntry,
				defaults.pauseMenuEntry,
				pauseModes);
			drawPosition(
				"PauseMenuEntryPosition",
				Localization::Text("$DMUI_Settings_PauseMenuEntryPosition", "Pause menu entry position"),
				settings.pauseMenuEntryPosition,
				defaults.pauseMenuEntryPosition,
				StartMenu::kPause);
			DrawToggleRow(
				"MainMenuEntry",
				Localization::Text(
					"$DMUI_Settings_MainMenuEntry",
					"Main menu entry"),
				Localization::Text(
					"$DMUI_Settings_MainMenuEntryHelp",
					"Opens this menu from the main menu."),
				settings.mainMenuEntry,
				defaults.mainMenuEntry);
			drawPosition(
				"MainMenuEntryPosition",
				Localization::Text("$DMUI_Settings_MainMenuEntryPosition", "Main menu entry position"),
				settings.mainMenuEntryPosition,
				defaults.mainMenuEntryPosition,
				StartMenu::kMain);
			DrawToggleRow(
				"SettingsMenuEntry",
				Localization::Text(
					"$DMUI_Settings_SettingsMenuEntry",
					"Settings menu entry"),
				Localization::Text(
					"$DMUI_Settings_SettingsMenuEntryHelp",
					"Adds this menu after Audio in the Settings submenu of the pause and main menus."),
				settings.settingsMenuEntry,
				defaults.settingsMenuEntry);

			ImGui::Spacing();
			ImGui::TextUnformatted(Localization::Text("$DMUI_Settings_ClientHotkeys", "Client hotkeys"));
			DrawHelp(
				Localization::Text(
					"$DMUI_Settings_ClientHotkeysHelp",
					"Bindings are owned by DearModdingUI."));
			const auto& actions = g_hotkeys.Get(Actions::Revision(), &Actions::Snapshot);
			if (actions.empty())
			{
				ImGui::TextDisabled(
					"%s",
					Localization::Text(
						"$DMUI_Settings_NoClientActions",
						"No client actions or saved overrides."));
				return;
			}

			const auto column = [](const char* a_label, float a_weight) noexcept {
				auto shown = Support::MakeSized<DMUI_TableColumn>();
				shown.label = a_label;
				shown.cell = { DMUI_LAYOUT_CELL_FILL, a_weight };
				return shown;
			};
			const std::array columns{
				column(Localization::Text("$DMUI_Settings_HotkeyColumnAction", "Action"), 1.5f),
				column(
					Localization::Text("$DMUI_Settings_HotkeyColumnKeyboard", "Keyboard / mouse"),
					1.15f),
				column(Localization::Text("$DMUI_Settings_HotkeyColumnController", "Controller"), 1.15f)
			};
			DMUI_TableResult rows;
			if (!Table::Begin({ .id = "Hotkeys", .columns = columns }, rows))
				return;
			for (const auto& action : actions)
			{
				ImGui::PushID(action.id.c_str());
				Table::NextCell(0);
				if (action.registered)
					ImGui::TextUnformatted(action.displayName.c_str());
				else
					ImGui::TextDisabled("%s", action.id.c_str());
				if (ImGui::IsItemHovered() && ImGui::BeginTooltip())
				{
					ImGui::TextUnformatted(action.id.c_str());
					if (!action.registered)
						ImGui::TextUnformatted(Localization::Text(
							"$DMUI_Settings_NotRegisteredClearable",
							"Not registered. Saved bindings can be cleared."));
					ImGui::EndTooltip();
				}

				for (const auto slot : kHotkeySlots)
				{
					Table::NextCell(0);
					const auto& binding = action.bindings[static_cast<size_t>(slot)];
					ImGui::PushID(static_cast<int>(slot));
					const auto& chord = binding.state == DMUI_ACTION_BINDING_BOUND ?
						binding.effectiveChord :
						binding.state == DMUI_ACTION_BINDING_UNBOUND_DEFAULT_CONFLICT ?
							action.suggestedDefaultChord : binding.overrideChord;
					const auto* warning = !action.registered && !chord.empty() ?
						Localization::Text(
							"$DMUI_Settings_NotRegisteredInactive",
							"Not registered. This saved binding is inactive and can be cleared.") :
						HotkeyWarning(binding.state);
					if (const auto captured = DrawKeyCapture({
							.id = "##Binding",
							.binding = chord.c_str(),
							.tooltip = action.id.c_str(),
							.warning = warning,
							.slot = slot,
							.captureEnabled = action.registered }))
					{
						if (action.registered)
							(void)HostSettings::SetHotkeyOverride(
								action.id, SerializeHotkeyChord(*captured), slot);
						else
							(void)HostSettings::RemoveHotkeyOverride(action.id, slot);
					}
					ImGui::PopID();
				}
				ImGui::PopID();
			}
			Table::End();
		}

		void DrawReadOnlyHostFact(
			const char* a_id,
			const char* a_label,
			const char* a_value,
			const char* a_source) noexcept
		{
			DrawPlainRow(a_id, a_label, a_source, [&]() noexcept {
				ImGui::TextUnformatted(a_value);
			});
		}

		void DrawReadOnlyFacts() noexcept
		{
			const SectionScope section{
				LocalizedSection("$DMUI_Settings_HostFacts", "Host facts (read-only)")
			};
			ImGui::TextDisabled(
				"%s",
				Localization::Text(
					"$DMUI_Settings_HostFactsHelp",
					"Values resolved by the DearModdingUI host."));
			ImGui::Spacing();
			const auto typography = Localization::Format(
				"$DMUI_Settings_PixelSize",
				"{} px",
				std::format("{:.0f}", Theme::FontSize(Theme::FontRole::kBody)));
			DrawReadOnlyHostFact(
				"ResolvedTypographySize",
				Localization::Text(
					"$DMUI_Settings_ResolvedTypographySize",
					"Resolved typography size"),
				typography.c_str(),
				Localization::Text(
					"$DMUI_Settings_ResolvedTypographySizeHelp",
					"Derived from the backbuffer height and the applied UI scale at a frame boundary."));

			char scale[32]{};
			std::snprintf(
				scale,
				sizeof(scale),
				"%.2fx",
				Theme::Scale());
			DrawReadOnlyHostFact(
				"EffectiveUiScale",
				Localization::Text(
					"$DMUI_Settings_EffectiveUiScale",
					"Effective UI scale"),
				scale,
				Localization::Text(
					"$DMUI_Settings_EffectiveUiScaleHelp",
					"Derived from resolution and [Additional] fMenuUiScale."));
		}

		void DrawResetConfirmation(bool a_requested) noexcept
		{
			constexpr auto kPopup = "##DearModdingUI.HostSettingsReset";
			if (a_requested)
				ImGui::OpenPopup(kPopup);
			if (!BeginHostPopup(ImGui::GetID(kPopup)))
				return;
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 22.0f);
			ImGui::TextUnformatted(Localization::Text(
				"$DMUI_Settings_ResetConfirm",
				"Reset every setting on this page, including the menu toggles? Client hotkeys are kept."));
			ImGui::PopTextWrapPos();
			if (DrawButton({ .label = Localization::Text(kSettingsResetText) }))
			{
				g_draft = {};
				ImGui::CloseCurrentPopup();
			}
			ImGui::SameLine();
			if (DrawButton({ .label = Localization::Text("$DMUI_Settings_ResetCancel", "Cancel") }))
				ImGui::CloseCurrentPopup();
			ImGui::SetItemDefaultFocus();
			EndHostPopup();
		}
	}

	void DrawHostSettingsControls(bool a_resetRequested) noexcept
	{
		EnsureDraft();
		DrawResetConfirmation(a_resetRequested);
		DrawAppearance();
		DrawReadability();
		DrawInput();
		DrawReadOnlyFacts();

		SaveFinishedEdit();
		PreviewDraft();
	}
}
