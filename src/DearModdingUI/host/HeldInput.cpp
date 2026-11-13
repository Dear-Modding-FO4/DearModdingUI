#include <DearModdingUI/host/HeldInput.h>

#include <DearModdingUI/host/ControllerNavigation.h>
#include <DearModdingUI/host/Actions.h>
#include <DearModdingUI/host/PointerRouting.h>

namespace DearModdingUI
{
	size_t ReleaseHeldInput() noexcept
	{
		const auto released = Actions::ReleaseActiveKeys();
		ControllerNavigation::Reset();
		PointerRouting::Reset();
		return released;
	}
}
