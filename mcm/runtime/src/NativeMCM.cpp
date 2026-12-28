#include <DearModdingUI/MCM/NativeMCM.h>
#include <DearModdingUI/MCM/PapyrusValue.h>
#include <DearModdingUI/MCM/GamePapyrusDispatcher.h>
#include <DearModdingUI/MCM/F4SETaskScheduler.h>
#include <DearModdingUI/MCM/Standalone.h>
#include <RE/B/BSScriptUtil.h>
#include <RE/B/BSScript_IVirtualMachine.h>
#include <RE/G/GameScript.h>
#include <RE/I/IMenu.h>
#include <RE/P/PauseMenu.h>
#include <RE/U/UI.h>
#include <Support/KeyCatalog.h>
#include <Support/ProcessLifetime.h>

#include <array>
#include <mutex>

namespace DearModdingUI::MCM
{
	using Value = Scaleform::GFx::Value;
	namespace
	{
		std::mutex movieMutex;
		// Releasing it during process exit would reach a dismantled Scaleform.
		Support::ProcessLifetime<Scaleform::Ptr<Scaleform::GFx::Movie>> mainMovie;

		Support::Revision* menuRevision{};

		void RefreshMenu(std::monostate)
		{
			menuRevision->Advance();
			// Replaces MCM's own function, so its open menu must refresh too.
			F4SETaskScheduler{}.ScheduleUi([] {
				auto* ui = RE::UI::GetSingleton();
				const auto pause = ui ?
					ui->GetMenu(RE::BSFixedString{ RE::PauseMenu::MENU_NAME }) : nullptr;
				Value menu;
				if (pause && pause->uiMovie &&
					pause->uiMovie->GetVariable(&menu, "root.mcm_loader.content") && menu.IsObject())
					menu.Invoke("RefreshMCM");
			});
		}

		std::optional<Value> SettingArgument(const PapyrusArgument& arg)
		{
			const auto value = ToPapyrus(arg.value, arg.kind);
			if (!value)
				return {};
			switch (arg.kind)
			{
			case SourceValueKind::kBool:
				return Value{RE::BSScript::get<bool>(*value)};
			case SourceValueKind::kInt:
				return Value{RE::BSScript::get<int32_t>(*value)};
			case SourceValueKind::kFloat:
				return Value{double(RE::BSScript::get<float>(*value))};
			case SourceValueKind::kString:
				return Value{std::get<std::string>(arg.value).c_str()};
			default:
				return {};
			}
		}

		std::optional<dmui::SettingValue> ReadResult(
			const Value& value, const dmui::SettingValue& target)
		{
			RE::BSScript::Variable converted;
			if (value.IsInt())
				converted = value.GetInt();
			else if (value.IsBoolean())
				converted = value.GetBoolean();
			else if (value.IsNumber())
				converted = static_cast<float>(value.GetNumber());
			else if (value.IsString())
				converted = RE::BSFixedString{value.GetString()};
			else
				return {};
			return FromPapyrus(converted, target);
		}
	}

	bool ObserveMcmMovie(Scaleform::GFx::Movie* movie, Value*)
	{
		Value url;
		if (movie && movie->GetVariable(&url, "root.loaderInfo.url") && url.IsString() &&
			EqualsIgnoringCase(url.GetString(), "Interface/MainMenu.swf"))
		{
			std::scoped_lock lock(movieMutex);
			mainMovie.value.reset(movie);
		}

		return true;
	}

	Scaleform::Ptr<Scaleform::GFx::Movie> GetMcmMovie()
	{
		std::scoped_lock lock(movieMutex);
		return mainMovie.value;
	}

	void ObserveMenuRefresh(Support::Revision& a_revision)
	{
		auto* game = RE::GameVM::GetSingleton();
		const auto vm = game ? game->GetVM() : nullptr;
		if (!vm)
			return;
		menuRevision = &a_revision;
		vm->BindNativeMethod("MCM", "RefreshMenu", RefreshMenu);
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
		if (Standalone::Active())
			return Standalone::DispatchSetting(function, args, target, completion);
		// Fall back only before dispatch; a retry could write twice.
		auto movie = GetMcmMovie();
		Value api;
		if (!movie || !movie->GetVariable(&api, "root.mcm") || !api.IsObject())
			return GamePapyrusDispatcher{}.DispatchStatic(
				script, function, args, target, std::move(completion));
		const bool write = args.size() == 3;
		const auto prefix =
			write ? std::string_view{"SetModSetting"} : std::string_view{"GetModSetting"};
		if (!function.starts_with(prefix) || (!write && !target))
			return false;
		std::array<Value, 3> values;
		for (size_t i = 0; i < args.size(); ++i)
		{
			auto value = SettingArgument(args[i]);
			if (!value)
				return false;
			values[i] = std::move(*value);
		}

		Value read;
		if (write)
		{
			Value accepted;
			if (!api.Invoke(
					std::string{function}.c_str(), &accepted, values.data(), values.size()) ||
				!accepted.IsBoolean() || !accepted.GetBoolean())
				return false;
		}

		auto getter = std::string{"GetModSetting"} + std::string{function.substr(prefix.size())};
		if (!api.Invoke(getter.c_str(), &read, values.data(), 2))
			return false;
		const auto result = ReadResult(read, write ? args.back().value : *target);
		if (!result)
			return false;
		if (write)
		{
			// The native float store narrows to 32 bits.
			auto expected = args.back().value;
			if (auto number = std::get_if<double>(&expected);
				number && args.back().kind == SourceValueKind::kFloat)
				*number = static_cast<float>(*number);
			if (*result != expected)
				return false;
		}

		if (completion)
			completion(true, result);
		return true;
	}
}
