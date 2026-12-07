#include <DearModdingUI/MCM/NativeMcm.h>
#include <DearModdingUI/MCM/PapyrusValue.h>
#include <RE/B/BSScriptUtil.h>

#include <array>
#include <mutex>

namespace DearModdingUI::MCM
{
	using Value = Scaleform::GFx::Value;
	namespace
	{
		std::mutex movieMutex;
		Scaleform::Ptr<Scaleform::GFx::Movie> mainMovie;

		std::optional<Value> SettingArgument(const PapyrusArgument& arg)
		{
			const auto value = ToPapyrus(arg.value, arg.kind);
			if (!value)
				return {};
			switch (arg.kind) {
			case SourceValueKind::kBool: return Value{ RE::BSScript::get<bool>(*value) };
			case SourceValueKind::kInt: return Value{ RE::BSScript::get<int32_t>(*value) };
			case SourceValueKind::kFloat: return Value{ double(RE::BSScript::get<float>(*value)) };
			case SourceValueKind::kString: return Value{ std::get<std::string>(arg.value).c_str() };
			default: return {};
			}
		}

		std::optional<dmui::SettingValue> ReadResult(const Value& value, const dmui::SettingValue& target)
		{
			RE::BSScript::Variable converted;
			if (value.IsInt()) converted = value.GetInt();
			else if (value.IsBoolean()) converted = value.GetBoolean();
			else if (value.IsNumber()) converted = static_cast<float>(value.GetNumber());
			else if (value.IsString()) converted = RE::BSFixedString{ value.GetString() };
			else return {};
			return FromPapyrus(converted, target);
		}
	}

	bool ObserveMcmMovie(Scaleform::GFx::Movie* movie, Value*)
	{
		Value url;
		if (movie && movie->GetVariable(&url, "root.loaderInfo.url") && url.IsString() &&
			_stricmp(url.GetString(), "Interface/MainMenu.swf") == 0) {
			std::scoped_lock lock(movieMutex);
			mainMovie.reset(movie);
		}
		return true;
	}

	Scaleform::Ptr<Scaleform::GFx::Movie> GetMcmMovie()
	{
		std::scoped_lock lock(movieMutex);
		return mainMovie;
	}

	bool InvokeMcm(const char* method, Value& result, std::span<const Value> args)
	{
		auto movie = GetMcmMovie();
		Value api;
		return movie && movie->GetVariable(&api, "root.mcm") && api.IsObject() &&
			api.Invoke(method, &result, args.data(), args.size());
	}

	bool NativeModSettings::DispatchStatic(std::string_view script, std::string_view function,
		std::span<const PapyrusArgument> args, const std::optional<dmui::SettingValue>& target,
		PapyrusDispatchCompletion completion)
	{
		if (script != "MCM" || args.size() < 2 || args.size() > 3)
			return false;
		const bool write = args.size() == 3;
		const auto prefix = write ? std::string_view{"SetModSetting"} : std::string_view{"GetModSetting"};
		if (!function.starts_with(prefix) || (!write && !target))
			return false;
		std::array<Value, 3> values;
		for (size_t i = 0; i < args.size(); ++i) {
			auto value = SettingArgument(args[i]);
			if (!value) return false;
			values[i] = std::move(*value);
		}
		Value read;
		if (write) {
			Value accepted;
			if (!InvokeMcm(std::string{function}.c_str(), accepted, values) ||
				!accepted.IsBoolean() || !accepted.GetBoolean())
				return false;
		}
		auto getter = std::string{"GetModSetting"} + std::string{function.substr(prefix.size())};
		if (!InvokeMcm(getter.c_str(), read, std::span(values).first(2))) return false;
		const auto result = ReadResult(read, write ? args.back().value : *target);
		if (!result) return false;
		if (write) {
			// The native float store narrows to 32 bits.
			auto expected = args.back().value;
			if (auto number = std::get_if<double>(&expected); number && args.back().kind == SourceValueKind::kFloat)
				*number = static_cast<float>(*number);
			if (*result != expected) return false;
			REX::INFO("DearModdingUI-MCM: MCM confirmed {} {} by native readback",
				std::get<std::string>(args[0].value), std::get<std::string>(args[1].value));
		}
		if (completion) completion(true, result);
		return true;
	}
}
