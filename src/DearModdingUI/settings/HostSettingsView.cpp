#include <DearModdingUI/settings/HostSettingsView.h>

#include "HostSettingsColorControls.h"

#include <DearModdingUI/settings/HostSettings.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/localization/Localization.h>
#include <DearModdingUI/controls/Choice.h>
#include <DearModdingUI/controls/ColorEdit.h>
#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/FieldRow.h>
#include <DearModdingUI/controls/KeyCapture.h>
#include <DearModdingUI/controls/Numeric.h>
#include <DearModdingUI/controls/Toggle.h>
#include <DearModdingUI/presentation/Theme.h>
#include <Platform/settings/GameColors.h>
#include <Support/Revision.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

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

		HostSettingsDraftState g_settingsDraft;
		uint64_t g_observedPageRevision{ 0 };
		// Game colors change only in game menus, so each page visit reads them once.
		std::optional<HostAccentColor> g_hudColor;
		std::optional<HostAccentColor> g_pipboyColor;
		Support::Derived<uint64_t, std::vector<HotkeyActionSnapshot>> g_hotkeys;

		[[nodiscard]] const HostInterfaceSettings& DefaultSettings() noexcept
		{
			static const HostInterfaceSettings settings;
			return settings;
		}

		template <class DrawValue, class ResetEnabled>
		[[nodiscard]] bool DrawSettingsRow(
			const char* a_id,
			const char* a_label,
			const char* a_description,
			bool a_resetVisible,
			DrawValue&& a_drawValue,
			ResetEnabled&& a_resetEnabled) noexcept
		{
			if (!FieldRow::Begin({
					.id = a_id,
					.label = a_label,
					.help = a_description,
					.changed = a_resetVisible && a_resetEnabled()
				}))
				return false;

			a_drawValue();
			return FieldRow::End();
		}

		// Each typed row returns true when the value changed, by edit or Reset.
		[[nodiscard]] bool DrawToggleRow(
			const char* a_id,
			const char* a_label,
			const char* a_help,
			bool& a_value,
			bool a_default) noexcept
		{
			auto changed = false;
			if (DrawSettingsRow(
					a_id,
					a_label,
					a_help,
					true,
					[&]() noexcept {
						auto toggle = Support::MakeSized<DMUI_ToggleDescriptor>();
						toggle.id = "Value";
						toggle.value = a_value ? 1u : 0u;
						if (const auto result = DrawToggle(toggle); result.changed != 0)
						{
							a_value = result.value != 0;
							changed = true;
						}
					},
					[&]() noexcept { return a_value != a_default; }))
			{
				a_value = a_default;
				changed = true;
			}
			return changed;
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
		[[nodiscard]] bool DrawSliderRow(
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
			auto changed = false;
			if (DrawSettingsRow(
					a_id,
					a_label,
					a_help,
					true,
					[&]() noexcept {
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
						changed = true;
					},
					[&]() noexcept { return a_value != a_default; }))
			{
				a_value = a_default;
				changed = true;
			}
			return changed;
		}

		struct ChoiceItem
		{
			const char* label;
			const char* tooltip{};
		};

		// The index picked this frame. A selection past the end shows a_unmatched.
		[[nodiscard]] std::optional<size_t> DrawChoiceControl(
			std::span<const ChoiceItem> a_items,
			size_t a_selected,
			const char* a_unmatched = nullptr,
			DMUI_ChoicePresentation a_presentation = DMUI_CHOICE_PRESENTATION_DROPDOWN) noexcept
		{
			std::vector<DMUI_ChoiceOption> options;
			options.reserve(a_items.size());
			for (const auto& item : a_items)
			{
				auto& option = options.emplace_back(Support::MakeSized<DMUI_ChoiceOption>());
				option.enabled = 1u;
				option.label = item.label;
				option.tooltip = item.tooltip;
			}
			auto choice = Support::MakeSized<DMUI_ChoiceDescriptor>();
			choice.id = "Value";
			choice.unmatchedLabel = a_unmatched;
			choice.selected = a_selected < a_items.size() ? static_cast<int32_t>(a_selected) : -1;
			choice.presentation = a_presentation;
			const auto result = DrawChoice(choice, options);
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
		[[nodiscard]] bool DrawChoiceRow(
			const char* a_id,
			const char* a_label,
			const char* a_help,
			V& a_value,
			const V& a_default,
			std::span<const Option<V>> a_options) noexcept
		{
			auto changed = false;
			if (DrawSettingsRow(
					a_id,
					a_label,
					a_help,
					true,
					[&]() noexcept {
						std::vector<ChoiceItem> items;
						items.reserve(a_options.size());
						auto selected = a_options.size();
						for (size_t index = 0; index < a_options.size(); ++index)
						{
							items.push_back({ a_options[index].label, a_options[index].tooltip });
							if (a_options[index].value == a_value)
								selected = index;
						}
						if (const auto picked = DrawChoiceControl(items, selected))
						{
							a_value = a_options[*picked].value;
							changed = true;
						}
					},
					[&]() noexcept { return a_value != a_default; }))
			{
				a_value = a_default;
				changed = true;
			}
			return changed;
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
				PreviewHostInterfaceSettings(g_settingsDraft.draft),
				g_observedPageRevision);
			Theme::ApplyStyle();
		}

		void EnsureDraft() noexcept
		{
			const auto revision = HostSettings::PageRevision();
			if (g_settingsDraft.active &&
				g_observedPageRevision == revision)
				return;

			if (g_settingsDraft.active)
				LeaveHostSettingsDraft(g_settingsDraft);
			g_settingsDraft = BeginHostSettingsDraft(
				HostSettings::Current());
			g_observedPageRevision = revision;
			g_hudColor = ReadGameColor(GameColorSource::kHUD);
			g_pipboyColor = ReadGameColor(GameColorSource::kPipboy);
			PreviewDraft();
		}

		void ApplyDraft() noexcept
		{
			if (!HostSettingsDraftDiffers(g_settingsDraft))
				return;

			if (!HostSettings::Apply(g_settingsDraft.draft))
				return;
			g_settingsDraft = BeginHostSettingsDraft(
				HostSettings::Current());
			PreviewDraft();
		}

		[[nodiscard]] bool CommitSidebarLayout(
			SidebarLayoutKind a_layout) noexcept
		{
			if (!HostSettings::SetSidebarLayout(a_layout))
				return false;
			CommitHostSettingsSidebarLayout(g_settingsDraft, a_layout);
			return true;
		}

		[[nodiscard]] bool DrawColorSettingRow(
			const char* a_id,
			const char* a_label,
			const char* a_description,
			HostAccentColor& a_color,
			HostAccentColor a_defaultColor,
			std::span<const DMUI_ColorPreset> a_presets = {}) noexcept
		{
			auto changed = false;
			if (DrawSettingsRow(
					a_id,
					a_label,
					a_description,
					true,
					[&]() noexcept {
						auto color = Support::MakeSized<DMUI_ColorEditDescriptor>();
						color.id = "Value";
						color.rgba = Theme::PackRGBA(HostAccentToImVec4(a_color));
						color.presetsLabel = a_presets.empty() ?
							nullptr :
							Localization::Text(
								"$DMUI_Settings_ColorVisionPresets",
								"Color-vision-friendly presets");
						if (const auto result = DrawColorEdit(color, a_presets); result.changed != 0)
						{
							a_color = HostAccentFromImVec4(Theme::UnpackRGBA(result.rgba));
							changed = true;
						}
					},
					[&]() noexcept {
						return a_color != a_defaultColor;
					}))
			{
				a_color = a_defaultColor;
				changed = true;
			}
			return changed;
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

			std::array<ChoiceItem, severities.size()> items{};
			for (size_t index = 0; index < severities.size(); ++index)
				items[index].label = FieldFeedback::SeverityLabel(severities[index]);
			if (const auto picked = DrawChoiceControl(
					items, selected, nullptr, DMUI_CHOICE_PRESENTATION_BUTTONS))
				selected = *picked;
			FieldRow::SetFeedback(severities[selected], messages[selected]);
			(void)FieldRow::End();
		}

		void DrawAppearance() noexcept
		{
			DrawSectionHeader("$DMUI_Settings_Appearance", "Appearance");
			auto& settings = g_settingsDraft.draft;
			const auto& defaults = DefaultSettings();
			auto changed = false;
			const auto accentPresets = AccentPresets();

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
			if (auto layout = settings.sidebarLayout;
				DrawChoiceRow<SidebarLayoutKind>(
					"SidebarLayout",
					Localization::Text(
						"$DMUI_Settings_SidebarLayout",
						"Sidebar layout (saved immediately)"),
					SidebarLayoutDescription(selectedLayout->kind),
					layout,
					defaults.sidebarLayout,
					layouts))
				changed |= CommitSidebarLayout(layout);

			changed |= DrawColorSettingRow(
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

			(void)DrawSettingsRow(
				"SyncGameColor",
				Localization::Text(
					"$DMUI_Settings_SyncAccent",
					"Sync accent with game"),
				Localization::Text(
					"$DMUI_Settings_SyncAccentHelp",
					"Copies the current HUD or Pip-Boy color once. Use Apply to save or Revert to discard."),
				false,
				[&]() noexcept {
					changed |= HostSettingsViewDetail::DrawGameColorSyncControls(
						settings.accentColor,
						g_hudColor,
						g_pipboyColor);
				},
				[]() noexcept { return false; });

			const std::array iconModes{
				Option<Theme::IconColorMode>{
					Theme::IconColorMode::kColored,
					Localization::Text("$DMUI_Settings_IconModeColored", "Colored (accent)") },
				Option<Theme::IconColorMode>{
					Theme::IconColorMode::kMonochrome,
					Localization::Text("$DMUI_Settings_IconModeMonochrome", "Monochrome (text)") }
			};
			changed |= DrawChoiceRow<Theme::IconColorMode>(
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
			changed |= DrawChoiceRow<LogoColorMode>(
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

			changed |= DrawSliderRow<float>(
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

			changed |= DrawColorSettingRow(
				"PaletteBackgroundColor",
				Localization::Text(
					"$DMUI_Settings_PaletteBackground",
					"Command palette background"),
				Localization::Text(
					"$DMUI_Settings_PaletteBackgroundHelp",
					"Sets the elevated surface color used by the command palette."),
				settings.paletteBackgroundColor,
				defaults.paletteBackgroundColor);

			changed |= DrawSliderRow<float>(
				"PaletteBackgroundOpacity",
				Localization::Text(
					"$DMUI_Settings_PaletteOpacity",
					"Command palette opacity"),
				Localization::Text(
					"$DMUI_Settings_PaletteOpacityHelp",
					"Controls how faintly the dimmed host panel shows through the palette."),
				settings.paletteBackgroundOpacity,
				defaults.paletteBackgroundOpacity,
				{ kMinPaletteBackgroundOpacity, kMaxPaletteBackgroundOpacity, "%.0f%%", 100.0f });

			changed |= DrawToggleRow(
				"BackgroundBlur",
				Localization::Text(
					"$DMUI_Settings_BackgroundBlur",
					"Background blur"),
				Localization::Text(
					"$DMUI_Settings_BackgroundBlurHelp",
					"Blurs the game behind the host window; disabling it avoids the blur passes."),
				settings.backgroundBlur,
				defaults.backgroundBlur);

			changed |= DrawSliderRow<float>(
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
			changed |= DrawChoiceRow<FieldFeedbackPlacement>(
				"FieldFeedbackLayout",
				Localization::Text(
					"$DMUI_Settings_FeedbackPlacement",
					"Field feedback placement"),
				FieldFeedbackLayoutDescription(selectedFeedbackLayout->kind),
				settings.feedbackPlacement,
				defaults.feedbackPlacement,
				feedbackLayouts);

			changed |= DrawColorSettingRow(
				"FieldFeedbackInfoColor",
				Localization::Text(
					"$DMUI_Settings_FeedbackInfo",
					"Field feedback: info"),
				Localization::Text(
					"$DMUI_Settings_FeedbackInfoHelp",
					"Color used only for informational field feedback."),
				settings.feedbackInfoColor,
				defaults.feedbackInfoColor,
				accentPresets);
			changed |= DrawColorSettingRow(
				"FieldFeedbackWarningColor",
				Localization::Text(
					"$DMUI_Settings_FeedbackWarning",
					"Field feedback: warning"),
				Localization::Text(
					"$DMUI_Settings_FeedbackWarningHelp",
					"Color used only for warning field feedback."),
				settings.feedbackWarningColor,
				defaults.feedbackWarningColor,
				accentPresets);
			changed |= DrawColorSettingRow(
				"FieldFeedbackErrorColor",
				Localization::Text(
					"$DMUI_Settings_FeedbackError",
					"Field feedback: error"),
				Localization::Text(
					"$DMUI_Settings_FeedbackErrorHelp",
					"Color used only for error field feedback."),
				settings.feedbackErrorColor,
				defaults.feedbackErrorColor,
				accentPresets);

			if (changed)
				PreviewDraft();
			DrawFeedbackExamples();
		}

		void DrawReadability() noexcept
		{
			DrawSectionHeader("$DMUI_Settings_Readability", "Readability");
			auto& settings = g_settingsDraft.draft;
			const auto& defaults = DefaultSettings();

			(void)DrawSliderRow<float>(
				"UiScale",
				Localization::Text(
					"$DMUI_Settings_UiScale",
					"UI scale (requires Apply)"),
				Localization::Text(
					"$DMUI_Settings_UiScaleHelp",
					"Multiplies resolution-derived sizing; Apply rebuilds typography once before the next frame."),
				settings.uiScale,
				defaults.uiScale,
				{ Theme::kMinUserScale, Theme::kMaxUserScale, "%.2fx" });

			if (DrawSettingsRow(
					"BodyFontFamily",
					Localization::Text(
						"$DMUI_Settings_BodyFontFamily",
						"Body font family (requires Apply)"),
					Localization::Text(
						"$DMUI_Settings_BodyFontFamilyHelp",
						"Lists font-family folders in Data/F4SE/Plugins/DearModdingUI/Fonts; Apply rebuilds the selected family once."),
					true,
					[&]() noexcept {
						const auto& families = Theme::AvailableBodyFontFamilies();
						const auto resolvedFamily =
							Theme::ResolveBodyFontFamily(settings.bodyFontFamily);
						std::vector<ChoiceItem> items;
						items.reserve(families.size());
						auto selected = families.size();
						for (size_t index = 0; index < families.size(); ++index)
						{
							items.push_back({ families[index].c_str() });
							if (families[index] == resolvedFamily)
								selected = index;
						}
						if (const auto picked = DrawChoiceControl(items, selected, resolvedFamily.data()))
							settings.bodyFontFamily = families[*picked];
						ImGui::TextDisabled(
							"%s",
							Localization::Format(
								"$DMUI_Settings_AppliedThisFrame",
								"Applied this frame: {}",
								Theme::EffectiveBodyFontFamily()).c_str());
					},
					[&]() noexcept {
						return settings.bodyFontFamily !=
							defaults.bodyFontFamily;
					}))
			{
				settings.bodyFontFamily = defaults.bodyFontFamily;
			}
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
			DrawSectionHeader("$DMUI_Settings_InputAndBehavior", "Input and behavior");
			DrawHelp(Localization::Text("$DMUI_Settings_TypingNeedsKeyboard", "Typing needs a keyboard."));
			auto& settings = g_settingsDraft.draft;
			const auto& defaults = DefaultSettings();
			{
				for (const auto slot : kHotkeySlots)
				{
					const auto gamepad = slot == HotkeySlot::kGamepad;
					auto& binding = gamepad ? settings.menuToggleGamepad : settings.menuToggleKey;
					const auto& defaultBinding = gamepad ? defaults.menuToggleGamepad : defaults.menuToggleKey;
					if (DrawSettingsRow(
							gamepad ? "MenuToggleGamepad" : "MenuToggleKey",
							gamepad ?
								Localization::Text("$DMUI_Settings_MenuToggleController", "Menu toggle (controller)") :
								Localization::Text("$DMUI_Settings_MenuToggleKeyboard", "Menu toggle (keyboard)"),
							Localization::Text(
								"$DMUI_Settings_MenuToggleHelp",
								"Opens and closes the shared menu. Apply saves the binding for this session and future launches."),
							true,
							[&]() noexcept {
								if (const auto captured = DrawKeyCapture({
										.id = "##Value",
										.binding = binding.c_str(),
										.slot = slot,
										.allowClear = gamepad }))
									binding = SerializeHotkeyChord(*captured);
							},
							[&]() noexcept { return binding != defaultBinding; }))
						binding = defaultBinding;
				}
				(void)DrawToggleRow(
					"FallSoulsMode",
					Localization::Text(
						"$DMUI_Settings_FallSoulsMode",
						"FallSouls mode"),
					Localization::Text(
						"$DMUI_Settings_FallSoulsModeHelp",
						"Keep the game running while this menu is open. Applies the next time the menu opens."),
					settings.fallSoulsMode,
					defaults.fallSoulsMode);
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
					(void)DrawSliderRow<int32_t>(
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
				(void)DrawChoiceRow<PauseMenuEntryMode>(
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
				(void)DrawToggleRow(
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
				(void)DrawToggleRow(
					"SettingsMenuEntry",
					Localization::Text(
						"$DMUI_Settings_SettingsMenuEntry",
						"Settings menu entry"),
					Localization::Text(
						"$DMUI_Settings_SettingsMenuEntryHelp",
						"Adds this menu after Audio in the Settings submenu of the pause and main menus."),
					settings.settingsMenuEntry,
					defaults.settingsMenuEntry);
			}

			ImGui::Spacing();
			ImGui::TextUnformatted(Localization::Text("$DMUI_Settings_ClientHotkeys", "Client hotkeys"));
			DrawHelp(
				Localization::Text(
					"$DMUI_Settings_ClientHotkeysHelp",
					"Bindings are owned by DearModdingUI. Changes below are saved immediately."));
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

			if (!ImGui::BeginTable(
					"##DearModdingUI.Hotkeys",
					3,
					ImGuiTableFlags_BordersInnerH |
						ImGuiTableFlags_RowBg |
						ImGuiTableFlags_SizingStretchProp))
				return;
			const std::array columns{
				Localization::Text("$DMUI_Settings_HotkeyColumnAction", "Action"),
				Localization::Text("$DMUI_Settings_HotkeyColumnKeyboard", "Keyboard / mouse"),
				Localization::Text("$DMUI_Settings_HotkeyColumnController", "Controller")
			};
			ImGui::TableSetupColumn(columns[0], ImGuiTableColumnFlags_WidthStretch, 1.5f);
			ImGui::TableSetupColumn(columns[1], ImGuiTableColumnFlags_WidthStretch, 1.15f);
			ImGui::TableSetupColumn(columns[2], ImGuiTableColumnFlags_WidthStretch, 1.15f);
			ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
			ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, IM_COL32(0, 0, 0, 0));
			for (const auto* label : columns)
			{
				ImGui::TableNextColumn();
				ImGui::TextDisabled("%s", label);
			}
			for (const auto& action : actions)
			{
				ImGui::PushID(action.id.c_str());
				ImGui::TableNextRow();
				ImGui::TableSetColumnIndex(0);
				const auto rowStart = ImGui::GetCursorScreenPos();
				ImGui::AlignTextToFramePadding();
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
					const auto index = static_cast<size_t>(slot);
					ImGui::TableSetColumnIndex(static_cast<int>(index) + 1);
					const auto& binding = action.bindings[index];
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
				if (ImGui::IsWindowHovered() &&
					ImGui::IsMouseHoveringRect(rowStart, ImGui::GetItemRectMax()))
					ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg1,
						ImGui::GetColorU32(ImGuiCol_HeaderHovered));
				ImGui::PopID();
			}
			ImGui::EndTable();
		}

		void DrawReadOnlyHostFact(
			const char* a_id,
			const char* a_label,
			const char* a_value,
			const char* a_source) noexcept
		{
			(void)DrawSettingsRow(
				a_id,
				a_label,
				a_source,
				false,
				[&]() noexcept {
					ImGui::TextUnformatted(a_value);
				},
				[]() noexcept {
					return false;
				});
		}

		void DrawReadOnlyFacts() noexcept
		{
			DrawSectionHeader("$DMUI_Settings_HostFacts", "Host facts (read-only)");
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
	}

	bool HostSettingsTitleActionEnabled(SettingsAction a_action) noexcept
	{
		EnsureDraft();
		return SettingsActionEnabled(
			a_action,
			HostSettingsDraftDiffers(g_settingsDraft));
	}

	void InvokeHostSettingsTitleAction(
		SettingsAction a_action) noexcept
	{
		EnsureDraft();
		switch (a_action)
		{
		case SettingsAction::kApply:
			ApplyDraft();
			break;
		case SettingsAction::kRevert:
			RevertHostSettingsDraft(g_settingsDraft);
			PreviewDraft();
			break;
		case SettingsAction::kReset:
		{
			const auto committedLayout =
				g_settingsDraft.committed.sidebarLayout;
			ResetHostSettingsDraft(g_settingsDraft);
			if (!CommitSidebarLayout(g_settingsDraft.draft.sidebarLayout))
				g_settingsDraft.draft.sidebarLayout = committedLayout;
			PreviewDraft();
			break;
		}
		}
	}

	void DrawHostSettingsControls() noexcept
	{
		EnsureDraft();
		DrawAppearance();
		Theme::SectionSpacing();
		DrawReadability();
		Theme::SectionSpacing();
		DrawInput();
		Theme::SectionSpacing();
		DrawReadOnlyFacts();
	}
}
