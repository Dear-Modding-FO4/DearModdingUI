#include "../support/DearModdingUITestSupport.h"
#include <Platform/files/ExternalOpen.h>
#include <Support/Utf8.h>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace vmm_tests
{
	using namespace DearModdingUI;
	using namespace support::host;

	void run_external_open_checks(Runner& runner)
	{
		runner.test("external opening rejects relative paths and malformed or oversized targets", [] {
			ExternalOpenRequest request;
			auto descriptor = ExternalTarget(DMUI_EXTERNAL_TARGET_FILE, "relative.txt");
			require(
				ValidateExternalOpenDescriptor(&descriptor, request) ==
					DMUI_RESULT_INVALID_DESCRIPTOR,
				"a relative file target was accepted");
			descriptor.targetKind = DMUI_EXTERNAL_TARGET_NONE;
			descriptor.target = nullptr;
			descriptor.application = "notepad.exe";
			require(
				ValidateExternalOpenDescriptor(&descriptor, request) ==
					DMUI_RESULT_INVALID_DESCRIPTOR,
				"a relative explicit application was accepted");
			descriptor.application = nullptr;
			std::string oversized{ "C:\\" };
			oversized.append(32768, 'x');
			descriptor.targetKind = DMUI_EXTERNAL_TARGET_FILE;
			descriptor.target = oversized.c_str();
			require(
				ValidateExternalOpenDescriptor(&descriptor, request) ==
					DMUI_RESULT_INVALID_DESCRIPTOR,
				"an oversized target was accepted");
			descriptor.targetKind = DMUI_EXTERNAL_TARGET_URI;
			descriptor.target = "https://example.invalid/\xC3(";
			require(
				ValidateExternalOpenDescriptor(&descriptor, request) ==
					DMUI_RESULT_INVALID_DESCRIPTOR,
				"malformed UTF-8 was accepted");
		});

		runner.test("virtual files preserve launch options and drive or share roots", [] {
			const ExternalOpener opener{ &FakeExternalOpen,
				[](std::string_view a_path, std::string& a_physicalFile, uint32_t*) noexcept {
					a_physicalFile = a_path == "C:\\game\\Data\\settings.ini" ?
						std::string_view{ "D:\\mod library\\winner\\settings.ini" } : a_path;
					return DMUI_RESULT_OK;
				}
			};
			const char* arguments[]{ "--reuse-window" };
			auto descriptor = ExternalTarget(
				DMUI_EXTERNAL_TARGET_VIRTUAL_FILE, "C:\\game\\Data\\settings.ini");
			descriptor.application = "C:\\Tools\\viewer.exe";
			descriptor.arguments = arguments;
			descriptor.argumentCount = 1;
			descriptor.workingDirectory = "C:\\Tools";
			uint32_t nativeError{ 999 };
			s_externalOpenCalls = 0;
			require(opener.Open(&descriptor, &nativeError) == DMUI_RESULT_OK &&
					nativeError == 0 && s_externalOpenCalls == 1 &&
					s_externalRequest.target == "D:\\mod library\\winner\\settings.ini" &&
					s_externalRequest.targetKind == DMUI_EXTERNAL_TARGET_FILE,
				"virtual file was not resolved before opening");
			require(s_externalRequest.application == descriptor.application &&
					s_externalRequest.workingDirectory == descriptor.workingDirectory &&
					s_externalRequest.arguments == std::vector<std::string>{ "--reuse-window" },
				"resolution rewrote application selection or arguments");
			auto root = ExternalTarget(DMUI_EXTERNAL_TARGET_VIRTUAL_FILE_PARENT, "D:\\settings.ini");
			require(opener.Open(&root) == DMUI_RESULT_OK &&
					s_externalRequest.targetKind == DMUI_EXTERNAL_TARGET_DIRECTORY &&
					s_externalRequest.target == "D:\\",
				"root-level parent became drive-relative");
			root.target = "\\\\server\\share\\settings.ini";
			require(opener.Open(&root) == DMUI_RESULT_OK &&
					s_externalRequest.targetKind == DMUI_EXTERNAL_TARGET_DIRECTORY &&
					s_externalRequest.target == "\\\\server\\share\\",
				"UNC root-level parent lost its share");
		});

		runner.test("backing-file resolution preserves readable file contents and releases handles", [] {
			const ExternalFileFixture fixture{ "resolution must not rewrite this file" };
			require(SetFileAttributesW(fixture.path.c_str(), FILE_ATTRIBUTE_READONLY) != 0,
				"read-only fixture attribute could not be set");
			std::string physical;
			uint32_t nativeError{ 999 };
			const auto requested = fixture.Utf8();
			require(ResolveExternalFile(requested, physical, &nativeError) == DMUI_RESULT_OK &&
					nativeError == 0,
				"mapped-file resolution failed for a readable read-only file");
			require(std::filesystem::equivalent(
						fixture.path, DearModdingUI::Support::PathFromUtf8(physical)),
				"resolved physical file identifies a different file");
			DWORD before{};
			DWORD after{};
			require(GetProcessHandleCount(GetCurrentProcess(), &before) != 0,
				"process handle count was unavailable");
			for (int iteration = 0; iteration < 16; ++iteration)
				require(ResolveExternalFile(requested, physical, &nativeError) == DMUI_RESULT_OK,
					"repeated resolution failed");
			require(GetProcessHandleCount(GetCurrentProcess(), &after) != 0 && after == before,
				"resolution leaked file, mapping, or volume handles");
			const auto exclusive = CreateFileW(
				fixture.path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
			require(exclusive != INVALID_HANDLE_VALUE, "resolution retained a file lease");
			CloseHandle(exclusive);
			std::ifstream stream{ fixture.path, std::ios::binary };
			const std::string contents{ std::istreambuf_iterator<char>{ stream }, {} };
			require(contents == "resolution must not rewrite this file" &&
					(GetFileAttributesW(fixture.path.c_str()) & FILE_ATTRIBUTE_READONLY) != 0,
				"resolution modified file contents or attributes");

			ExternalFileFixture unicodeFixture{ "unicode" };
			auto renamed = unicodeFixture.path;
			renamed += L"-\u00e9-\u6d4b\u8bd5";
			require(MoveFileW(unicodeFixture.path.c_str(), renamed.c_str()) != 0,
				"Unicode fixture rename failed");
			unicodeFixture.path = renamed;
			const auto unicodeRequested = "\\\\?\\" + unicodeFixture.Utf8();
			require(ResolveExternalFile(unicodeRequested, physical, nullptr) == DMUI_RESULT_OK,
				"Unicode extended path resolution failed");
			require(std::filesystem::equivalent(unicodeFixture.path,
						DearModdingUI::Support::PathFromUtf8(physical)),
				"Unicode backing filename was corrupted");
			const ExternalOpener opener{ &FakeExternalOpen };
			const auto descriptor = ExternalTarget(
				DMUI_EXTERNAL_TARGET_VIRTUAL_FILE_PARENT, unicodeRequested.c_str());
			require(opener.Open(&descriptor) == DMUI_RESULT_OK &&
					s_externalRequest.targetKind == DMUI_EXTERNAL_TARGET_DIRECTORY &&
					std::filesystem::equivalent(unicodeFixture.path.parent_path(),
						DearModdingUI::Support::PathFromUtf8(s_externalRequest.target)),
				"real resolution did not reach fake dispatch with the physical parent");
		});

		runner.test("backing-file failures preserve output and never create or extend a file", [] {
			const ExternalFileFixture fixture{ "" };
			const auto requested = fixture.Utf8();
			std::string physical{ "unchanged" };
			uint32_t nativeError{};
			require(ResolveExternalFile(requested, physical, &nativeError) ==
						DMUI_RESULT_EXTERNAL_RESOLUTION_UNSUPPORTED &&
					nativeError == ERROR_FILE_INVALID && physical == "unchanged" &&
					std::filesystem::file_size(fixture.path) == 0,
				"empty file was extended or reported as successfully resolved");
			const auto missing = requested + ".missing";
			require(ResolveExternalFile(missing, physical, &nativeError) ==
						DMUI_RESULT_EXTERNAL_RESOLUTION_FAILED &&
					nativeError == ERROR_FILE_NOT_FOUND && physical == "unchanged" &&
					!std::filesystem::exists(fixture.path.wstring() + L".missing"),
				"missing file was created or resolution failure lost its native error");
			const auto parent =
				DearModdingUI::Support::PathToUtf8(fixture.path.parent_path()).value_or(std::string{});
			require(ResolveExternalFile(parent, physical, &nativeError) ==
						DMUI_RESULT_EXTERNAL_RESOLUTION_UNSUPPORTED &&
					nativeError == ERROR_DIRECTORY && physical == "unchanged",
				"a directory was accepted as a backing file");
			for (const auto* device : { "\\\\.\\pipe\\dmui-never-open",
					 "\\\\?\\GLOBALROOT\\Device\\HarddiskVolume1\\anything",
					 "\\\\?\\pipe\\dmui-never-open" })
				require(ResolveExternalFile(device, physical, &nativeError) ==
						DMUI_RESULT_INVALID_DESCRIPTOR && nativeError == 0,
					"a device namespace reached file opening");

			const ExternalFileFixture unreadable{ "sharing violation" };
			const auto handle = CreateFileW(
				unreadable.path.c_str(),
				GENERIC_READ,
				0,
				nullptr,
				OPEN_EXISTING,
				0,
				nullptr);
			require(handle != INVALID_HANDLE_VALUE, "exclusive file fixture could not be opened");
			const std::unique_ptr<void, decltype(&CloseHandle)> exclusive{ handle, &CloseHandle };
			const auto unreadablePath = unreadable.Utf8();
			s_externalOpenCalls = 0;
			const ExternalOpener opener{ &FakeExternalOpen };
			auto descriptor = ExternalTarget(DMUI_EXTERNAL_TARGET_FILE, nullptr);
			for (const auto kind :
				{ DMUI_EXTERNAL_TARGET_VIRTUAL_FILE, DMUI_EXTERNAL_TARGET_VIRTUAL_FILE_PARENT })
			{
				descriptor.targetKind = kind;
				descriptor.target = requested.c_str();
				require(opener.Open(&descriptor, &nativeError) == DMUI_RESULT_EXTERNAL_RESOLUTION_UNSUPPORTED &&
						nativeError == ERROR_FILE_INVALID && s_externalOpenCalls == 0,
					"empty backing file was dispatched");
				descriptor.target = unreadablePath.c_str();
				require(opener.Open(&descriptor, &nativeError) ==
							DMUI_RESULT_EXTERNAL_RESOLUTION_FAILED &&
						nativeError == ERROR_SHARING_VIOLATION && s_externalOpenCalls == 0,
					"unreadable backing file was dispatched or lost its Windows error");
			}
		});

		runner.test("Windows argv quoting preserves empty spaces quotes and slashes", [] {
			require(QuoteWindowsArgument(L"") == L"\"\"",
				"empty argument quoting changed");
			require(QuoteWindowsArgument(L"two words") == L"\"two words\"",
				"space-containing argument quoting changed");
			require(QuoteWindowsArgument(L"a\"b") == L"\"a\\\"b\"",
				"embedded quote escaping changed");
			require(
				QuoteWindowsArgument(L"C:\\path\\") == L"\"C:\\path\\\\\"",
				"trailing backslash escaping changed");
		});
	}
}
