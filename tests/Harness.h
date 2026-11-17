#pragma once

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace vmm_tests
{
	class Failure final : public std::runtime_error
	{
	public:
		using std::runtime_error::runtime_error;
	};

	inline void require(bool condition, std::string message)
	{
		if (!condition)
			throw Failure(std::move(message));
	}

	class Runner
	{
	public:
		template <class Function>
		void test(std::string_view name, Function&& function)
		{
			++_tests;
			try
			{
				function();
				std::cout << "[PASS] " << name << '\n';
			}
			catch (const std::exception& error)
			{
				++_failures;
				std::cout << "[FAIL] " << name << ": " << error.what() << '\n';
			}
			catch (...)
			{
				++_failures;
				std::cout << "[FAIL] " << name << ": unknown exception\n";
			}
		}

		void info(std::string_view message) const
		{
			std::cout << "[INFO] " << message << '\n';
		}

		[[nodiscard]] int failures() const
		{
			return _failures;
		}

		[[nodiscard]] int tests() const
		{
			return _tests;
		}

	private:
		int _failures{};
		int _tests{};
	};

	void run_imgui_platform_checks(Runner& runner);
	void run_gamepad_input_checks(Runner& runner);
	void run_engine_key_checks(Runner& runner);
	void run_thread_message_tap_checks(Runner& runner);
	void run_imgui_win32_integration_checks(Runner& runner);
	void run_coalesced_task_checks(Runner& runner);
	void run_subsystem_health_checks(Runner& runner);
	void run_dear_modding_ui_checks(Runner& runner);
	void run_icon_resolution_checks(Runner& runner);
	void run_hotkey_checks(Runner& runner);
	void run_pointer_routing_checks(Runner& runner);
	void run_presentation_service_checks(Runner& runner);
	void run_mcm_text_checks(Runner& runner);
	void run_mcm_mapping_structure_checks(Runner& runner);
	void run_mcm_parsing_checks(Runner& runner);
	void run_mcm_condition_checks(Runner& runner);
	void run_mcm_integration_fixture_checks(Runner& runner);
	void run_mcm_binding_checks(Runner& runner);
	void run_mcm_file_choice_checks(Runner& runner);
	void run_mcm_global_value_checks(Runner& runner);
	void run_mcm_settings_ini_checks(Runner& runner);
	void run_mcm_keybind_checks(Runner& runner);
	void run_mcm_runtime_checks(Runner& runner);
	void run_mcm_action_checks(Runner& runner);
	void run_ui_contract_checks(Runner& runner);
	void run_draw_list_checks(Runner& runner);
}
