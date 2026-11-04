#include <windows.h>
#include <crtdbg.h>
#include <cstdlib>
#include <type_traits>

#include "99_Utility/Debug/Imgui/ActionTimelineEditor.h"

static_assert(!std::is_copy_constructible_v<ActionTimelineEditor>);
static_assert(!std::is_copy_assignable_v<ActionTimelineEditor>);
static_assert(!std::is_move_constructible_v<ActionTimelineEditor>);
static_assert(!std::is_move_assignable_v<ActionTimelineEditor>);

int main()
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	_set_error_mode(_OUT_TO_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);

	ActionTimelineEditor::SettingsData settings{};
	settings.ComboEndTime = 1.0f;
	settings.Windows.push_back({ 2.0f, 1.0f });
	if (!ActionTimelineEditor::ClampSettings(settings)) { return 1; }
	const auto& window = settings.Windows[0];
	if (window.Start < 0.0f || window.Duration < 0.01f || window.Start + window.Duration > settings.ComboEndTime) { return 2; }

	ActionTimelineEditor::SettingsData valid{};
	valid.Windows.push_back({ 0.2f, 0.3f });
	if (ActionTimelineEditor::ClampSettings(valid)) { return 3; }
	if (valid.Windows[0].Start != 0.2f || valid.Windows[0].Duration != 0.3f) { return 4; }
	for (float end : { 0.1f, 0.3f, 3600.0f }) {
		ActionTimelineEditor::SettingsData boundary{};
		boundary.ComboEndTime = end;
		boundary.Windows.push_back({ end, 0.01f });
		ActionTimelineEditor::ClampSettings(boundary);
		if (boundary.Windows[0].Start + boundary.Windows[0].Duration > boundary.ComboEndTime) { return 5; }
	}
	return 0;
}
