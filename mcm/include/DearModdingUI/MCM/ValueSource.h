#pragma once

#include <DearModdingUI/MCM/Availability.h>
#include <DearModdingUI/MCM/Compatibility.h>

#include <Support/TextMap.h>

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace DearModdingUI::MCM
{
	struct ReadyValue
	{
		dmui::SettingValue value;
		uint64_t generation{};
	};

	struct PendingValue
	{
		uint64_t generation{};
	};

	struct MissingValue
	{
		uint64_t generation{};
	};

	struct FailedValue
	{
		uint64_t generation{};
	};

	using ValueSnapshot =
		std::variant<ReadyValue, PendingValue, MissingValue, FailedValue>;

	struct StoredWrite
	{
		ValueSnapshot snapshot;
		uint64_t settlementToken{};
	};

	[[nodiscard]] uint64_t Generation(const ValueSnapshot& a_snapshot) noexcept;
	[[nodiscard]] std::string MakeBindingKey(const MappedBinding& a_binding);

	class ValueCache
	{
	public:
		[[nodiscard]] ValueSnapshot Read(std::string_view a_key) const;
		// Keeps showing a ready value until its replacement arrives.
		[[nodiscard]] uint64_t BeginRefresh(std::string_view a_key);
		void Reset();
		[[nodiscard]] StoredWrite Store(
			std::string_view a_key,
			dmui::SettingValue a_value);
		[[nodiscard]] bool Complete(
			std::string_view a_key,
			ValueSnapshot a_snapshot);
		[[nodiscard]] bool CompleteWrite(
			std::string_view a_key,
			uint64_t a_settlementToken,
			ValueSnapshot a_snapshot);

	private:
		mutable std::mutex mutex_;
		struct Entry
		{
			ValueSnapshot snapshot{ MissingValue{} };
			uint64_t writeToken{};
		};
		Support::TextMap<Entry> values_;
	};

	enum class ConditionResult : uint8_t
	{
		kHidden,
		kVisible,
		kPending,
		kUnavailable
	};

	using ConditionValueResolver =
		std::function<ValueSnapshot(int64_t a_control)>;

	class ValueSource;

	[[nodiscard]] ConditionResult EvaluateCondition(
		const GroupCondition& a_condition,
		const ConditionValueResolver& a_resolve);

	class McmEventDispatcher
	{
	public:
		McmEventDispatcher() = default;
		virtual ~McmEventDispatcher() = default;

		McmEventDispatcher(const McmEventDispatcher&) = delete;
		McmEventDispatcher(McmEventDispatcher&&) = delete;
		McmEventDispatcher& operator=(const McmEventDispatcher&) = delete;
		McmEventDispatcher& operator=(McmEventDispatcher&&) = delete;

		virtual void SettingChanged(
			std::string_view a_modName,
			std::string_view a_controlId) noexcept = 0;
	};

	class ValueSource
	{
	public:
		ValueSource() = default;
		virtual ~ValueSource() = default;

		ValueSource(const ValueSource&) = delete;
		ValueSource(ValueSource&&) = delete;
		ValueSource& operator=(const ValueSource&) = delete;
		ValueSource& operator=(ValueSource&&) = delete;

		[[nodiscard]] virtual bool Supports(
			SourceFamily a_family) const noexcept = 0;

		// Runs for every visible row every frame, so it must never dispatch or block.
		[[nodiscard]] virtual ValueSnapshot Read(
			const MappedBinding& a_binding) const = 0;

		[[nodiscard]] virtual uint64_t Refresh(
			const MappedBinding& a_binding) = 0;

		[[nodiscard]] virtual ValueSnapshot Write(
			const MappedBinding& a_binding,
			const dmui::SettingValue& a_value) = 0;
		[[nodiscard]] virtual ValueSnapshot Write(
			const MappedBinding& a_binding,
			const dmui::SettingValue& a_value,
			ValueWriteCompletion a_completion);

		// A new save discards values; a menu refresh only rereads them.
		void PreparePage(MappedPage& a_page,
			uint64_t a_saveRevision, uint64_t a_menuRevision, McmState a_state);
		void RefreshPage(
			const MappedPage& a_page,
			McmState a_state = { true, true });
		virtual void Pump() noexcept {}
		virtual void Reset() {}
	};

	// Routes one mod's values and announces each accepted write, as MCM does.
	class CompositeValueSource final : public ValueSource
	{
	public:
		CompositeValueSource(std::string a_modName, McmEventDispatcher& a_events);

		void Add(ValueSource& a_source);

		[[nodiscard]] bool Supports(
			SourceFamily a_family) const noexcept override;

		[[nodiscard]] ValueSnapshot Read(
			const MappedBinding& a_binding) const override;

		[[nodiscard]] uint64_t Refresh(
			const MappedBinding& a_binding) override;

		[[nodiscard]] ValueSnapshot Write(
			const MappedBinding& a_binding,
			const dmui::SettingValue& a_value) override;
		[[nodiscard]] ValueSnapshot Write(
			const MappedBinding& a_binding,
			const dmui::SettingValue& a_value,
			ValueWriteCompletion a_completion) override;

		void Pump() noexcept override;
		void Reset() override;

	private:
		[[nodiscard]] ValueSource* Find(SourceFamily a_family) const noexcept;

		std::string modName_;
		McmEventDispatcher& events_;
		std::vector<std::reference_wrapper<ValueSource>> sources_;
	};

	// The source and catalog must outlive the page, which captures them.
	void BindPage(MappedPage& a_page, ValueSource& a_source);
	void BindPage(
		MappedPage& a_page,
		ValueSource& a_source,
		McmStateResolver a_resolveState,
		const Support::TextCatalog& a_catalog = Support::EnglishCatalog());
}
