#include <DearModdingUI/MCM/PageAdapter.h>

#include <DearModdingUI/MCM/FileChoices.h>
#include <DearModdingUI/MCM/Keybinds.h>

#include <algorithm>
#include <concepts>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <utility>

namespace DearModdingUI::MCM
{
	namespace
	{
		namespace ui = dmui::ui;

		template <class V>
		[[nodiscard]] V ValueOf(const Scalar& a_value)
		{
			const auto* typed = std::get_if<V>(&a_value);
			if (!typed)
				return V{};
			// MCM stores 32-bit floats, so a default compares at that precision.
			if constexpr (std::same_as<V, double>)
				return static_cast<float>(*typed);
			else
				return *typed;
		}

		// MCM values are asynchronous snapshots; Read answers the default until ready.
		template <class V>
		[[nodiscard]] dmui::Binding<MappedPage, V> BindRow(
			size_t a_index,
			const MappedRow& a_row)
		{
			return dmui::Bind<MappedPage>(
				[a_index](const MappedPage& a_page) {
					return ValueOf<V>(a_page.rows[a_index].Read());
				},
				[a_index](MappedPage& a_page, const V& a_value) {
					(void)a_page.rows[a_index].Write(Scalar{ a_value });
				},
				ValueOf<V>(a_row.defaultValue));
		}

		template <class V>
		[[nodiscard]] ui::NumericOptions<V> NumericOptionsOf(
			const NumericControl<V>& a_control)
		{
			ui::NumericOptions<V> options;
			if (a_control.minimum)
				options.min = *a_control.minimum;
			if (a_control.maximum)
				options.max = *a_control.maximum;
			if (a_control.quantization)
			{
				options.step = a_control.quantization->interval;
				options.stepOrigin = a_control.quantization->origin;
			}
			options.format = a_control.format;
			options.clamp = true;
			return options;
		}

		[[nodiscard]] std::vector<ui::ChoiceOption<std::string>> ChoiceList(
			const std::vector<ChoiceOption>& a_options)
		{
			std::vector<ui::ChoiceOption<std::string>> list;
			list.reserve(a_options.size());
			for (const auto& option : a_options)
			{
				list.push_back({
					option.value,
					option.label.empty() ?
						dmui::CStr{ option.value } :
						dmui::CStr{ option.label }
				});
			}
			return list;
		}

		// File listings change between frames, so a draw reads the options anew.
		struct FileOptionsCache
		{
			std::shared_ptr<FileChoiceState> state;
			uint64_t generation{ (std::numeric_limits<uint64_t>::max)() };
			std::vector<ChoiceOption> source;
			std::vector<ui::ChoiceOption<std::string>> options;
		};

		[[nodiscard]] dmui::Severity SeverityOf(InertReason a_reason) noexcept
		{
			switch (a_reason)
			{
			case InertReason::kValuePending:
			case InertReason::kFileChoicesPending:
			case InertReason::kKeybindUnbound:
				return dmui::Severity::kInfo;
			default:
				return dmui::Severity::kWarning;
			}
		}

		[[nodiscard]] ui::TextAlign AlignOf(TextAlignment a_alignment) noexcept
		{
			switch (a_alignment)
			{
			case TextAlignment::kCenter:
				return ui::TextAlign::kCenter;
			case TextAlignment::kRight:
				return ui::TextAlign::kEnd;
			default:
				return ui::TextAlign::kStart;
			}
		}

		void DrawHoverHelp(const std::string& a_help)
		{
			if (a_help.empty())
				return;
			if (const ui::Tooltip tooltip; tooltip)
				ui::Text(a_help, { .wrap = true });
		}

		void SetFeedback(const ui::Field& a_field, const RowView& a_view)
		{
			if (!a_view.explanation.empty())
				a_field.Feedback(SeverityOf(a_view.reason), a_view.explanation);
		}
	}

	PageAdapter::PageAdapter(
		MappedPage& a_page,
		const Support::TextCatalog& a_catalog,
		PageClips a_clips) :
		page_(a_page),
		catalog_(a_catalog),
		clips_(std::move(a_clips)),
		entries_(a_page.rows.size())
	{
		for (size_t index = 0; index < page_.rows.size(); ++index)
		{
			const auto& row = page_.rows[index];
			auto& entry = entries_[index];
			// Search lists every declared field, so a row nobody can see has none.
			if (row.kind == RowKind::kDivider || row.neverShown)
				continue;
			entry.id = page_.id + "/" + row.id;
			if (row.kind == RowKind::kSection)
			{
				entry.slot = Slot::kSection;
				fields_.Add(dmui::Section{
					entry.id,
					row.label,
					{},
					!row.label.empty()
				});
			}
			else if (row.kind == RowKind::kAction)
			{
				entry.slot = Slot::kAction;
			}
			else if (!row.emitted)
			{
				continue;
			}
			else if (row.image)
			{
				entry.slot = clips_.Available() ? Slot::kImage : Slot::kNone;
			}
			else if (row.keybindEditor)
			{
				entry.slot = Slot::kKeybind;
			}
			else if (std::holds_alternative<ReadOnlyControl>(row.control))
			{
				entry.slot = row.label.empty() ? Slot::kText : Slot::kReadOnly;
			}
			else if (std::holds_alternative<UnsupportedControl>(row.control) ||
				!row.read ||
				!row.writeValue)
			{
				// Without a bound value the row has nothing to edit.
				entry.slot = Slot::kUnsupported;
			}
			else if (row.valueRoute == ValueRoute::kLocalUiState)
			{
				entry.slot = Slot::kLocalToggle;
			}
			else
			{
				entry.slot = Slot::kDeclared;
				Declare(index);
			}
		}
	}

	void PageAdapter::Declare(size_t a_index)
	{
		const auto& row = page_.rows[a_index];
		const dmui::CStr id{ entries_[a_index].id };
		const dmui::FieldInfo<MappedPage> info{
			.label = row.label,
			.help = row.help,
			.noDefault = !row.declaresDefault
		};
		if (std::holds_alternative<ToggleControl>(row.control))
		{
			fields_.Add(dmui::Bool<MappedPage>{
				id,
				BindRow<bool>(a_index, row),
				info
			});
		}
		else if (const auto* number = std::get_if<DoubleControl>(&row.control))
		{
			fields_.Add(dmui::Number<MappedPage, double>{
				id,
				BindRow<double>(a_index, row),
				info,
				NumericOptionsOf(*number)
			});
		}
		else if (const auto* number = std::get_if<SignedControl>(&row.control))
		{
			fields_.Add(dmui::Number<MappedPage, int64_t>{
				id,
				BindRow<int64_t>(a_index, row),
				info,
				NumericOptionsOf(*number)
			});
		}
		else if (const auto* text = std::get_if<TextControl>(&row.control))
		{
			fields_.Add(dmui::Text<MappedPage>{
				id,
				BindRow<std::string>(a_index, row),
				info,
				ui::TextInputOptions{
					.maxBytes = static_cast<uint32_t>(text->maxBytes)
				}
			});
		}
		else if (const auto* choice = std::get_if<ChoiceControl>(&row.control))
		{
			const ui::ChoiceOptions options{
				.unmatchedLabel = choice->unmatchedLabel.empty() ?
					dmui::CStr{} :
					dmui::CStr{ choice->unmatchedLabel }
			};
			if (row.fileChoiceState)
			{
				fields_.Add(dmui::Choice<MappedPage, std::string>{
					id,
					BindRow<std::string>(a_index, row),
					info,
					dmui::Choices<MappedPage, std::string>(
						[cache = std::make_shared<FileOptionsCache>(
							 FileOptionsCache{ row.fileChoiceState })](
							const MappedPage&)
							-> dmui::View<ui::ChoiceOption<std::string>> {
							const auto applied = cache->generation;
							cache->state->Apply(cache->source, cache->generation);
							if (cache->generation != applied)
								cache->options = ChoiceList(cache->source);
							return cache->options;
						}),
					options
				});
			}
			else
			{
				const auto list = ChoiceList(choice->options);
				fields_.Add(dmui::Choice<MappedPage, std::string>{
					id,
					BindRow<std::string>(a_index, row),
					info,
					dmui::Choices<MappedPage, std::string>(list),
					options
				});
			}
		}
	}

	void PageAdapter::Draw()
	{
		const auto notes = ResolveNotes(page_);
		for (const auto& note : notes)
		{
			ui::Text(
				note.text,
				{
					.tone = note.muted ? ui::Tone::kMuted : ui::Tone::kInherit,
					.wrap = true
				});
		}
		if (!notes.empty())
			ui::Spacing();

		std::vector<RowView> views;
		views.reserve(page_.rows.size());
		for (size_t index = 0; index < page_.rows.size(); ++index)
		{
			views.push_back(
				entries_[index].slot == Slot::kNone ||
						entries_[index].slot == Slot::kSection ?
					RowView{} :
					ResolveRow(page_.rows[index], catalog_));
		}

		for (size_t begin = 0; begin < page_.rows.size();)
		{
			auto end = begin + 1;
			while (end < page_.rows.size() &&
				page_.rows[end].kind != RowKind::kSection)
				++end;
			DrawSection(begin, end, views);
			begin = end;
		}
	}

	void PageAdapter::Close()
	{
		clips_.Close();
		for (const auto& row : page_.rows)
		{
			if (row.keybindEditor)
				row.keybindEditor->Reset();
		}
	}

	void PageAdapter::DrawSection(
		size_t a_begin,
		size_t a_end,
		const std::vector<RowView>& a_views)
	{
		const auto& head = page_.rows[a_begin];
		const auto headed = head.kind == RowKind::kSection;
		const auto first = headed ? a_begin + 1 : a_begin;

		size_t visible{};
		for (auto index = first; index < a_end; ++index)
		{
			if (page_.rows[index].kind != RowKind::kDivider &&
				entries_[index].slot != Slot::kNone &&
				a_views[index].visible)
				++visible;
		}
		if (visible == 0)
			return;

		// An unnamed section is a plain rule.
		std::optional<ui::Section> section;
		if (headed)
		{
			const auto titled = !head.label.empty();
			section.emplace(
				entries_[a_begin].id,
				ui::SectionOptions{
					.title = titled ? dmui::CStr{ head.label } : dmui::CStr{},
					.count = titled ?
						std::optional<uint32_t>{ static_cast<uint32_t>(visible) } :
						std::nullopt,
					.collapsible = titled
				});
			if (!*section)
				return;
		}

		auto drawn = false;
		auto pendingDivider = false;
		for (auto index = first; index < a_end; ++index)
		{
			if (page_.rows[index].kind == RowKind::kDivider)
			{
				pendingDivider = drawn;
				continue;
			}
			if (entries_[index].slot == Slot::kNone || !a_views[index].visible)
				continue;
			if (pendingDivider)
				ui::Separator();
			pendingDivider = false;
			drawn = true;
			DrawRow(index, a_views[index]);
		}
	}

	void PageAdapter::DrawRow(size_t a_index, const RowView& a_view)
	{
		const auto& row = page_.rows[a_index];
		switch (entries_[a_index].slot)
		{
		case Slot::kDeclared:
			DrawDeclared(a_index, a_view);
			break;
		case Slot::kText:
			DrawText(row, a_view);
			break;
		case Slot::kImage:
			clips_.Draw(entries_[a_index].id, *row.image);
			DrawHoverHelp(row.hoverHelp);
			break;
		case Slot::kKeybind:
			DrawKeybind(a_index, a_view);
			break;
		case Slot::kReadOnly:
			DrawReadOnly(a_index, a_view);
			break;
		case Slot::kLocalToggle:
			DrawLocalToggle(a_index, a_view);
			break;
		case Slot::kUnsupported:
			DrawUnsupported(a_index, a_view);
			break;
		case Slot::kAction:
			DrawAction(a_index, a_view);
			break;
		default:
			break;
		}
	}

	void PageAdapter::DrawDeclared(size_t a_index, const RowView& a_view)
	{
		dmui::PlaceOptions options;
		options.unavailable = !a_view.operable;
		if (!a_view.explanation.empty())
			options.feedback = {
				SeverityOf(a_view.reason),
				a_view.explanation
			};
		fields_.Place(page_, entries_[a_index].id, options);
	}

	void PageAdapter::DrawText(const MappedRow& a_row, const RowView& a_view) const
	{
		const auto& text = std::get<ReadOnlyControl>(a_row.control).text;
		// MCM centers text that breaks its own lines, whatever its align says.
		const auto align = text.text.contains('\n') ?
			ui::TextAlign::kCenter : AlignOf(text.alignment);
		const ui::Disabled disabled{ !a_view.operable };
		ui::Text(text.text, { .align = align, .wrap = true });
		DrawHoverHelp(a_row.hoverHelp);
	}

	void PageAdapter::DrawReadOnly(size_t a_index, const RowView& a_view) const
	{
		const auto& row = page_.rows[a_index];
		if (ui::Field field{
				entries_[a_index].id,
				{ .label = row.label, .help = row.help } })
		{
			{
				const ui::Disabled disabled{ !a_view.operable };
				ui::Text(std::get<ReadOnlyControl>(row.control).text.text);
			}
			SetFeedback(field, a_view);
		}
	}

	void PageAdapter::DrawKeybind(size_t a_index, const RowView& a_view) const
	{
		const auto& row = page_.rows[a_index];
		if (ui::Field field{
				entries_[a_index].id,
				{ .label = row.label, .help = row.help } })
		{
			const auto state = row.keybindEditor->Read();
			// MCM's codes are not host chords, so only the text is shown.
			std::string chord;
			if (ui::KeyCapture("value", chord, {
					.displayText = state.label,
					.allowClear = true,
					.readOnly = !a_view.operable || state.busy }).changed)
				row.keybindEditor->Bind(chord);
			if (!state.status.empty())
				field.Feedback(dmui::Severity::kWarning, state.status);
			else
				SetFeedback(field, a_view);
		}
	}

	void PageAdapter::DrawLocalToggle(size_t a_index, const RowView& a_view) const
	{
		const auto& row = page_.rows[a_index];
		if (ui::Field field{
				entries_[a_index].id,
				{ .label = row.label, .help = row.help } })
		{
			{
				const ui::Disabled disabled{ !a_view.operable };
				auto value = ValueOf<bool>(row.Read());
				if (ui::Toggle("value", value).changed)
					(void)row.Write(Scalar{ value });
			}
			SetFeedback(field, a_view);
		}
	}

	void PageAdapter::DrawUnsupported(size_t a_index, const RowView& a_view) const
	{
		const auto& row = page_.rows[a_index];
		const auto text =
			BridgeText::Render(BridgeText::kReasonUnsupported, catalog_);
		if (ui::Field field{
				entries_[a_index].id,
				{ .label = row.label, .help = row.help } })
		{
			{
				const ui::Disabled disabled;
				ui::Text(text);
			}
			// The cell already says it.
			if (a_view.explanation != text)
				SetFeedback(field, a_view);
		}
	}

	void PageAdapter::DrawAction(size_t a_index, const RowView& a_view) const
	{
		const auto& row = page_.rows[a_index];
		const auto enabled = a_view.operable && row.activate;
		auto tooltip = row.help;
		if (!a_view.explanation.empty())
		{
			if (!tooltip.empty())
				tooltip.push_back('\n');
			tooltip.append(a_view.explanation);
		}
		if (ui::Button({
				.label = row.label,
				.id = entries_[a_index].id,
				.tooltip = tooltip,
				.enabled = static_cast<bool>(enabled)
			}) &&
			enabled)
			row.activate();
	}
}
