#include "Arguments.h"
#include "Scopes.h"

#include <DearModdingUI/UIBindings.generated.h>
#include <DearModdingUI/host/Host.h>
#include <Support/SizedStruct.h>

#include <imgui/imgui.h>

#include <format>
#include <string>

// The hatch: lends the host's Dear ImGui to a client built from the same one.
namespace DearModdingUI::UI::Bindings
{
	namespace
	{
		constexpr size_t kMaxVersionBytes{ 64 };

		// What IMGUI_CHECKVERSION compares, and the commit one version covers.
		[[nodiscard]] bool SameBuild(
			const DMUI_ImGuiRequest& a_request,
			std::string_view a_version,
			std::string_view a_commit) noexcept
		{
			return a_version == IMGUI_VERSION && a_commit == DMUI_IMGUI_COMMIT &&
				a_request.ioSize == sizeof(ImGuiIO) && a_request.styleSize == sizeof(ImGuiStyle) &&
				a_request.vec2Size == sizeof(ImVec2) && a_request.vec4Size == sizeof(ImVec4) &&
				a_request.drawVertSize == sizeof(ImDrawVert) &&
				a_request.drawIdxSize == sizeof(ImDrawIdx);
		}
	}

	DMUI_Result DMUI_CALL AcquireImGui(
		DMUI_ClientHandle a_client,
		const DMUI_ImGuiRequest* a_request,
		DMUI_ImGuiAccess* a_access) noexcept
	{
		const auto call = Enter(a_client);
		if (call.Refused())
			return call.result;
		const auto request = Support::ReadSized(a_request);
		if (!request || !a_access)
			return DMUI_RESULT_INVALID_ARGUMENT;
		// Text the host cannot read is another build's, like any other difference.
		const auto version = ReadString(request->version, kMaxVersionBytes, true).value_or({});
		const auto commit = ReadString(request->commit, kMaxVersionBytes, true).value_or({});
		if (!SameBuild(*request, version, commit))
		{
			return Guarded([&] {
				ReportClientProblem(
					a_client,
					DMUI_SEVERITY_ERROR,
					"Dear ImGui",
					std::format(
						"A page was built with Dear ImGui {} ({:.8}); this host needs {} ({:.8})",
						version,
						commit,
						IMGUI_VERSION,
						DMUI_IMGUI_COMMIT));
				return DMUI_RESULT_IMGUI_MISMATCH;
			});
		}

		auto access = Support::MakeSized<DMUI_ImGuiAccess>();
		// Where nothing draws the context stays null, and the page makes no call.
		if (call.draw)
		{
			access.context = ImGui::GetCurrentContext();
			ImGui::GetAllocatorFunctions(&access.allocate, &access.free, &access.allocatorUserData);
		}
		return Support::WriteSized(a_access, access) ?
			DMUI_RESULT_OK :
			DMUI_RESULT_INVALID_ARGUMENT;
	}
}
