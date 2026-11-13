#include <DearModdingUI/controls/Numeric.h>

#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <cstring>
#include <span>

namespace DearModdingUI
{
	namespace
	{
		inline constexpr size_t kMaxComponents{ 4 };
		inline constexpr size_t kMaxSpecDigits{ 3 };
		inline constexpr uint64_t kSignBit{ 1ull << 63 };
		inline constexpr DMUI_NumericFlags kKnownFlags{
			DMUI_NUMERIC_HAS_MINIMUM | DMUI_NUMERIC_HAS_MAXIMUM |
			DMUI_NUMERIC_HAS_STEP | DMUI_NUMERIC_CLAMP | DMUI_NUMERIC_LOGARITHMIC
		};
		inline constexpr DMUI_NumericFlags kBothBounds{
			DMUI_NUMERIC_HAS_MINIMUM | DMUI_NUMERIC_HAS_MAXIMUM
		};

		enum class Storage
		{
			kSigned,
			kUnsigned,
			kFloating
		};

		struct TypeInfo
		{
			DMUI_NumericType type;
			Storage storage;
			ImGuiDataType imgui;
			const char* defaultFormat;
			// The representable range, in the member the storage names.
			DMUI_NumericValue lowest;
			DMUI_NumericValue highest;
		};

		[[nodiscard]] constexpr DMUI_NumericValue Signed(int64_t a_value) noexcept
		{
			DMUI_NumericValue value{};
			value.i = a_value;
			return value;
		}

		[[nodiscard]] constexpr DMUI_NumericValue Unsigned(uint64_t a_value) noexcept
		{
			DMUI_NumericValue value{};
			value.u = a_value;
			return value;
		}

		[[nodiscard]] constexpr DMUI_NumericValue Floating(double a_value) noexcept
		{
			DMUI_NumericValue value{};
			value.f = a_value;
			return value;
		}

		[[nodiscard]] std::optional<TypeInfo> InfoFor(DMUI_NumericType a_type) noexcept
		{
			switch (a_type)
			{
			case DMUI_NUMERIC_TYPE_S8:
				return TypeInfo{ a_type, Storage::kSigned, ImGuiDataType_S8, "%d",
					Signed(INT8_MIN), Signed(INT8_MAX) };
			case DMUI_NUMERIC_TYPE_U8:
				return TypeInfo{ a_type, Storage::kUnsigned, ImGuiDataType_U8, "%u",
					Unsigned(0), Unsigned(UINT8_MAX) };
			case DMUI_NUMERIC_TYPE_S16:
				return TypeInfo{ a_type, Storage::kSigned, ImGuiDataType_S16, "%d",
					Signed(INT16_MIN), Signed(INT16_MAX) };
			case DMUI_NUMERIC_TYPE_U16:
				return TypeInfo{ a_type, Storage::kUnsigned, ImGuiDataType_U16, "%u",
					Unsigned(0), Unsigned(UINT16_MAX) };
			case DMUI_NUMERIC_TYPE_S32:
				return TypeInfo{ a_type, Storage::kSigned, ImGuiDataType_S32, "%d",
					Signed(INT32_MIN), Signed(INT32_MAX) };
			case DMUI_NUMERIC_TYPE_U32:
				return TypeInfo{ a_type, Storage::kUnsigned, ImGuiDataType_U32, "%u",
					Unsigned(0), Unsigned(UINT32_MAX) };
			case DMUI_NUMERIC_TYPE_S64:
				return TypeInfo{ a_type, Storage::kSigned, ImGuiDataType_S64, "%lld",
					Signed(INT64_MIN), Signed(INT64_MAX) };
			case DMUI_NUMERIC_TYPE_U64:
				return TypeInfo{ a_type, Storage::kUnsigned, ImGuiDataType_U64, "%llu",
					Unsigned(0), Unsigned(UINT64_MAX) };
			case DMUI_NUMERIC_TYPE_FLOAT:
				return TypeInfo{ a_type, Storage::kFloating, ImGuiDataType_Float, "%.3f",
					Floating(-FLT_MAX), Floating(FLT_MAX) };
			case DMUI_NUMERIC_TYPE_DOUBLE:
				return TypeInfo{ a_type, Storage::kFloating, ImGuiDataType_Double, "%.3f",
					Floating(-DBL_MAX), Floating(DBL_MAX) };
			default:
				return std::nullopt;
			}
		}

		[[nodiscard]] bool InRange(
			const TypeInfo& a_info,
			const DMUI_NumericValue& a_value) noexcept
		{
			switch (a_info.storage)
			{
			case Storage::kSigned:
				return a_value.i >= a_info.lowest.i && a_value.i <= a_info.highest.i;
			case Storage::kUnsigned:
				return a_value.u <= a_info.highest.u;
			case Storage::kFloating:
				return std::isfinite(a_value.f) &&
					a_value.f >= a_info.lowest.f && a_value.f <= a_info.highest.f;
			}
			return false;
		}

		[[nodiscard]] bool Equal(
			const TypeInfo& a_info,
			const DMUI_NumericValue& a_left,
			const DMUI_NumericValue& a_right) noexcept
		{
			switch (a_info.storage)
			{
			case Storage::kSigned:
				return a_left.i == a_right.i;
			case Storage::kUnsigned:
				return a_left.u == a_right.u;
			case Storage::kFloating:
				return a_left.f == a_right.f;
			}
			return false;
		}

		[[nodiscard]] bool Greater(
			const TypeInfo& a_info,
			const DMUI_NumericValue& a_left,
			const DMUI_NumericValue& a_right) noexcept
		{
			switch (a_info.storage)
			{
			case Storage::kSigned:
				return a_left.i > a_right.i;
			case Storage::kUnsigned:
				return a_left.u > a_right.u;
			case Storage::kFloating:
				return a_left.f > a_right.f;
			}
			return false;
		}

		[[nodiscard]] bool IsPositive(
			const TypeInfo& a_info,
			const DMUI_NumericValue& a_value) noexcept
		{
			switch (a_info.storage)
			{
			case Storage::kSigned:
				return a_value.i > 0;
			case Storage::kUnsigned:
				return a_value.u > 0;
			case Storage::kFloating:
				return a_value.f > 0.0;
			}
			return false;
		}

		// Calls a_function with the C++ type that backs the numeric type.
		template <class Function>
		decltype(auto) WithScalar(DMUI_NumericType a_type, Function&& a_function)
		{
			switch (a_type)
			{
			case DMUI_NUMERIC_TYPE_S8:
				return a_function(int8_t{});
			case DMUI_NUMERIC_TYPE_U8:
				return a_function(uint8_t{});
			case DMUI_NUMERIC_TYPE_S16:
				return a_function(int16_t{});
			case DMUI_NUMERIC_TYPE_U16:
				return a_function(uint16_t{});
			case DMUI_NUMERIC_TYPE_S32:
				return a_function(int32_t{});
			case DMUI_NUMERIC_TYPE_U32:
				return a_function(uint32_t{});
			case DMUI_NUMERIC_TYPE_S64:
				return a_function(int64_t{});
			case DMUI_NUMERIC_TYPE_U64:
				return a_function(uint64_t{});
			case DMUI_NUMERIC_TYPE_FLOAT:
				return a_function(float{});
			default:
				return a_function(double{});
			}
		}

		template <class T>
		[[nodiscard]] T Narrow(const DMUI_NumericValue& a_value) noexcept
		{
			if constexpr (std::floating_point<T>)
				return static_cast<T>(a_value.f);
			else if constexpr (std::signed_integral<T>)
				return static_cast<T>(a_value.i);
			else
				return static_cast<T>(a_value.u);
		}

		template <class T>
		[[nodiscard]] DMUI_NumericValue Widen(T a_value) noexcept
		{
			if constexpr (std::floating_point<T>)
				return Floating(static_cast<double>(a_value));
			else if constexpr (std::signed_integral<T>)
				return Signed(static_cast<int64_t>(a_value));
			else
				return Unsigned(static_cast<uint64_t>(a_value));
		}

		// The member of the union a storage class reads: double, int64_t, or uint64_t.
		template <class Class>
		[[nodiscard]] Class Member(const DMUI_NumericValue& a_value) noexcept
		{
			if constexpr (std::same_as<Class, double>)
				return a_value.f;
			else if constexpr (std::same_as<Class, int64_t>)
				return a_value.i;
			else
				return a_value.u;
		}

		// Up to four values packed as the type's own width, as the widgets edit them.
		class Scalars
		{
		public:
			explicit Scalars(const TypeInfo& a_info) noexcept :
				m_type(a_info.type)
			{}

			void Store(size_t a_index, const DMUI_NumericValue& a_value) noexcept
			{
				WithScalar(m_type, [&](auto a_tag) noexcept {
					using T = decltype(a_tag);
					const auto scalar = Narrow<T>(a_value);
					std::memcpy(m_bytes + a_index * sizeof(T), &scalar, sizeof(T));
				});
			}

			[[nodiscard]] DMUI_NumericValue Load(size_t a_index) const noexcept
			{
				return WithScalar(m_type, [&](auto a_tag) noexcept {
					using T = decltype(a_tag);
					T scalar{};
					std::memcpy(&scalar, m_bytes + a_index * sizeof(T), sizeof(T));
					return Widen<T>(scalar);
				});
			}

			[[nodiscard]] bool SameAt(const Scalars& a_other, size_t a_index) const noexcept
			{
				return WithScalar(m_type, [&](auto a_tag) noexcept {
					using T = decltype(a_tag);
					return std::memcmp(
							   m_bytes + a_index * sizeof(T),
							   a_other.m_bytes + a_index * sizeof(T),
							   sizeof(T)) == 0;
				});
			}

			[[nodiscard]] void* Data() noexcept { return m_bytes; }

		private:
			DMUI_NumericType m_type;
			alignas(8) std::byte m_bytes[kMaxComponents * 8]{};
		};

		struct Constraints
		{
			DMUI_NumericFlags flags{};
			DMUI_NumericValue minimum{};
			DMUI_NumericValue maximum{};
			DMUI_NumericValue step{};
			DMUI_NumericValue stepOrigin{};
		};

		// A reversed pair is swapped; the widgets expect ascending bounds.
		[[nodiscard]] Constraints Normalized(
			const TypeInfo& a_info,
			Constraints a_constraints) noexcept
		{
			if ((a_constraints.flags & kBothBounds) == kBothBounds &&
				Greater(a_info, a_constraints.minimum, a_constraints.maximum))
				std::swap(a_constraints.minimum, a_constraints.maximum);
			return a_constraints;
		}

		enum class Rounding
		{
			kNearest,
			kDown,
			kUp
		};

		[[nodiscard]] double Snap(
			double a_value,
			double a_step,
			double a_origin,
			Rounding a_rounding) noexcept
		{
			const auto steps = (a_value - a_origin) / a_step;
			const auto nearest = std::round(steps);
			// A value already on the grid must not fall to the step below.
			const auto onGrid =
				std::abs(steps - nearest) <= 1e-9 * (std::max)(1.0, std::abs(steps));
			double count = nearest;
			if (!onGrid && a_rounding == Rounding::kDown)
				count = std::floor(steps);
			else if (!onGrid && a_rounding == Rounding::kUp)
				count = std::ceil(steps);
			return a_origin + count * a_step;
		}

		// Integers compare as an unsigned key, so one walk serves both signednesses.
		template <std::integral Class>
		[[nodiscard]] uint64_t Key(Class a_value) noexcept
		{
			if constexpr (std::signed_integral<Class>)
				return static_cast<uint64_t>(a_value) ^ kSignBit;
			else
				return a_value;
		}

		template <std::integral Class>
		[[nodiscard]] Class FromKey(uint64_t a_key) noexcept
		{
			if constexpr (std::signed_integral<Class>)
				return static_cast<Class>(a_key ^ kSignBit);
			else
				return static_cast<Class>(a_key);
		}

		// Saturates at the ends of Class; the caller clamps to the type.
		template <std::integral Class>
		[[nodiscard]] Class Snap(
			Class a_value,
			Class a_step,
			Class a_origin,
			Rounding a_rounding) noexcept
		{
			const auto value = Key(a_value);
			const auto origin = Key(a_origin);
			const auto step = static_cast<uint64_t>(a_step);
			const auto below = value < origin;
			const auto distance = below ? origin - value : value - origin;
			const auto remainder = distance % step;
			auto offset = distance - remainder;
			const auto away = remainder != 0 &&
				(a_rounding == Rounding::kNearest ? remainder >= step - remainder :
				 a_rounding == Rounding::kDown ? below :
												 !below);
			if (away)
				offset = offset > UINT64_MAX - step ? UINT64_MAX : offset + step;
			if (below)
				return FromKey<Class>(offset > origin ? 0 : origin - offset);
			return FromKey<Class>(offset > UINT64_MAX - origin ? UINT64_MAX : origin + offset);
		}

		// The one place an edit is held inside the bounds and snapped to the step.
		template <class Class>
		[[nodiscard]] Class Settle(
			Class a_edited,
			const TypeInfo& a_info,
			const Constraints& a_constraints) noexcept
		{
			auto lowest = Member<Class>(a_info.lowest);
			auto highest = Member<Class>(a_info.highest);
			if ((a_constraints.flags & DMUI_NUMERIC_CLAMP) != 0)
			{
				if ((a_constraints.flags & DMUI_NUMERIC_HAS_MINIMUM) != 0)
					lowest = (std::max)(lowest, Member<Class>(a_constraints.minimum));
				if ((a_constraints.flags & DMUI_NUMERIC_HAS_MAXIMUM) != 0)
					highest = (std::min)(highest, Member<Class>(a_constraints.maximum));
			}
			auto value = (std::clamp)(a_edited, lowest, highest);
			if ((a_constraints.flags & DMUI_NUMERIC_HAS_STEP) == 0)
				return value;
			const auto step = Member<Class>(a_constraints.step);
			const auto origin = Member<Class>(a_constraints.stepOrigin);
			value = Snap(value, step, origin, Rounding::kNearest);
			if (value > highest)
				value = Snap(highest, step, origin, Rounding::kDown);
			else if (value < lowest)
				value = Snap(lowest, step, origin, Rounding::kUp);
			// With no grid point inside the bounds, the bounds win.
			return (std::clamp)(value, lowest, highest);
		}

		// The settled value as the type stores it, so a float compares as held.
		[[nodiscard]] DMUI_NumericValue Settled(
			const TypeInfo& a_info,
			const Constraints& a_constraints,
			const DMUI_NumericValue& a_edited) noexcept
		{
			DMUI_NumericValue settled{};
			switch (a_info.storage)
			{
			case Storage::kSigned:
				settled = Signed(Settle<int64_t>(a_edited.i, a_info, a_constraints));
				break;
			case Storage::kUnsigned:
				settled = Unsigned(Settle<uint64_t>(a_edited.u, a_info, a_constraints));
				break;
			case Storage::kFloating:
				settled = Floating(Settle<double>(a_edited.f, a_info, a_constraints));
				break;
			}
			Scalars native{ a_info };
			native.Store(0, settled);
			return native.Load(0);
		}

		[[nodiscard]] bool ConversionFits(Storage a_storage, char a_conversion) noexcept
		{
			constexpr std::string_view floating{ "fFeEgG" };
			constexpr std::string_view integer{ "diuxX" };
			return (a_storage == Storage::kFloating ? floating : integer)
				.find(a_conversion) != std::string_view::npos;
		}

		[[nodiscard]] bool ConsumeDigits(
			std::string_view a_format,
			size_t& a_index,
			std::string& a_spec) noexcept
		{
			size_t digits{};
			while (a_index < a_format.size() &&
				a_format[a_index] >= '0' && a_format[a_index] <= '9')
			{
				if (++digits > kMaxSpecDigits)
					return false;
				a_spec += a_format[a_index++];
			}
			return true;
		}

		[[nodiscard]] DMUI_Result ValidateScalars(
			DMUI_NumericType a_type,
			const Constraints& a_constraints,
			std::span<const DMUI_NumericValue> a_values) noexcept
		{
			const auto info = InfoFor(a_type);
			if (!info || (a_constraints.flags & ~kKnownFlags) != 0)
				return DMUI_RESULT_INVALID_ARGUMENT;
			for (const auto& value : a_values)
			{
				if (!InRange(*info, value))
					return DMUI_RESULT_INVALID_ARGUMENT;
			}
			const auto flagged = [&](DMUI_NumericFlags a_flag, const DMUI_NumericValue& a_value) noexcept {
				return (a_constraints.flags & a_flag) == 0 || InRange(*info, a_value);
			};
			if (!flagged(DMUI_NUMERIC_HAS_MINIMUM, a_constraints.minimum) ||
				!flagged(DMUI_NUMERIC_HAS_MAXIMUM, a_constraints.maximum))
				return DMUI_RESULT_INVALID_ARGUMENT;
			if ((a_constraints.flags & DMUI_NUMERIC_HAS_STEP) != 0 &&
				(!IsPositive(*info, a_constraints.step) ||
					!InRange(*info, a_constraints.step) ||
					!InRange(*info, a_constraints.stepOrigin)))
				return DMUI_RESULT_INVALID_ARGUMENT;
			return DMUI_RESULT_OK;
		}

		// An unknown presentation draws as the default: a slider where it can.
		[[nodiscard]] DMUI_NumericPresentation EffectivePresentation(
			DMUI_NumericPresentation a_presentation,
			DMUI_NumericFlags a_flags) noexcept
		{
			if (a_presentation <= DMUI_NUMERIC_PRESENTATION_INPUT)
				return a_presentation;
			return (a_flags & kBothBounds) == kBothBounds ?
				DMUI_NUMERIC_PRESENTATION_SLIDER :
				DMUI_NUMERIC_PRESENTATION_INPUT;
		}

		struct Request
		{
			DMUI_NumericType type{};
			DMUI_NumericPresentation presentation{};
			float dragSpeed{};
			const char* id{};
			std::string_view format;
			std::string_view unit;
			Constraints constraints;
			std::span<const DMUI_NumericValue> values;
		};

		struct Outcome
		{
			std::array<DMUI_NumericValue, kMaxComponents> values{};
			bool changed{};
			bool completed{};
		};

		struct Widget
		{
			ImGuiDataType dataType{};
			DMUI_NumericPresentation presentation{};
			size_t count{};
			void* values{};
			// Null where unbounded.
			const void* minimum{};
			const void* maximum{};
			const char* format{};
			float speed{};
			ImGuiSliderFlags flags{};
		};

		[[nodiscard]] bool DrawWidget(const Widget& a_widget) noexcept
		{
			if (a_widget.count > 1)
			{
				return ImGui::DragScalarN(
					"##Numeric",
					a_widget.dataType,
					a_widget.values,
					static_cast<int>(a_widget.count),
					a_widget.speed,
					a_widget.minimum,
					a_widget.maximum,
					a_widget.format,
					a_widget.flags);
			}
			switch (a_widget.presentation)
			{
			case DMUI_NUMERIC_PRESENTATION_SLIDER:
				return ImGui::SliderScalar(
					"##Numeric",
					a_widget.dataType,
					a_widget.values,
					a_widget.minimum,
					a_widget.maximum,
					a_widget.format,
					a_widget.flags);
			case DMUI_NUMERIC_PRESENTATION_DRAG:
				return ImGui::DragScalar(
					"##Numeric",
					a_widget.dataType,
					a_widget.values,
					a_widget.speed,
					a_widget.minimum,
					a_widget.maximum,
					a_widget.format,
					a_widget.flags);
			default:
				return ImGui::InputScalar(
					"##Numeric",
					a_widget.dataType,
					a_widget.values,
					nullptr,
					nullptr,
					a_widget.format);
			}
		}

		// What a drag held before snapping, so a step wider than one frame's
		// movement does not pin the value where it began.
		struct DragAnchor
		{
			ImGuiID id{};
			std::array<DMUI_NumericValue, kMaxComponents> raw{};
			std::array<DMUI_NumericValue, kMaxComponents> settled{};
		};

		[[nodiscard]] Outcome DrawScalars(const Request& a_request)
		{
			Outcome outcome;
			std::ranges::copy(a_request.values, outcome.values.begin());
			const auto info = InfoFor(a_request.type);
			const auto format = BuildNumericFormat(
				a_request.format, a_request.unit, a_request.type);
			if (!info || !format)
				return outcome;

			const auto count = a_request.values.size();
			const auto constraints = Normalized(*info, a_request.constraints);
			const auto hasMinimum = (constraints.flags & DMUI_NUMERIC_HAS_MINIMUM) != 0;
			const auto hasMaximum = (constraints.flags & DMUI_NUMERIC_HAS_MAXIMUM) != 0;
			const auto presentation = count > 1 ?
				DMUI_NUMERIC_PRESENTATION_DRAG :
				EffectivePresentation(a_request.presentation, constraints.flags);
			const auto typed = presentation != DMUI_NUMERIC_PRESENTATION_INPUT;

			Scalars minimum{ *info };
			Scalars maximum{ *info };
			minimum.Store(0, constraints.minimum);
			maximum.Store(0, constraints.maximum);
			ImGuiSliderFlags sliderFlags = ImGuiSliderFlags_None;
			if ((constraints.flags & DMUI_NUMERIC_CLAMP) != 0)
				sliderFlags |= ImGuiSliderFlags_AlwaysClamp;
			if ((constraints.flags & DMUI_NUMERIC_LOGARITHMIC) != 0 && typed &&
				hasMinimum && hasMaximum)
				sliderFlags |= ImGuiSliderFlags_Logarithmic;

			static DragAnchor anchor;
			ImGui::PushID(a_request.id);
			const auto id = ImGui::GetID("Anchor");
			const auto anchored = anchor.id == id;
			Scalars edit{ *info };
			for (size_t index = 0; index < count; ++index)
			{
				edit.Store(
					index,
					anchored && Equal(*info, a_request.values[index], anchor.settled[index]) ?
						anchor.raw[index] :
						a_request.values[index]);
			}
			const auto begun = edit;

			ImGui::SetNextItemWidth(-FLT_MIN);
			(void)DrawWidget({
				.dataType = info->imgui,
				.presentation = presentation,
				.count = count,
				.values = edit.Data(),
				.minimum = typed && hasMinimum ? minimum.Data() : nullptr,
				.maximum = typed && hasMaximum ? maximum.Data() : nullptr,
				.format = format->c_str(),
				.speed = a_request.dragSpeed > 0.0f ?
					a_request.dragSpeed :
					(info->storage == Storage::kFloating ? 0.01f : 1.0f),
				.flags = sliderFlags
			});
			const auto active = ImGui::IsItemActive();
			outcome.completed = ImGui::IsItemDeactivatedAfterEdit();
			ImGui::PopID();

			DragAnchor next{ id };
			for (size_t index = 0; index < count; ++index)
			{
				const auto raw = edit.Load(index);
				if (!edit.SameAt(begun, index))
				{
					outcome.values[index] = Settled(*info, constraints, raw);
					if (!Equal(*info, outcome.values[index], a_request.values[index]))
						outcome.changed = true;
				}
				next.raw[index] = raw;
				next.settled[index] = outcome.values[index];
			}
			if (active)
				anchor = next;
			else if (anchored)
				anchor = {};
			return outcome;
		}
	}

	std::optional<std::string> BuildNumericFormat(
		std::string_view a_format,
		std::string_view a_unit,
		DMUI_NumericType a_type)
	{
		const auto info = InfoFor(a_type);
		if (!info)
			return std::nullopt;
		const auto format = a_format.empty() ? std::string_view{ info->defaultFormat } : a_format;

		std::string rebuilt;
		size_t conversions{};
		for (size_t index = 0; index < format.size();)
		{
			const auto character = format[index++];
			if (character != '%')
			{
				rebuilt += character;
				continue;
			}
			if (index >= format.size())
				return std::nullopt;
			if (format[index] == '%')
			{
				rebuilt += "%%";
				++index;
				continue;
			}

			std::string spec;
			while (index < format.size() &&
				std::string_view{ "-+ #0" }.find(format[index]) != std::string_view::npos)
				spec += format[index++];
			if (!ConsumeDigits(format, index, spec))
				return std::nullopt;
			if (index < format.size() && format[index] == '.')
			{
				spec += format[index++];
				if (!ConsumeDigits(format, index, spec))
					return std::nullopt;
			}
			// The caller's length modifiers give way to the type's own.
			size_t lengths{};
			while (index < format.size() &&
				std::string_view{ "hlLzjt" }.find(format[index]) != std::string_view::npos)
			{
				if (++lengths > 2)
					return std::nullopt;
				++index;
			}
			if (index >= format.size() ||
				!ConversionFits(info->storage, format[index]) || ++conversions > 1)
				return std::nullopt;
			rebuilt += '%';
			rebuilt += spec;
			if (a_type == DMUI_NUMERIC_TYPE_S64 || a_type == DMUI_NUMERIC_TYPE_U64)
				rebuilt += "ll";
			rebuilt += format[index++];
		}
		if (conversions != 1)
			return std::nullopt;
		for (const auto character : a_unit)
		{
			rebuilt += character;
			if (character == '%')
				rebuilt += '%';
		}
		return rebuilt;
	}

	DMUI_Result ValidateNumeric(const DMUI_NumericDescriptor& a_numeric) noexcept
	{
		if (!std::isfinite(a_numeric.dragSpeed) || a_numeric.dragSpeed < 0.0f)
			return DMUI_RESULT_INVALID_ARGUMENT;
		// A slider has nothing to span without both bounds.
		if (a_numeric.presentation == DMUI_NUMERIC_PRESENTATION_SLIDER &&
			(a_numeric.flags & kBothBounds) != kBothBounds)
			return DMUI_RESULT_INVALID_ARGUMENT;
		return ValidateScalars(
			a_numeric.type,
			{ a_numeric.flags, a_numeric.minimum, a_numeric.maximum, a_numeric.step,
				a_numeric.stepOrigin },
			std::span{ &a_numeric.value, 1 });
	}

	DMUI_Result ValidateVector(const DMUI_VectorDescriptor& a_vector) noexcept
	{
		if (a_vector.componentCount < 2 || a_vector.componentCount > kMaxComponents)
			return DMUI_RESULT_INVALID_ARGUMENT;
		return ValidateScalars(
			a_vector.type,
			{ a_vector.flags, a_vector.minimum, a_vector.maximum, a_vector.step,
				a_vector.stepOrigin },
			std::span{ a_vector.values, a_vector.componentCount });
	}

	DMUI_NumericResult DrawNumeric(const DMUI_NumericDescriptor& a_numeric)
	{
		const auto outcome = DrawScalars({
			.type = a_numeric.type,
			.presentation = a_numeric.presentation,
			.dragSpeed = a_numeric.dragSpeed,
			.id = a_numeric.id,
			.format = a_numeric.format ? a_numeric.format : "",
			.unit = a_numeric.unit ? a_numeric.unit : "",
			.constraints = { a_numeric.flags, a_numeric.minimum, a_numeric.maximum,
				a_numeric.step, a_numeric.stepOrigin },
			.values = std::span{ &a_numeric.value, 1 }
		});
		auto result = Support::MakeSized<DMUI_NumericResult>();
		result.value = outcome.values[0];
		result.changed = outcome.changed ? 1u : 0u;
		result.completed = outcome.completed ? 1u : 0u;
		return result;
	}

	DMUI_VectorResult DrawVector(const DMUI_VectorDescriptor& a_vector)
	{
		const auto outcome = DrawScalars({
			.type = a_vector.type,
			.presentation = DMUI_NUMERIC_PRESENTATION_DRAG,
			.id = a_vector.id,
			.format = a_vector.format ? a_vector.format : "",
			.unit = a_vector.unit ? a_vector.unit : "",
			.constraints = { a_vector.flags, a_vector.minimum, a_vector.maximum,
				a_vector.step, a_vector.stepOrigin },
			.values = std::span{ a_vector.values, a_vector.componentCount }
		});
		auto result = Support::MakeSized<DMUI_VectorResult>();
		std::ranges::copy(outcome.values, result.values);
		result.changed = outcome.changed ? 1u : 0u;
		result.completed = outcome.completed ? 1u : 0u;
		return result;
	}
}
