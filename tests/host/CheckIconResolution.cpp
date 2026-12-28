#include "../Harness.h"

#include <DearModdingUI/host/HostAPIEntries.h>

#include <Support/SizedStruct.h>

#include <array>

namespace vmm_tests
{
	using DearModdingUI::HostAPIInternal::ApiResolveIconGlyph;

	void run_icon_resolution_checks(Runner& runner)
	{
		runner.test("host icon query rejects unterminated request strings", [] {
			std::array<char, 129> overlongName{};
			overlongName.fill('a');
			std::array<char, 257> overlongMetadata{};
			overlongMetadata.fill('b');
			auto request = DearModdingUI::Support::MakeSized<DMUI_IconResolutionRequest>();
			request.explicitName = overlongName.data();
			uint32_t glyph{ 0xFFFFFFFFu };
			require(
				ApiResolveIconGlyph(&request, &glyph) ==
						DMUI_RESULT_INVALID_ARGUMENT &&
					glyph == 0,
				"nonterminated explicit name was accepted");
			request.explicitName = nullptr;
			request.primaryMetadata = overlongMetadata.data();
			glyph = 0xFFFFFFFFu;
			require(
				ApiResolveIconGlyph(&request, &glyph) ==
						DMUI_RESULT_INVALID_ARGUMENT &&
					glyph == 0,
				"nonterminated metadata was accepted");
		});
	}
}
