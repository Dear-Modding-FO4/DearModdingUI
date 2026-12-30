#include <DearModdingUI/controls/Numeric.h>

#include <Support/SizedStruct.h>

#include <DearModdingUI/controls/Controls.h>
#include <DearModdingUI/controls/FieldRow.h>
#include <DearModdingUI/controls/Motion.h>
#include <DearModdingUI/presentation/ThemeDefaults.h>
#include <imgui/imgui.h>
#include <imgui/imgui_internal.h>

#include <algorithm>
#include <array>
#include <bit>
#include <cfloat>
#include <cmath>
#include <concepts>
#include <cstdint>
#include <cstring>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <utility>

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

		// The type the union carries for T, and the one integer math runs in.
		template <class T>
		using Wide = std::conditional_t<std::floating_point<T>, double,
			std::conditional_t<std::signed_integral<T>, int64_t, uint64_t>>;

		template <class T>
		inline constexpr ImGuiDataType kDataType = std::floating_point<T> ?
			(sizeof(T) == 4 ? ImGuiDataType_Float : ImGuiDataType_Double) :
			static_cast<ImGuiDataType>(
				2 * (std::bit_width(sizeof(T)) - 1) + std::unsigned_integral<T>);

		// The integer order in ImGui's enum is what kDataType computes.
		static_assert(
			kDataType<int8_t> == ImGuiDataType_S8 && kDataType<uint8_t> == ImGuiDataType_U8 &&
			kDataType<int16_t> == ImGuiDataType_S16 && kDataType<uint16_t> == ImGuiDataType_U16 &&
			kDataType<int32_t> == ImGuiDataType_S32 && kDataType<uint32_t> == ImGuiDataType_U32 &&
			kDataType<int64_t> == ImGuiDataType_S64 && kDataType<uint64_t> == ImGuiDataType_U64);

		template <class T>
		[[nodiscard]] Wide<T> Read(const DMUI_NumericValue& a_value) noexcept
		{
			if constexpr (std::floating_point<T>)
				return a_value.f;
			else if constexpr (std::signed_integral<T>)
				return a_value.i;
			else
				return a_value.u;
		}

		template <class T>
		[[nodiscard]] T Narrow(const DMUI_NumericValue& a_value) noexcept
		{
			return static_cast<T>(Read<T>(a_value));
		}

		template <class T>
		[[nodiscard]] DMUI_NumericValue Write(T a_value) noexcept
		{
			DMUI_NumericValue value{};
			if constexpr (std::floating_point<T>)
				value.f = a_value;
			else if constexpr (std::signed_integral<T>)
				value.i = a_value;
			else
				value.u = a_value;
			return value;
		}

		template <class T>
		[[nodiscard]] bool Fits(const DMUI_NumericValue& a_value) noexcept
		{
			const auto value = Read<T>(a_value);
			if constexpr (std::floating_point<T>)
			{
				return value >= static_cast<double>(std::numeric_limits<T>::lowest()) &&
					value <= static_cast<double>(std::numeric_limits<T>::max());
			}
			else
				return std::in_range<T>(value);
		}

		struct Constraints
		{
			DMUI_NumericFlags flags{};
			DMUI_NumericValue minimum{};
			DMUI_NumericValue maximum{};
			DMUI_NumericValue step{};
			DMUI_NumericValue stepOrigin{};
		};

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

		// Saturates at the ends of the 64-bit range; the caller clamps.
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
		template <class T>
		[[nodiscard]] T Settle(T a_edited, const Constraints& a_constraints) noexcept
		{
			using W = Wide<T>;
			const auto has = [&](DMUI_NumericFlags a_flag) noexcept {
				return (a_constraints.flags & a_flag) != 0;
			};
			const auto edited = static_cast<W>(a_edited);
			const auto lowest = has(DMUI_NUMERIC_HAS_MINIMUM) ?
				Read<T>(a_constraints.minimum) :
				static_cast<W>(std::numeric_limits<T>::lowest());
			const auto highest = has(DMUI_NUMERIC_HAS_MAXIMUM) ?
				Read<T>(a_constraints.maximum) :
				static_cast<W>(std::numeric_limits<T>::max());
			// Only a typed value that already left the bounds may stay outside.
			const auto held = has(DMUI_NUMERIC_CLAMP) || (edited >= lowest && edited <= highest);
			const auto low = held ? lowest : static_cast<W>(std::numeric_limits<T>::lowest());
			const auto high = held ? highest : static_cast<W>(std::numeric_limits<T>::max());

			auto value = (std::clamp)(edited, low, high);
			if (has(DMUI_NUMERIC_HAS_STEP))
			{
				const auto step = Read<T>(a_constraints.step);
				const auto origin = Read<T>(a_constraints.stepOrigin);
				value = Snap(value, step, origin, Rounding::kNearest);
				if (value > high)
					value = Snap(high, step, origin, Rounding::kDown);
				else if (value < low)
					value = Snap(low, step, origin, Rounding::kUp);
				// With no grid point inside the bounds, the bounds win.
				value = (std::clamp)(value, low, high);
			}
			return static_cast<T>(value);
		}

		template <class T>
		[[nodiscard]] std::optional<std::string> BuildFormat(
			std::string_view a_format,
			std::string_view a_unit)
		{
			constexpr bool floating = std::floating_point<T>;
			constexpr std::string_view conversions{ floating ? "fFeEgG" : "diuxX" };
			constexpr std::string_view defaultFormat{
				floating ? "%.3f" : std::signed_integral<T> ? "%d" : "%u"
			};
			const auto format = a_format.empty() ? defaultFormat : a_format;

			const auto digits = [&](size_t& a_index, std::string& a_spec) {
				size_t count{};
				while (a_index < format.size() && format[a_index] >= '0' && format[a_index] <= '9')
				{
					if (++count > kMaxSpecDigits)
						return false;
					a_spec += format[a_index++];
				}
				return true;
			};

			std::string rebuilt;
			size_t converted{};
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
				if (!digits(index, spec))
					return std::nullopt;
				if (index < format.size() && format[index] == '.')
				{
					spec += format[index++];
					if (!digits(index, spec))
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
					conversions.find(format[index]) == std::string_view::npos || ++converted > 1)
					return std::nullopt;
				rebuilt += '%';
				rebuilt += spec;
				if constexpr (!floating && sizeof(T) == 8)
					rebuilt += "ll";
				rebuilt += format[index++];
			}
			if (converted != 1)
				return std::nullopt;
			for (const auto character : a_unit)
			{
				rebuilt += character;
				if (character == '%')
					rebuilt += '%';
			}
			return rebuilt;
		}

		[[nodiscard]] DMUI_Result ValidateScalars(
			DMUI_NumericType a_type,
			const Constraints& a_constraints,
			std::span<const DMUI_NumericValue> a_values,
			std::string_view a_format,
			std::string_view a_unit)
		{
			if (a_type < DMUI_NUMERIC_TYPE_S8 || a_type > DMUI_NUMERIC_TYPE_DOUBLE ||
				(a_constraints.flags & ~kKnownFlags) != 0)
				return DMUI_RESULT_INVALID_ARGUMENT;
			return WithScalar(a_type, [&](auto a_tag) -> DMUI_Result {
				using T = decltype(a_tag);
				const auto flagged = [&](DMUI_NumericFlags a_flag, const DMUI_NumericValue& a_value) {
					return (a_constraints.flags & a_flag) == 0 || Fits<T>(a_value);
				};
				if (!std::ranges::all_of(a_values, Fits<T>) ||
					!flagged(DMUI_NUMERIC_HAS_MINIMUM, a_constraints.minimum) ||
					!flagged(DMUI_NUMERIC_HAS_MAXIMUM, a_constraints.maximum))
					return DMUI_RESULT_INVALID_ARGUMENT;
				if ((a_constraints.flags & DMUI_NUMERIC_HAS_STEP) != 0 &&
					!(Read<T>(a_constraints.step) > 0 && Fits<T>(a_constraints.step) &&
						Fits<T>(a_constraints.stepOrigin)))
					return DMUI_RESULT_INVALID_ARGUMENT;
				return BuildFormat<T>(a_format, a_unit) ? DMUI_RESULT_OK :
														   DMUI_RESULT_INVALID_DESCRIPTOR;
			});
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

		// Where ImGui places the grab of this value, from zero to one.
		template <class T>
		[[nodiscard]] float GrabPosition(const Widget& a_widget, float a_travel) noexcept
		{
			using Wide = std::conditional_t<
				std::floating_point<T> || sizeof(T) == 8, T,
				std::conditional_t<std::signed_integral<T>, ImS32, ImU32>>;
			using Difference = std::conditional_t<
				std::floating_point<T>, T,
				std::conditional_t<sizeof(T) == 8, ImS64, ImS32>>;
			using Real = std::conditional_t<sizeof(Wide) == 8, double, float>;
			const auto low = static_cast<Wide>(*static_cast<const T*>(a_widget.minimum));
			const auto high = static_cast<Wide>(*static_cast<const T*>(a_widget.maximum));
			if (low == high)
				return 0.0f;
			auto epsilon = 0.0f;
			auto deadZone = 0.0f;
			if ((a_widget.flags & ImGuiSliderFlags_Logarithmic) != 0)
			{
				epsilon = std::pow(0.1f, static_cast<float>(std::floating_point<T> ?
					ImParseFormatPrecision(a_widget.format, 3) : 1));
				deadZone = ImGui::GetStyle().LogSliderDeadzone * 0.5f / (std::max)(a_travel, 1.0f);
			}
			return std::clamp(
				ImGui::ScaleRatioFromValueT<Wide, Difference, Real>(
					a_widget.dataType,
					static_cast<Wide>(*static_cast<const T*>(a_widget.values)),
					low, high, epsilon, deadZone),
				0.0f, 1.0f);
		}

		// The slider's number again, in a color that reads on a solid fill.
		void DrawCoveredNumber(
			const Widget& a_widget,
			const ImRect& a_frame,
			float a_fillMaxX,
			const ImVec4& a_fill) noexcept
		{
			char text[64]{};
			ImGui::DataTypeFormatString(
				text, IM_ARRAYSIZE(text), a_widget.dataType, a_widget.values, a_widget.format);
			ImGui::PushClipRect(a_frame.Min, { a_fillMaxX, a_frame.Max.y }, true);
			ImGui::PushStyleColor(ImGuiCol_Text, Theme::TextOn(a_fill));
			ImGui::RenderTextClipped(
				a_frame.Min, a_frame.Max, text, nullptr, nullptr, { 0.5f, 0.5f });
			ImGui::PopStyleColor();
			ImGui::PopClipRect();
		}

		constexpr auto kTrackPadding = 2.0f;

		// The grab as ImGui sizes it, eased toward the value.
		template <class T>
		[[nodiscard]] ImRect GrabRect(const Widget& a_widget, const ImRect& a_frame) noexcept
		{
			const auto track = a_frame.GetWidth() - kTrackPadding * 2.0f;
			auto grab = ImGui::GetStyle().GrabMinSize;
			if constexpr (std::integral<T>)
				grab = (std::max)(grab, static_cast<float>(track /
					(static_cast<double>(*static_cast<const T*>(a_widget.maximum)) -
						static_cast<double>(*static_cast<const T*>(a_widget.minimum)) + 1.0)));
			grab = (std::min)(grab, track);
			const auto travel = track - grab;
			const auto position = Motion::Ease(
				ImGui::GetItemID(), GrabPosition<T>(a_widget, travel),
				ImGui::IsItemActive() ? Motion::kDragRate : Motion::kSliderRate);
			const auto left = a_frame.Min.x + kTrackPadding + position * travel;
			return { { left, a_frame.Min.y + kTrackPadding },
				{ left + grab, a_frame.Max.y - kTrackPadding } };
		}

		// ImGui's slider without its frame and grab.
		[[nodiscard]] bool BareSlider(const Widget& a_widget) noexcept
		{
			constexpr std::array hidden{
				ImGuiCol_FrameBg, ImGuiCol_FrameBgHovered, ImGuiCol_FrameBgActive,
				ImGuiCol_SliderGrab, ImGuiCol_SliderGrabActive
			};
			for (const auto color : hidden)
				ImGui::PushStyleColor(color, ImVec4{});
			const auto edited = ImGui::SliderScalar(
				"##Numeric",
				a_widget.dataType,
				a_widget.values,
				a_widget.minimum,
				a_widget.maximum,
				a_widget.format,
				a_widget.flags);
			ImGui::PopStyleColor(static_cast<int>(hidden.size()));
			return edited;
		}

		// The number, then a thin track between two arrows, as the game draws it.
		template <class T>
		[[nodiscard]] bool DrawPlainSlider(const Widget& a_widget) noexcept
		{
			if (ImGui::TempInputIsActive(ImGui::GetID("##Numeric")))
				return BareSlider(a_widget);
			const auto origin = ImGui::GetCursorScreenPos();
			const auto width = ImGui::CalcItemWidth();
			const auto height = ImGui::GetFrameHeight();
			const auto half = height * 0.2f;
			const auto left = origin.x + width * 0.3f;
			char text[64]{};
			ImGui::DataTypeFormatString(
				text, IM_ARRAYSIZE(text), a_widget.dataType, a_widget.values, a_widget.format);
			ImGui::RenderTextClipped(origin,
				{ left - ImGui::GetStyle().ItemInnerSpacing.x, origin.y + height },
				text, nullptr, nullptr, { 1.0f, 0.5f });

			PlaceRowContent({ left + half, origin.y });
			ImGui::SetNextItemWidth(origin.x + width - left - half * 2.0f);
			ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.0f);
			// The chosen row is its focus mark.
			ImGui::PushStyleColor(ImGuiCol_Text, ImVec4{});
			ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4{});
			const auto edited = BareSlider(a_widget);
			ImGui::PopStyleColor(2);
			ImGui::PopStyleVar();
			if (!ImGui::IsItemVisible())
				return edited;

			const auto center = origin.y + height * 0.5f;
			const ImRect track{ { ImGui::GetItemRectMin().x, center - half },
				{ ImGui::GetItemRectMax().x, center + half } };
			const auto color = ImGui::GetColorU32(ImGuiCol_Text);
			auto* list = ImGui::GetWindowDrawList();
			list->AddRect(track.Min, track.Max, color, 0.0f, 0, SeparatorThickness(2.0f));
			DrawValueArrow({ track.Min.x, center }, half, -half);
			DrawValueArrow({ track.Max.x, center }, half, half);
			const auto grab = GrabRect<T>(a_widget, track);
			list->AddRectFilled(grab.Min, grab.Max, color);
			return edited;
		}

		// ImGui's slider, filled up to a gliding grab, all under the number.
		template <class T>
		[[nodiscard]] bool DrawSlider(const Widget& a_widget) noexcept
		{
			auto* list = ImGui::GetWindowDrawList();
			ImDrawListSplitter layers;
			layers.Split(list, 2);
			layers.SetCurrentChannel(list, 1);
			const auto edited = BareSlider(a_widget);
			layers.SetCurrentChannel(list, 0);

			if (ImGui::IsItemVisible())
			{
				const auto& style = ImGui::GetStyle();
				const auto id = ImGui::GetItemID();
				const auto active = ImGui::IsItemActive();
				const ImRect frame{ ImGui::GetItemRectMin(), ImGui::GetItemRectMax() };
				// The tinted hover and active frames would read as part of the fill.
				list->AddRectFilled(frame.Min, frame.Max,
					ImGui::GetColorU32(ImGuiCol_FrameBg), style.FrameRounding);
				if (!ImGui::TempInputIsActive(id))
				{
					const auto grab = GrabRect<T>(a_widget, frame);
					const auto color = IsDisabledScope() ? ImGuiCol_TextDisabled :
						active || ImGui::IsItemHovered() ? ImGuiCol_SliderGrabActive :
						ImGuiCol_SliderGrab;
					const auto fill = [&](float a_minX, float a_opacity) {
						list->AddRectFilled(
							{ a_minX, grab.Min.y },
							grab.Max,
							ImGui::GetColorU32(color, a_opacity),
							style.GrabRounding);
					};
					if (Theme::ActiveLook().shape.solidSliders)
					{
						fill(frame.Min.x + kTrackPadding, 1.0f);
						layers.SetCurrentChannel(list, 1);
						DrawCoveredNumber(a_widget, frame, grab.Max.x, ImGui::GetStyleColorVec4(color));
						layers.SetCurrentChannel(list, 0);
					}
					else
					{
						fill(frame.Min.x + kTrackPadding, Theme::kSliderFillOpacity);
						fill(grab.Min.x, 1.0f);
					}
				}
			}
			layers.Merge(list);
			return edited;
		}

		template <class T>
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
				return FieldRow::PlainValue() ?
					DrawPlainSlider<T>(a_widget) : DrawSlider<T>(a_widget);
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

		// The unsnapped drag value, so a step wider than a frame's drag still moves.
		template <class T>
		struct DragAnchor
		{
			ImGuiID id{};
			std::array<T, kMaxComponents> raw{};
			std::array<T, kMaxComponents> settled{};
		};

		template <class T>
		[[nodiscard]] Outcome DrawScalars(const Request& a_request)
		{
			Outcome outcome;
			std::ranges::copy(a_request.values, outcome.values.begin());
			const auto format = BuildFormat<T>(a_request.format, a_request.unit);
			if (!format)
				return outcome;

			const auto count = a_request.values.size();
			auto constraints = a_request.constraints;
			const auto hasMinimum = (constraints.flags & DMUI_NUMERIC_HAS_MINIMUM) != 0;
			const auto hasMaximum = (constraints.flags & DMUI_NUMERIC_HAS_MAXIMUM) != 0;
			// The widgets expect ascending bounds.
			if (hasMinimum && hasMaximum &&
				Read<T>(constraints.minimum) > Read<T>(constraints.maximum))
				std::swap(constraints.minimum, constraints.maximum);
			const auto presentation = count > 1 ?
				DMUI_NUMERIC_PRESENTATION_DRAG :
				EffectivePresentation(a_request.presentation, constraints.flags);
			const auto ranged = presentation != DMUI_NUMERIC_PRESENTATION_INPUT;

			const auto minimum = Narrow<T>(constraints.minimum);
			const auto maximum = Narrow<T>(constraints.maximum);
			ImGuiSliderFlags sliderFlags = ImGuiSliderFlags_None;
			if ((constraints.flags & DMUI_NUMERIC_CLAMP) != 0)
				sliderFlags |= ImGuiSliderFlags_AlwaysClamp;
			if ((constraints.flags & DMUI_NUMERIC_LOGARITHMIC) != 0 && ranged &&
				hasMinimum && hasMaximum)
				sliderFlags |= ImGuiSliderFlags_Logarithmic;

			static DragAnchor<T> anchor;
			ImGui::PushID(a_request.id);
			const auto id = ImGui::GetID("Anchor");
			const auto anchored = anchor.id == id;
			std::array<T, kMaxComponents> edit{};
			for (size_t index = 0; index < count; ++index)
			{
				const auto sent = Narrow<T>(a_request.values[index]);
				edit[index] = anchored && anchor.settled[index] == sent ? anchor.raw[index] : sent;
			}
			const auto begun = edit;

			ImGui::SetNextItemWidth(-FLT_MIN);
			(void)DrawWidget<T>({
				.dataType = kDataType<T>,
				.presentation = presentation,
				.count = count,
				.values = edit.data(),
				.minimum = ranged && hasMinimum ? &minimum : nullptr,
				.maximum = ranged && hasMaximum ? &maximum : nullptr,
				.format = format->c_str(),
				.speed = a_request.dragSpeed > 0.0f ?
					a_request.dragSpeed :
					(std::floating_point<T> ? 0.01f : 1.0f),
				.flags = sliderFlags
			});
			const auto active = ImGui::IsItemActive();
			outcome.completed = ImGui::IsItemDeactivatedAfterEdit();
			ImGui::PopID();

			DragAnchor<T> next{ id };
			for (size_t index = 0; index < count; ++index)
			{
				const auto sent = Narrow<T>(a_request.values[index]);
				auto held = sent;
				if (edit[index] != begun[index])
				{
					held = Settle<T>(edit[index], constraints);
					outcome.values[index] = Write(held);
					outcome.changed = outcome.changed || held != sent;
				}
				next.raw[index] = edit[index];
				next.settled[index] = held;
			}
			if (active)
				anchor = next;
			else if (anchored)
				anchor = {};
			return outcome;
		}

		[[nodiscard]] Outcome Draw(const Request& a_request)
		{
			return WithScalar(a_request.type, [&](auto a_tag) {
				return DrawScalars<decltype(a_tag)>(a_request);
			});
		}
	}

	size_t NumericSize(DMUI_NumericType a_type) noexcept
	{
		if (a_type < DMUI_NUMERIC_TYPE_S8 || a_type > DMUI_NUMERIC_TYPE_DOUBLE)
			return 0;
		return WithScalar(a_type, [](auto a_tag) { return sizeof(a_tag); });
	}

	DMUI_NumericValue LoadNumeric(DMUI_NumericType a_type, const void* a_memory) noexcept
	{
		return WithScalar(a_type, [&](auto a_tag) {
			std::memcpy(&a_tag, a_memory, sizeof(a_tag));
			return Write(a_tag);
		});
	}

	void StoreNumeric(DMUI_NumericType a_type, void* a_memory, const DMUI_NumericValue& a_value) noexcept
	{
		WithScalar(a_type, [&](auto a_tag) {
			a_tag = Narrow<decltype(a_tag)>(a_value);
			std::memcpy(a_memory, &a_tag, sizeof(a_tag));
		});
	}

	int CompareNumeric(
		DMUI_NumericType a_type,
		const DMUI_NumericValue& a_left,
		const DMUI_NumericValue& a_right) noexcept
	{
		return WithScalar(a_type, [&](auto a_tag) {
			const auto left = Read<decltype(a_tag)>(a_left);
			const auto right = Read<decltype(a_tag)>(a_right);
			return left < right ? -1 : left > right ? 1 : 0;
		});
	}

	DMUI_Result ValidateNumeric(
		const DMUI_NumericDescriptor& a_numeric,
		std::string_view a_format,
		std::string_view a_unit)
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
			std::span{ &a_numeric.value, 1 },
			a_format,
			a_unit);
	}

	DMUI_Result ValidateVector(
		const DMUI_VectorDescriptor& a_vector,
		std::string_view a_format,
		std::string_view a_unit)
	{
		if (a_vector.componentCount < 2 || a_vector.componentCount > kMaxComponents)
			return DMUI_RESULT_INVALID_ARGUMENT;
		return ValidateScalars(
			a_vector.type,
			{ a_vector.flags, a_vector.minimum, a_vector.maximum, a_vector.step,
				a_vector.stepOrigin },
			std::span{ a_vector.values, a_vector.componentCount },
			a_format,
			a_unit);
	}

	DMUI_NumericResult DrawNumeric(const DMUI_NumericDescriptor& a_numeric)
	{
		const auto outcome = Draw({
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
		const auto outcome = Draw({
			.type = a_vector.type,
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
