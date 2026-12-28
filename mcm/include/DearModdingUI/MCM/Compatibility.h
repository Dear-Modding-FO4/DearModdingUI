#pragma once

#include <DearModdingUI/MCM/BridgeText.h>
#include <DearModdingUI/MCM/TextMarkup.h>

#include <Support/Message.h>

#include <cstddef>
#include <concepts>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
#include <variant>
#include <vector>

namespace DearModdingUI::MCM
{
	using Scalar = std::variant<bool, int64_t, uint64_t, double, std::string>;

	using ValueWriteResult = std::expected<Scalar, std::string>;
	using ValueWriteCompletion = std::function<void(ValueWriteResult)>;
	using TextResolver =
		std::function<std::optional<std::string>(std::string_view)>;

	struct RequirementContext
	{
		std::function<bool(std::string_view)> pluginLoaded;
		std::optional<uint32_t> mcmVersion;
	};

	// The caller supplies the game's language and a reader that returns UTF-8.
	struct MenuTranslationSource
	{
		using Reader = std::optional<std::string> (*)(const std::filesystem::path&) noexcept;
		std::string_view language;
		Reader read{};
	};

	enum class ControlType : uint8_t
	{
		kSwitch,
		kSlider,
		kStepper,
		kMenu,
		kFileMenu,
		kInput,
		kIntegerInput,
		kDecimalInput,
		kText,
		kGroup,
		kSpacing,
		kHidden,
		kButton,
		kKeymap,
		kColor,
		kImage,
		kUnknown
	};

	enum class SourceFamily : uint8_t
	{
		kGlobal,
		kProperty,
		kModSetting,
		kUnknown
	};

	enum class SourceValueKind : uint8_t
	{
		kBool,
		kInt,
		kFloat,
		kString,
		kNone
	};

	struct SourceType
	{
		SourceFamily family{ SourceFamily::kUnknown };
		SourceValueKind value{ SourceValueKind::kNone };
		std::string raw;
	};

	enum class ConditionType : uint8_t
	{
		kControl,
		kAll,
		kAny,
		kUnknown
	};

	struct GroupCondition
	{
		ConditionType type{ ConditionType::kUnknown };
		int64_t control{};
		std::string rawOperator;
		std::vector<GroupCondition> operands;
	};

	enum class DeclarationState : uint8_t
	{
		kUnknown,
		kDeclared,
		kUndeclared
	};

	struct GlobalBinding
	{
		std::string form;
	};

	struct PropertyBinding
	{
		std::string form;
		std::optional<std::string> scriptName;
		std::string propertyName;
	};

	struct ModSettingBinding
	{
		std::string section;
		std::string key;
		DeclarationState declaration{ DeclarationState::kUnknown };
	};

	struct ValueArgument
	{
		SourceValueKind type{ SourceValueKind::kNone };
	};

	struct ValueTemplateArgument
	{
		std::string value;
		SourceValueKind type{ SourceValueKind::kNone };
	};

	using ActionArgument = std::variant<
		bool,
		int64_t,
		uint64_t,
		double,
		std::string,
		ValueArgument,
		ValueTemplateArgument>;

	struct CallFunctionAction
	{
		std::string form;
		std::optional<std::string> scriptName;
		std::string function;
		std::vector<ActionArgument> arguments;
	};

	struct CallGlobalFunctionAction
	{
		std::string script;
		std::string function;
		std::vector<ActionArgument> arguments;
	};

	struct CallExternalFunctionAction
	{
		std::string plugin;
		std::string function;
		std::vector<ActionArgument> arguments;
	};

	struct RunConsoleCommandAction
	{
		std::string command;
	};

	// Hotkeys only: calls OnControlDown and OnControlUp on the form's scripts.
	struct SendEventAction
	{
		std::string form;
	};

	using Action = std::variant<
		CallFunctionAction,
		CallGlobalFunctionAction,
		CallExternalFunctionAction,
		RunConsoleCommandAction,
		SendEventAction>;

	struct Image
	{
		std::string library;
		std::string symbol;
		std::filesystem::path file;
	};

	struct ValueOptions
	{
		std::optional<SourceType> sourceType;
		std::optional<std::string> sourceForm;
		std::optional<std::string> scriptName;
		std::optional<std::string> propertyName;
		std::optional<std::string> modSettingId;
		std::optional<Scalar> defaultValue;
		std::optional<double> minimum;
		std::optional<double> maximum;
		std::optional<double> step;
		std::optional<std::string> format;
		std::vector<Scalar> options;
		std::optional<std::string> filePath;
		std::optional<std::string> fileMask;
		bool sliderDefaultsApplied{};
		bool sliderParametersValid{ true };
	};

	struct Control
	{
		std::string id;
		std::string text;
		std::string help;
		std::string rawType;
		std::string location;
		ControlType type{ ControlType::kUnknown };
		std::optional<ValueOptions> valueOptions;
		std::optional<GroupCondition> groupCondition;
		std::optional<int64_t> groupControl;
		std::optional<bool> html;
		std::optional<std::string> alignment;
		std::optional<Action> action;
		std::optional<Image> image;
		size_t sourceIndex{};
		std::string textKey;
		std::string helpKey;
	};

	struct Requirements
	{
		std::vector<std::string> pluginRequirements;
		std::optional<double> minimumMcmVersion;
		bool hideIfMissing{};
		std::string messageIfMissing;
	};

	struct Page
	{
		std::string id;
		std::string displayName;
		std::string location;
		std::vector<Control> controls;
		bool root{};
		Requirements requirements;
	};

	struct Configuration
	{
		std::string modName;
		std::string displayName;
		Requirements requirements;
		std::vector<Page> pages;
	};

	struct MappedBinding
	{
		std::string rowId;
		Scalar target;
		SourceValueKind valueKind{ SourceValueKind::kNone };
		std::string rawSourceType;
		std::variant<GlobalBinding, PropertyBinding, ModSettingBinding> source;
		std::string cacheKey;
		// The configured id. Pages rename the row when a control repeats.
		std::string controlId;

		[[nodiscard]] SourceFamily Family() const noexcept
		{
			return std::visit(
				[](const auto& a_source) {
					using T = std::remove_cvref_t<decltype(a_source)>;
					if constexpr (std::same_as<T, GlobalBinding>)
						return SourceFamily::kGlobal;
					else if constexpr (std::same_as<T, PropertyBinding>)
						return SourceFamily::kProperty;
					else
						return SourceFamily::kModSetting;
				},
				source);
		}
	};

	struct FileChoiceMetadata
	{
		std::optional<std::string> path;
		std::string mask{ "*" };
		std::string location;
	};

	class FileChoiceState;

	struct DoubleSliderNormalization
	{
		double minimum{};
		double maximum{};
		double step{};
	};

	struct SignedSliderNormalization
	{
		int64_t minimum{};
		int64_t maximum{};
		int64_t step{};
	};

	using SliderNormalization = std::variant<
		DoubleSliderNormalization,
		SignedSliderNormalization>;

	enum class ValueRoute : uint8_t
	{
		kSource,
		kLocalUiState
	};

	enum class InertReason : uint8_t
	{
		kNone,
		kConditionFalse,
		kConditionPending,
		kUnsupported,
		kUndeclaredModSetting,
		kKeybindUnbound,
		kKeybindDefinitionMissing,
		kKeybindDefinitionsMissing,
		kKeybindDefinitionsInvalid,
		kKeybindBindingsInvalid,
		kRuntimeNotReady,
		kValuePending,
		kValueMissing,
		kValueFailed,
		kFileChoicesPending,
		kFileChoicesFailed,
		kUnsupportedAction
	};

	enum class InertReasonScope : uint8_t
	{
		kEnvironment,
		kRow
	};

	struct InertReasonMetadata
	{
		InertReasonScope scope{ InertReasonScope::kRow };
		std::optional<Support::Phrase> text;
		std::optional<Support::Phrase> pageText;
	};

	[[nodiscard]] constexpr InertReasonMetadata Describe(
		InertReason a_reason) noexcept
	{
		namespace Text = BridgeText;
		switch (a_reason)
		{
		case InertReason::kNone:
			return { InertReasonScope::kRow, std::nullopt, std::nullopt };
		case InertReason::kConditionFalse:
			return {
				InertReasonScope::kRow,
				Text::kReasonConditionFalse,
				std::nullopt
			};
		case InertReason::kConditionPending:
			return {
				InertReasonScope::kRow,
				Text::kReasonConditionPending,
				std::nullopt
			};
		case InertReason::kUnsupported:
			return {
				InertReasonScope::kRow,
				Text::kReasonUnsupported,
				std::nullopt
			};
		case InertReason::kUndeclaredModSetting:
			return {
				InertReasonScope::kRow,
				Text::kReasonUndeclaredModSetting,
				std::nullopt
			};
		case InertReason::kKeybindUnbound:
			return {
				InertReasonScope::kRow,
				Text::kReasonKeybindUnbound,
				std::nullopt
			};
		case InertReason::kKeybindDefinitionMissing:
			return {
				InertReasonScope::kRow,
				Text::kReasonKeybindDefinitionMissing,
				std::nullopt
			};
		case InertReason::kKeybindDefinitionsMissing:
			return {
				InertReasonScope::kEnvironment,
				std::nullopt,
				Text::kReasonKeybindDefinitionsMissing
			};
		case InertReason::kKeybindDefinitionsInvalid:
			return {
				InertReasonScope::kEnvironment,
				std::nullopt,
				Text::kReasonKeybindDefinitionsInvalid
			};
		case InertReason::kKeybindBindingsInvalid:
			return {
				InertReasonScope::kEnvironment,
				std::nullopt,
				Text::kReasonKeybindBindingsInvalid
			};
		case InertReason::kRuntimeNotReady:
			return {
				InertReasonScope::kEnvironment,
				Text::kReasonRuntimeNotReady,
				Text::kReasonRuntimeNotReady
			};
		case InertReason::kValuePending:
			return {
				InertReasonScope::kRow,
				Text::kReasonValuePending,
				std::nullopt
			};
		case InertReason::kValueMissing:
			return {
				InertReasonScope::kRow,
				Text::kReasonValueMissing,
				std::nullopt
			};
		case InertReason::kValueFailed:
			return {
				InertReasonScope::kRow,
				Text::kReasonValueFailed,
				std::nullopt
			};
		case InertReason::kFileChoicesPending:
			return {
				InertReasonScope::kRow,
				Text::kReasonFileChoicesPending,
				std::nullopt
			};
		case InertReason::kFileChoicesFailed:
			return {
				InertReasonScope::kRow,
				Text::kReasonFileChoicesFailed,
				std::nullopt
			};
		case InertReason::kUnsupportedAction:
			return {
				InertReasonScope::kRow,
				Text::kReasonUnsupportedAction,
				std::nullopt
			};
		}
		return {
			InertReasonScope::kRow,
			Text::kReasonUnavailable,
			std::nullopt
		};
	}

	struct ResolvedInertState
	{
		InertReason governingReason{ InertReason::kNone };
		InertReason rowReason{ InertReason::kNone };
	};

	enum class RowKind : uint8_t
	{
		kSection,
		kDivider,
		kSetting,
		kAction
	};

	struct ChoiceOption
	{
		std::string value;
		std::string label;

		[[nodiscard]] bool operator==(const ChoiceOption&) const noexcept = default;
	};

	template <class T>
	struct NumericQuantization
	{
		T interval{};
		T origin{};
	};

	template <class T>
	struct NumericControl
	{
		std::optional<T> minimum;
		std::optional<T> maximum;
		std::optional<NumericQuantization<T>> quantization;
		std::string format;
	};

	struct ToggleControl
	{};

	using DoubleControl = NumericControl<double>;
	using SignedControl = NumericControl<int64_t>;

	struct TextControl
	{
		size_t maxBytes{ 511 };
	};

	struct ChoiceControl
	{
		std::vector<ChoiceOption> options;
		std::string unmatchedLabel;
	};

	struct ReadOnlyControl
	{
		TextPresentation text;
	};

	struct UnsupportedControl
	{};

	using RowControl = std::variant<
		ToggleControl,
		DoubleControl,
		SignedControl,
		TextControl,
		ChoiceControl,
		ReadOnlyControl,
		UnsupportedControl>;

	class KeybindEditor;

	struct MappedRow
	{
		std::string id;
		RowKind kind{ RowKind::kSetting };
		bool emitted{};
		bool unsupported{};
		std::string label;
		std::string help;
		// Image and text rows have no label cell, so theirs shows on hover.
		std::string hoverHelp;
		RowControl control{ UnsupportedControl{} };
		Scalar defaultValue{ false };
		// False when defaultValue is a stand-in, which a reset must not write.
		bool declaresDefault{};
		std::optional<int64_t> groupControl;
		std::optional<GroupCondition> groupCondition;
		// Set by binding when the groups it waits on have no row to turn them on.
		bool neverShown{};
		std::optional<MappedBinding> binding;
		std::optional<SourceType> unmappedSource;
		std::optional<Action> action;
		std::optional<Image> image;
		std::optional<FileChoiceMetadata> fileChoices;
		std::shared_ptr<FileChoiceState> fileChoiceState;
		std::optional<SliderNormalization> sliderNormalization;
		ValueRoute valueRoute{ ValueRoute::kSource };
		std::optional<std::string> keybindId;
		std::optional<ResolvedInertState> keybindInertState;
		// Set where the hotkey can be changed; otherwise it is only shown.
		std::shared_ptr<KeybindEditor> keybindEditor;
		std::optional<InertReason> actionInertReason;

		// Set by binding; a row that was never bound reads its default.
		std::function<Scalar()> read;
		// Settles through the completion, which may run before this returns.
		std::function<Scalar(Scalar, ValueWriteCompletion)> writeValue;
		std::function<void()> activate;
		std::function<ResolvedInertState()> resolveInertState;

		[[nodiscard]] bool IsControl() const noexcept
		{
			return kind == RowKind::kSetting || kind == RowKind::kAction;
		}

		[[nodiscard]] Scalar Read() const
		{
			return read ? read() : defaultValue;
		}

		[[nodiscard]] Scalar Write(Scalar a_value) const
		{
			return writeValue ?
				writeValue(std::move(a_value), {}) :
				defaultValue;
		}

		[[nodiscard]] ResolvedInertState InertState() const
		{
			return resolveInertState ? resolveInertState() : ResolvedInertState{};
		}
	};

	struct RowView
	{
		bool visible{ true };
		bool operable{ true };
		InertReason reason{ InertReason::kNone };
		// Why the row is limited, in the viewer's language; empty for none.
		std::string explanation;
	};

	[[nodiscard]] RowView ResolveRow(
		const MappedRow& a_row,
		const Support::TextCatalog& a_catalog);

	struct PageNote
	{
		std::string id;
		std::string text;
		bool muted{};
	};

	struct MappedPage;

	// Appends the notes that hold now; binding adds one per concern.
	using NoteSource =
		std::function<void(const MappedPage&, std::vector<PageNote>&)>;

	struct MappedPage
	{
		std::string id;
		std::string displayName;
		std::vector<MappedRow> rows;
		std::vector<PageNote> notes;
		std::vector<NoteSource> noteSources;
		std::function<void()> pumpActions;
		size_t localUiStateRows{};
		uint64_t valueRevision{};
		uint64_t menuRevision{};
	};

	[[nodiscard]] std::vector<PageNote> ResolveNotes(const MappedPage& a_page);

	struct PageCompatibilitySummary
	{
		size_t unsupported{};
		size_t bindings{};
		size_t localUiStateRows{};
		size_t unknownBindings{};
		size_t undeclaredModSettings{};
		size_t resolvedKeybinds{};
		size_t actions{};
		size_t images{};
	};

	enum class DiagnosticSeverity : uint8_t
	{
		kWarning,
		kError
	};

	struct Diagnostic
	{
		DiagnosticSeverity severity{ DiagnosticSeverity::kError };
		std::string source;
		std::string location;
		std::string message;
	};

	struct LoadResult
	{
		std::optional<Configuration> configuration;
		std::vector<MappedPage> pages;
		std::vector<Diagnostic> diagnostics;
		std::string displayName;
	};

	[[nodiscard]] LoadResult ParseConfig(
		std::string_view a_json,
		std::string_view a_source = "<memory>",
		const TextResolver& a_textResolver = {},
		const Support::TextCatalog& a_catalog = Support::EnglishCatalog(),
		const RequirementContext& a_context = {}) noexcept;

	[[nodiscard]] LoadResult LoadConfig(
		const std::filesystem::path& a_path,
		const TextResolver& a_textResolver = {},
		const Support::TextCatalog& a_catalog = Support::EnglishCatalog(),
		MenuTranslationSource a_translations = {},
		const RequirementContext& a_context = {}) noexcept;

	[[nodiscard]] PageCompatibilitySummary SummarizeCompatibility(
		const MappedPage& a_page) noexcept;

	// Parser-owned faults and transient availability do not belong in this summary.
	[[nodiscard]] Support::Message SummarizeActionableCompatibility(
		const MappedPage& a_page);
}
