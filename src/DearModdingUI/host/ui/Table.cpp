#include <DearModdingUI/host/UIAdapter.h>
#include <DearModdingUI/UIBindings.generated.h>

namespace DearModdingUI::UI
{
	const DMUI_UIAPI& API() noexcept
	{
		static const auto api = Bindings::MakeAPI();
		return api;
	}
}
