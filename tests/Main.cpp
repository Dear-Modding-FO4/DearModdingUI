#include "Harness.h"

#include <iostream>

int wmain(int argc, wchar_t** argv)
{
	using namespace vmm_tests;
	if (argc == 3 && std::wstring_view{ argv[1] } == L"--mcm-scan")
		return ScanMcmConfigs(argv[2]);
	if (argc != 1)
	{
		std::cerr << "Usage: dmui-tests [--mcm-scan <Data\\MCM\\Config>]\n";
		return 2;
	}
	std::cout.setf(std::ios::unitbuf);

	Runner runner;
	run_subsystem_health_checks(runner);
	run_imgui_platform_checks(runner);
	run_engine_key_checks(runner);
	run_thread_message_tap_checks(runner);
	run_imgui_win32_integration_checks(runner);
	run_coalesced_task_checks(runner);
	run_papyrus_callable_checks(runner);
	run_dear_modding_ui_checks(runner);
	run_icon_resolution_checks(runner);
	run_settings_table_checks(runner);
	run_hotkey_checks(runner);
	run_pointer_routing_checks(runner);
	run_presentation_service_checks(runner);
	run_mcm_checks(runner);
	run_mcm_availability_checks(runner);
	run_mcm_binding_checks(runner);
	run_mcm_file_choice_checks(runner);
	run_mcm_global_value_checks(runner);
	run_mcm_settings_ini_checks(runner);
	run_mcm_keybind_checks(runner);
	run_mcm_runtime_checks(runner);
	run_mcm_action_checks(runner);
	run_ui_contract_checks(runner);
	run_draw_list_checks(runner);

	std::cout << '\n' << runner.tests() - runner.failures() << '/' << runner.tests() << " checks passed\n";
	return runner.failures() == 0 ? 0 : 1;
}
