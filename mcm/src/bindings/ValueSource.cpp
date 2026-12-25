#include <DearModdingUI/MCM/ValueSource.h>

#include <utility>

namespace DearModdingUI::MCM
{
	ValueSnapshot ValueSource::Write(
		const MappedBinding& a_binding,
		const dmui::SettingValue& a_value,
		ValueWriteCompletion a_completion)
	{
		auto result = Write(a_binding, a_value);
		if (a_completion)
		{
			if (const auto* ready = std::get_if<ReadyValue>(&result))
				a_completion(ready->value);
			else
				a_completion(std::unexpected(
					"synchronous value write did not settle successfully"));
		}
		return result;
	}

	void ValueSource::PreparePage(MappedPage& a_page,
		uint64_t a_saveRevision, uint64_t a_menuRevision, McmState a_state)
	{
		const auto newSave = a_page.valueRevision != a_saveRevision;
		if (newSave)
			Reset();
		if (newSave || a_page.menuRevision != a_menuRevision)
		{
			// Advance read generations before draining replies from the previous save.
			RefreshPage(a_page, a_state);
			a_page.valueRevision = a_saveRevision;
			a_page.menuRevision = a_menuRevision;
		}
		Pump();
	}

	void ValueSource::RefreshPage(
		const MappedPage& a_page,
		McmState a_state)
	{
		for (const auto& row : a_page.rows)
		{
			if (row.binding &&
				row.valueRoute == ValueRoute::kSource &&
				Supports(row.binding->Family()) &&
				IsControlOperable(
					a_state,
					row.binding->Family(),
					row.valueRoute))
				(void)Refresh(*row.binding);
		}
	}

	CompositeValueSource::CompositeValueSource(
		std::string a_modName, McmEventDispatcher& a_events) :
		modName_(std::move(a_modName)),
		events_(a_events)
	{}

	void CompositeValueSource::Add(ValueSource& a_source)
	{
		sources_.push_back(a_source);
	}

	bool CompositeValueSource::Supports(SourceFamily a_family) const noexcept
	{
		return Find(a_family) != nullptr;
	}

	ValueSnapshot CompositeValueSource::Read(
		const MappedBinding& a_binding) const
	{
		const auto* source = Find(a_binding.Family());
		return source ? source->Read(a_binding) : ValueSnapshot{ MissingValue{} };
	}

	uint64_t CompositeValueSource::Refresh(const MappedBinding& a_binding)
	{
		auto* source = Find(a_binding.Family());
		return source ? source->Refresh(a_binding) : 0;
	}

	ValueSnapshot CompositeValueSource::Write(
		const MappedBinding& a_binding,
		const dmui::SettingValue& a_value)
	{
		return Write(a_binding, a_value, {});
	}

	ValueSnapshot CompositeValueSource::Write(
		const MappedBinding& a_binding,
		const dmui::SettingValue& a_value,
		ValueWriteCompletion a_completion)
	{
		auto* source = Find(a_binding.Family());
		if (source)
			return source->Write(
				a_binding,
				a_value,
				[this, id = a_binding.controlId, completion = std::move(a_completion)](
					ValueWriteResult a_result) {
					const auto accepted = a_result.has_value();
					if (completion)
						completion(std::move(a_result));
					if (accepted && !id.empty())
						events_.SettingChanged(modName_, id);
				});
		if (a_completion)
			a_completion(std::unexpected(
				"no value source supports this setting"));
		return MissingValue{};
	}

	void CompositeValueSource::Pump() noexcept
	{
		for (const auto source : sources_)
			source.get().Pump();
	}

	void CompositeValueSource::Reset()
	{
		for (const auto source : sources_)
			source.get().Reset();
	}

	ValueSource* CompositeValueSource::Find(
		SourceFamily a_family) const noexcept
	{
		for (const auto source : sources_)
		{
			if (source.get().Supports(a_family))
				return &source.get();
		}
		return nullptr;
	}
}
