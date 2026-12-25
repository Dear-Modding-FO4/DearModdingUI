#pragma once

#include <DearModdingUI/MCM/PapyrusDispatcher.h>
#include <Scaleform/G/GFx_Movie.h>
#include <Scaleform/G/GFx_Value.h>
#include <Support/Revision.h>

namespace DearModdingUI::MCM
{
	// MCM registers root.mcm only on the MainMenu movie.
	bool ObserveMcmMovie(Scaleform::GFx::Movie* movie, Scaleform::GFx::Value*);
	Scaleform::Ptr<Scaleform::GFx::Movie> GetMcmMovie();
	bool InvokeMcm(const char* method, Scaleform::GFx::Value& result,
		std::span<const Scaleform::GFx::Value> args = {});

	// Advances the revision whenever a script calls MCM.RefreshMenu.
	void ObserveMenuRefresh(Support::Revision& a_revision);

	class NativeModSettings final : public PapyrusDispatcher
	{
	public:
		bool DispatchStatic(std::string_view script, std::string_view function,
			std::span<const PapyrusArgument> args, const std::optional<dmui::SettingValue>& target,
			PapyrusDispatchCompletion completion) override;
	};
}
