#include <DearModdingUI/MCM/ValueSource.h>

#include "../support/Conditions.h"
#include "../support/SliderNormalization.h"

#include <DearModdingUI/MCM/FileChoices.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace DearModdingUI::MCM
{
	namespace
	{
		void BindUnsupported(MappedRow& a_row)
		{
			auto fallback = a_row.defaultValue;
			a_row.read = [fallback] { return fallback; };
			a_row.writeValue =
				[fallback](Scalar, ValueWriteCompletion a_completion) {
					if (a_completion)
						a_completion(fallback);
					return fallback;
				};
		}

		struct LocalToggleState
		{
			std::unordered_map<int64_t, bool> values;
			std::unordered_set<std::string> ownedRows;
		};

		void BindLocalToggle(
			MappedRow& a_row,
			int64_t a_control,
			std::shared_ptr<LocalToggleState> a_state)
		{
			a_row.read = [a_control, a_state]() -> Scalar {
				return a_state->values.at(a_control);
			};
			a_row.writeValue =
				[a_control, a_state](
					Scalar a_value,
					ValueWriteCompletion a_completion) -> Scalar {
					auto& current = a_state->values.at(a_control);
					if (const auto* value = std::get_if<bool>(&a_value))
						current = *value;
					Scalar effective{ current };
					if (a_completion)
						a_completion(effective);
					return effective;
				};
		}

		void BindSupported(
			MappedRow& a_row,
			const MappedBinding& a_binding,
			ValueSource& a_source)
		{
			auto fallback = a_row.defaultValue;

			// A mismatched alternative reads the configured default.
			const auto matched =
				[](const ValueSnapshot& a_snapshot,
					const Scalar& a_fallback) -> const Scalar* {
					const auto* ready = std::get_if<ReadyValue>(&a_snapshot);
					return ready &&
							ready->value.index() == a_fallback.index() ?
						&ready->value :
						nullptr;
				};

			a_row.read =
				[&a_source,
				 a_binding,
				 fallback,
				 matched]() -> Scalar {
					const auto current = a_source.Read(a_binding);
					const auto* value = matched(current, fallback);
					return value ? *value : fallback;
				};
			a_row.writeValue =
				[&a_source,
				 a_binding,
				 fallback,
				 matched,
				 normalization = a_row.sliderNormalization](
					Scalar a_value,
					ValueWriteCompletion a_completion) -> Scalar {
					if (normalization)
						a_value = detail::NormalizeSliderValue(
							*normalization,
							std::move(a_value));
					auto complete =
						[fallback,
						 completion = std::move(a_completion)](
							ValueWriteResult a_result) mutable {
							if (!completion)
								return;
							if (!a_result)
							{
								completion(std::unexpected(
									std::move(a_result.error())));
								return;
							}
							if (a_result->index() != fallback.index())
							{
								completion(std::unexpected(
									"written value has the wrong type"));
								return;
							}
							completion(std::move(*a_result));
						};
					const auto effective = a_source.Write(
						a_binding,
						a_value,
						std::move(complete));
					const auto* value = matched(effective, fallback);
					return value ? *value : fallback;
				};
		}

		// Empty when a row declares the group without a value that can drive it.
		using Dependencies = std::unordered_map<int64_t, std::optional<MappedBinding>>;

		[[nodiscard]] Dependencies BuildDependencies(
			const std::vector<MappedRow>& a_rows)
		{
			Dependencies result;
			for (const auto& row : a_rows)
			{
				if (row.groupControl && row.binding)
					result.insert_or_assign(*row.groupControl, row.binding);
				else if (row.groupControl)
					result.try_emplace(*row.groupControl);
			}
			return result;
		}

		[[nodiscard]] bool IsBindingOperable(
			const MappedBinding& a_binding,
			const ValueSource& a_source) noexcept
		{
			if (!a_source.Supports(a_binding.Family()))
				return false;
			const auto* setting =
				std::get_if<ModSettingBinding>(&a_binding.source);
			return !setting ||
				setting->declaration != DeclarationState::kUndeclared;
		}

		[[nodiscard]] InertReason SnapshotReason(
			const ValueSnapshot& a_snapshot,
			const Scalar& a_target) noexcept
		{
			if (const auto* ready = std::get_if<ReadyValue>(&a_snapshot))
				return ready->value.index() == a_target.index() ?
					InertReason::kNone :
					InertReason::kValueFailed;
			if (std::holds_alternative<PendingValue>(a_snapshot))
				return InertReason::kValuePending;
			if (std::holds_alternative<MissingValue>(a_snapshot))
				return InertReason::kValueMissing;
			return InertReason::kValueFailed;
		}

		[[nodiscard]] std::optional<bool> LocalToggleDefault(
			const MappedRow& a_row,
			const std::unordered_set<int64_t>& a_referencedControls,
			const ValueSource& a_source)
		{
			if (!a_row.groupControl ||
				!a_row.emitted ||
				!std::holds_alternative<ToggleControl>(a_row.control))
				return std::nullopt;
			if (a_row.valueRoute == ValueRoute::kLocalUiState &&
				!a_row.binding)
			{
				// The mapper sees references that presentation-only controls do not retain.
				if (const auto* value = std::get_if<bool>(&a_row.defaultValue))
					return *value;
				return std::nullopt;
			}
			if (!a_referencedControls.contains(*a_row.groupControl) ||
				!a_row.binding ||
				IsBindingOperable(*a_row.binding, a_source) ||
				!std::holds_alternative<ModSettingBinding>(
					a_row.binding->source))
				return std::nullopt;
			const auto* value = std::get_if<bool>(&a_row.binding->target);
			return value ? std::optional<bool>{ *value } : std::nullopt;
		}

		[[nodiscard]] LocalToggleState BuildLocalToggleState(
			const std::vector<MappedRow>& a_rows,
			const ValueSource& a_source)
		{
			LocalToggleState result;
			const auto referencedControls =
				detail::BuildReferencedControls(a_rows);
			for (const auto& row : a_rows)
			{
				if (!row.IsControl())
					continue;
				const auto initial = LocalToggleDefault(
					row,
					referencedControls,
					a_source);
				if (!initial)
					continue;
				result.values.insert_or_assign(
					*row.groupControl,
					*initial);
				result.ownedRows.insert(row.id);
			}
			return result;
		}

		[[nodiscard]] ConditionResult EvaluateRowCondition(
			const GroupCondition& a_condition,
			const Dependencies& a_dependencies,
			const ValueSource& a_source,
			const LocalToggleState& a_localToggles)
		{
			return EvaluateCondition(
				a_condition,
				[&](int64_t a_control) -> ValueSnapshot {
					if (const auto local = a_localToggles.values.find(a_control);
						local != a_localToggles.values.end())
						return ReadyValue{ local->second };
					const auto found = a_dependencies.find(a_control);
					// Authors hide rows behind a group that nothing on the page turns on.
					if (found == a_dependencies.end())
						return ReadyValue{ false };
					return !found->second || !IsBindingOperable(*found->second, a_source) ?
						ValueSnapshot{ MissingValue{} } :
						a_source.Read(*found->second);
				});
		}

		// Turning on every group the page has is the most a condition can get.
		[[nodiscard]] bool CanShow(
			const GroupCondition& a_condition,
			const Dependencies& a_dependencies)
		{
			return EvaluateCondition(
				a_condition,
				[&](int64_t a_control) -> ValueSnapshot {
					return ReadyValue{ a_dependencies.contains(a_control) };
				}) != ConditionResult::kHidden;
		}

		struct ConditionStateSummary
		{
			size_t pendingConditions{};
			size_t unevaluableConditions{};
			size_t visibleRows{};
		};

		[[nodiscard]] ConditionStateSummary SummarizeConditionState(
			const std::vector<MappedRow>& a_rows,
			const Dependencies& a_dependencies,
			const ValueSource& a_source,
			const LocalToggleState& a_localToggles)
		{
			ConditionStateSummary result;
			for (const auto& row : a_rows)
			{
				if (!row.IsControl() || !row.emitted)
					continue;
				if (!row.groupCondition)
				{
					++result.visibleRows;
					continue;
				}
				const auto condition = EvaluateRowCondition(
					*row.groupCondition,
					a_dependencies,
					a_source,
					a_localToggles);
				if (condition == ConditionResult::kPending)
					++result.pendingConditions;
				else if (condition == ConditionResult::kUnavailable)
				{
					++result.unevaluableConditions;
					++result.visibleRows;
				}
				else if (condition == ConditionResult::kVisible)
					++result.visibleRows;
			}
			return result;
		}

		void AppendConditionNotes(
			const ConditionStateSummary& a_summary,
			std::vector<PageNote>& a_notes,
			const Support::TextCatalog& a_catalog)
		{
			if (a_summary.visibleRows == 0 && a_summary.pendingConditions != 0)
			{
				a_notes.push_back({
					"dearmodding.mcm.condition.pending",
					BridgeText::Render(BridgeText::kLoadingVisibility, a_catalog),
					true
				});
			}
			if (a_summary.unevaluableConditions)
			{
				a_notes.push_back({
					"dearmodding.mcm.condition.unavailable",
					Support::Message{
						BridgeText::kConditionsNotApplied,
						a_summary.unevaluableConditions }.Render(a_catalog),
					false
				});
			}
		}

		// Empty when the reason has nothing to say in this position.
		[[nodiscard]] std::string Explain(
			const std::optional<Support::Phrase>& a_phrase,
			const Support::TextCatalog& a_catalog)
		{
			return a_phrase ?
				BridgeText::Render(*a_phrase, a_catalog) :
				std::string{};
		}

		void AppendEnvironmentNote(
			const MappedPage& a_page,
			std::vector<PageNote>& a_notes,
			const Support::TextCatalog& a_catalog)
		{
			std::vector<InertReason> reasons;
			for (const auto& row : a_page.rows)
			{
				if (!row.IsControl())
					continue;
				const auto reason = row.InertState().governingReason;
				if (Describe(reason).scope == InertReasonScope::kEnvironment &&
					!std::ranges::contains(reasons, reason))
					reasons.push_back(reason);
			}
			std::string text;
			for (const auto reason : reasons)
			{
				if (!text.empty())
					text.push_back('\n');
				text.append(Explain(Describe(reason).pageText, a_catalog));
			}
			if (!text.empty())
				a_notes.push_back({
					"dearmodding.mcm.availability",
					std::move(text),
					false
				});
		}
	}

	RowView ResolveRow(
		const MappedRow& a_row,
		const Support::TextCatalog& a_catalog)
	{
		const auto state = a_row.InertState();
		RowView view;
		view.visible =
			state.governingReason != InertReason::kConditionFalse &&
			state.governingReason != InertReason::kConditionPending;
		view.operable = state.governingReason == InertReason::kNone;
		view.reason = state.rowReason;
		const auto detailed =
			a_row.fileChoiceState &&
				state.rowReason == InertReason::kFileChoicesFailed ?
			a_row.fileChoiceState->Description() :
			Support::Message{};
		view.explanation = detailed.empty() ?
			Explain(Describe(state.rowReason).text, a_catalog) :
			detailed.Render(a_catalog);
		return view;
	}

	std::vector<PageNote> ResolveNotes(const MappedPage& a_page)
	{
		auto notes = a_page.notes;
		for (const auto& source : a_page.noteSources)
			source(a_page, notes);
		return notes;
	}

	void BindPage(
		MappedPage& a_page,
		ValueSource& a_source)
	{
		BindPage(
			a_page,
			a_source,
			[] { return McmState{ true }; });
	}

	void BindPage(
		MappedPage& a_page,
		ValueSource& a_source,
		McmStateResolver a_resolveState,
		const Support::TextCatalog& a_catalog)
	{
		const auto dependencies = std::make_shared<const Dependencies>(
			BuildDependencies(a_page.rows));
		const auto localToggles = std::make_shared<LocalToggleState>(
			BuildLocalToggleState(a_page.rows, a_source));
		a_page.localUiStateRows = localToggles->ownedRows.size();
		for (auto& row : a_page.rows)
		{
			if (row.IsControl() && localToggles->ownedRows.contains(row.id))
				row.valueRoute = ValueRoute::kLocalUiState;
		}

		a_page.noteSources.push_back(
			[&a_source, &a_catalog, dependencies, localToggles](
				const MappedPage& a_current,
				std::vector<PageNote>& a_notes) {
				AppendConditionNotes(
					SummarizeConditionState(
						a_current.rows,
						*dependencies,
						a_source,
						*localToggles),
					a_notes,
					a_catalog);
			});
		a_page.noteSources.push_back(
			[&a_catalog](
				const MappedPage& a_current,
				std::vector<PageNote>& a_notes) {
				AppendEnvironmentNote(a_current, a_notes, a_catalog);
			});

		for (auto& row : a_page.rows)
		{
			if (!row.IsControl())
				continue;
			std::function<ConditionResult()> resolveCondition;
			if (row.groupCondition)
			{
				row.neverShown = !CanShow(*row.groupCondition, *dependencies);
				resolveCondition =
					[&a_source,
					 condition = *row.groupCondition,
					 dependencies,
					 localToggles] {
						return EvaluateRowCondition(
							condition,
							*dependencies,
							a_source,
							*localToggles);
					};
			}
			const auto sourceSupported =
				row.binding && a_source.Supports(row.binding->Family());
			const auto undeclared = row.binding &&
				std::get_if<ModSettingBinding>(&row.binding->source) &&
				std::get<ModSettingBinding>(row.binding->source).declaration ==
					DeclarationState::kUndeclared;
			row.resolveInertState =
				[&a_source,
				 binding = row.binding,
				 route = row.valueRoute,
				 unsupported = row.unsupported || row.unmappedSource.has_value(),
				 sourceSupported,
				 undeclared,
				 keybindInertState = row.keybindInertState,
				 actionInertReason = row.actionInertReason,
				 fileChoices = row.fileChoiceState,
				 resolveCondition,
				 resolveState = a_resolveState]() -> ResolvedInertState {
					if (resolveCondition)
					{
						const auto condition = resolveCondition();
						if (condition == ConditionResult::kHidden)
							return ResolvedInertState{
								InertReason::kConditionFalse,
								InertReason::kConditionFalse
							};
						if (condition == ConditionResult::kPending)
							return ResolvedInertState{
								InertReason::kConditionPending,
								InertReason::kConditionPending
							};
					}
					if (route == ValueRoute::kLocalUiState)
						return ResolvedInertState{
							InertReason::kNone,
							actionInertReason.value_or(InertReason::kNone)
						};
					if (keybindInertState)
						return *keybindInertState;
					const auto bindingReason =
						unsupported || (binding && !sourceSupported) ?
							InertReason::kUnsupported :
							(undeclared ?
								InertReason::kUndeclaredModSetting :
								InertReason::kNone);
					const auto rowReason =
						bindingReason != InertReason::kNone ?
							bindingReason :
							actionInertReason.value_or(InertReason::kNone);
					if (!binding)
						return {
							rowReason,
							rowReason
						};
					const auto state = resolveState();
					const auto environmentReason = ResolveControlInertReason(
						state,
						binding->Family(),
						route);
					if (environmentReason != InertReason::kNone)
						return ResolvedInertState{
							environmentReason,
							rowReason
						};
					if (bindingReason != InertReason::kNone)
						return ResolvedInertState{
							bindingReason,
							bindingReason
						};
					const auto snapshotReason = SnapshotReason(
						a_source.Read(*binding),
						binding->target);
					if (snapshotReason != InertReason::kNone)
						return ResolvedInertState{
							snapshotReason,
							snapshotReason
						};
					if (fileChoices)
					{
						const auto fileReason = fileChoices->Reason();
						if (fileReason != InertReason::kNone)
							return ResolvedInertState{
								fileReason,
								fileReason
							};
					}
					return ResolvedInertState{
						InertReason::kNone,
						rowReason
					};
				};
			if (row.kind != RowKind::kSetting)
				continue;
			if (row.groupControl &&
				localToggles->ownedRows.contains(row.id))
			{
				BindLocalToggle(row, *row.groupControl, localToggles);
				continue;
			}
			if (!row.binding)
				continue;
			if (!IsBindingOperable(*row.binding, a_source))
			{
				BindUnsupported(row);
				continue;
			}
			BindSupported(row, *row.binding, a_source);
		}
	}
}
