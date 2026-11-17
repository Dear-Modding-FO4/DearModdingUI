#include "../Harness.h"

#include <Support/SizedStruct.h>

#include <array>
#include <cstdint>

namespace vmm_tests
{
	namespace Support = DearModdingUI::Support;

	namespace
	{
		struct Sample
		{
			uint32_t structSize;
			uint32_t first;
			uint32_t second;
		};

		// What a client built against a later minor passes.
		struct LaterSample
		{
			uint32_t structSize;
			uint32_t first;
			uint32_t second;
			uint32_t appended;
		};
	}

	void run_sized_struct_checks(Runner& runner)
	{
		runner.test("sized structs refuse short callers, read longer strides, and zero what the host lacks", [] {
			constexpr auto kLater = static_cast<uint32_t>(sizeof(LaterSample));

			const LaterSample caller{ kLater, 1, 2, 0xAAAAAAAAu };
			const auto read = Support::ReadSized(reinterpret_cast<const Sample*>(&caller));
			require(read && read->structSize == sizeof(Sample) && read->first == 1 && read->second == 2,
				"a longer caller struct was not read as the host knows it");

			Sample shortCaller{ sizeof(Sample) - 4u, 1, 2 };
			require(!Support::ReadSized(&shortCaller) && !Support::ReadSized<Sample>(nullptr),
				"a struct smaller than its introduced size was read");

			std::array<LaterSample, 3> list{ {
				{ kLater, 10, 11, 90 }, { kLater, 20, 21, 91 }, { kLater, 30, 31, 92 }
			} };
			const auto strided = Support::SizedList<Sample>::Read(
				reinterpret_cast<const Sample*>(list.data()), list.size());
			require(strided && strided->View().size() == 3 &&
					strided->View()[1].first == 20 && strided->View()[2].second == 31 &&
					strided->View()[2].structSize == sizeof(Sample),
				"a list with a longer caller stride was not walked by that stride");

			std::array<Sample, 2> exact{ { { sizeof(Sample), 1, 2 }, { sizeof(Sample), 3, 4 } } };
			const auto borrowed = Support::SizedList<Sample>::Read(exact.data(), exact.size());
			require(borrowed && borrowed->View().data() == exact.data(),
				"a list at the host's own stride was copied");
			exact[0].structSize = sizeof(Sample) - 4u;
			require(!Support::SizedList<Sample>::Read(exact.data(), exact.size()) &&
					!Support::SizedList<Sample>::Read(nullptr, 1) &&
					Support::SizedList<Sample>::Read(nullptr, 0),
				"a short or null list was read, or an empty one refused");

			LaterSample target{ kLater, 7, 7, 0xBBBBBBBBu };
			const Sample value{ sizeof(Sample), 5, 6 };
			require(Support::WriteSized(reinterpret_cast<Sample*>(&target), value) &&
					target.structSize == kLater && target.first == 5 && target.second == 6 &&
					target.appended == 0,
				"a write kept bytes the host does not know or changed the caller's size");

			Sample shortTarget{ sizeof(Sample) - 4u, 7, 7 };
			require(!Support::WriteSized(&shortTarget, value) && shortTarget.first == 7,
				"a struct smaller than its introduced size was written");
		});
	}
}
