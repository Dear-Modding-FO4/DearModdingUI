#include "HostAPIEntries.h"

#include <DearModdingUI/presentation/IconResolver.h>
#include <Support/BoundedString.h>
#include <Support/SizedStruct.h>

#include <new>

namespace DearModdingUI::HostAPIInternal
{
	DMUI_Result ApiResolveIconGlyph(
		const DMUI_IconResolutionRequest* a_request,
		uint32_t* a_glyph) noexcept
	{
		if (!a_glyph)
			return DMUI_RESULT_INVALID_ARGUMENT;
		*a_glyph = 0;
		const auto request = Support::ReadSized(a_request);
		if (!request)
			return DMUI_RESULT_INVALID_ARGUMENT;

		const auto explicitName =
			Support::ReadBoundedString(request->explicitName, 128, true);
		const auto primaryMetadata =
			Support::ReadBoundedString(request->primaryMetadata, 256, true);
		const auto secondaryMetadata =
			Support::ReadBoundedString(request->secondaryMetadata, 256, true);
		if (!explicitName || !primaryMetadata || !secondaryMetadata ||
			!Support::ValidText(*explicitName, true) ||
			!Support::ValidText(*primaryMetadata, true) ||
			!Support::ValidText(*secondaryMetadata, true))
			return DMUI_RESULT_INVALID_ARGUMENT;

		try
		{
			*a_glyph = static_cast<uint32_t>(
				ResolveIconSelection(
					*explicitName,
					*primaryMetadata,
					*secondaryMetadata)
					.GlyphOr({}));
			return DMUI_RESULT_OK;
		}
		catch (const std::bad_alloc&)
		{
			return DMUI_RESULT_RESOURCE_EXHAUSTED;
		}
		catch (...)
		{
			return DMUI_RESULT_CALLBACK_FAILED;
		}
	}
}
