#include "../Harness.h"

namespace vmm_tests
{
	void run_host_api_compatibility_checks(Runner&);
	void run_page_activity_checks(Runner&);
	void run_declarative_settings_checks(Runner&);
	void run_status_checks(Runner&);
	void run_health_diagnostics_checks(Runner&);
	void run_external_open_checks(Runner&);
	void run_registry_registration_checks(Runner&);
	void run_navigation_checks(Runner&);
	void run_host_control_checks(Runner&);
	void run_host_settings_checks(Runner&);
	void run_registry_lifecycle_checks(Runner&);
	void run_text_viewer_checks(Runner&);
	void run_text_editor_checks(Runner&);
	void run_localization_checks(Runner&);

	void run_dear_modding_ui_checks(Runner& runner)
	{
		run_host_api_compatibility_checks(runner);
		run_page_activity_checks(runner);
		run_declarative_settings_checks(runner);
		run_status_checks(runner);
		run_health_diagnostics_checks(runner);
		run_external_open_checks(runner);
		run_registry_registration_checks(runner);
		run_navigation_checks(runner);
		run_host_control_checks(runner);
		run_host_settings_checks(runner);
		run_registry_lifecycle_checks(runner);
		run_text_viewer_checks(runner);
		run_text_editor_checks(runner);
		run_localization_checks(runner);
	}
}
