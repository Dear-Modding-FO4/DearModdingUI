#include "../Harness.h"

#include <Support/SizedStruct.h>

#include <array>
#include <cstdint>

namespace vmm_tests
{
	namespace
	{
		struct Sample
		{
			uint32_t structSize;
			uint32_t first;
			uint32_t second;
		};

		// Sample as its first minor had it, before `second` was appended.
		struct OlderSample
		{
			uint32_t structSize;
			uint32_t first;
		};

		// What a client built against a later minor passes.
		struct LaterSample
		{
			uint32_t structSize;
			uint32_t first;
			uint32_t second;
			uint32_t appended;
		};

		// An older caller's struct, then memory the host must not touch.
		struct OlderCaller
		{
			OlderSample sample;
			uint32_t beyond;
		};
	}
}

namespace DearModdingUI::Support
{
	template <>
	inline constexpr uint32_t kIntroducedSize<vmm_tests::Sample>{ sizeof(vmm_tests::OlderSample) };
}

namespace vmm_tests
{
	namespace Support = DearModdingUI::Support;

	void run_sized_struct_checks(Runner& runner)
	{
		runner.test("sized structs read and write older and newer callers inside the caller's size", [] {
			constexpr auto kOlder = static_cast<uint32_t>(sizeof(OlderSample));
			constexpr auto kLater = static_cast<uint32_t>(sizeof(LaterSample));
			constexpr uint32_t kUntouched{ 0xCCCCCCCCu };
			const auto asSample = [](auto* a_caller) {
				return reinterpret_cast<const Sample*>(a_caller);
			};

			const LaterSample later{ kLater, 1, 2, 0xAAAAAAAAu };
			auto read = Support::ReadSized(asSample(&later));
			require(read && read->structSize == sizeof(Sample) && read->first == 1 && read->second == 2,
				"a longer caller struct was not read as the host knows it");
			const OlderCaller older{ { kOlder, 1 }, kUntouched };
			read = Support::ReadSized(asSample(&older));
			require(read && read->structSize == sizeof(Sample) && read->first == 1 && read->second == 0,
				"a field an older caller lacks was read from past its struct");

			Sample tooShort{ kOlder - 4u, 1, 2 };
			require(!Support::ReadSized(&tooShort) && !Support::ReadSized<Sample>(nullptr),
				"a struct smaller than its introduced size was read");

			const std::array<LaterSample, 3> laterList{ {
				{ kLater, 10, 11, 90 }, { kLater, 20, 21, 91 }, { kLater, 30, 31, 92 }
			} };
			auto strided = Support::SizedList<Sample>::Read(asSample(laterList.data()), laterList.size());
			require(strided && strided->View().size() == 3 &&
					strided->View()[1].first == 20 && strided->View()[2].second == 31 &&
					strided->View()[2].structSize == sizeof(Sample),
				"a list with a longer caller stride was not walked by that stride");
			const std::array<OlderSample, 3> olderList{ { { kOlder, 10 }, { kOlder, 20 }, { kOlder, 30 } } };
			strided = Support::SizedList<Sample>::Read(asSample(olderList.data()), olderList.size());
			require(strided && strided->View().size() == 3 &&
					strided->View()[0].second == 0 && strided->View()[1].first == 20 &&
					strided->View()[2].first == 30 && strided->View()[2].second == 0,
				"a list with a shorter caller stride was walked by the host's stride");

			std::array<Sample, 2> exact{ { { sizeof(Sample), 1, 2 }, { sizeof(Sample), 3, 4 } } };
			exact[0].structSize = kOlder - 4u;
			require(!Support::SizedList<Sample>::Read(exact.data(), exact.size()) &&
					!Support::SizedList<Sample>::Read(nullptr, 1) &&
					Support::SizedList<Sample>::Read(nullptr, 0),
				"a short or null list was read, or an empty one refused");

			const Sample value{ sizeof(Sample), 5, 6 };
			LaterSample laterTarget{ kLater, 7, 7, 0xBBBBBBBBu };
			require(Support::WriteSized(reinterpret_cast<Sample*>(&laterTarget), value) &&
					laterTarget.structSize == kLater && laterTarget.first == 5 &&
					laterTarget.second == 6 && laterTarget.appended == 0,
				"a write kept bytes the host does not know or changed the caller's size");
			OlderCaller olderTarget{ { kOlder, 7 }, kUntouched };
			require(Support::WriteSized(reinterpret_cast<Sample*>(&olderTarget), value) &&
					olderTarget.sample.structSize == kOlder && olderTarget.sample.first == 5 &&
					olderTarget.beyond == kUntouched,
				"a write to an older caller ran past its struct or changed its size");

			Sample shortTarget{ kOlder - 4u, 7, 7 };
			require(!Support::WriteSized(&shortTarget, value) && shortTarget.first == 7,
				"a struct smaller than its introduced size was written");
		});
	}
}
