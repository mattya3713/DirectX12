#include <windows.h>
#include <crtdbg.h>
#include <cmath>
#include <cstdlib>
#include <limits>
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

	const float nan  = std::numeric_limits<float>::quiet_NaN();
	const float pinf = std::numeric_limits<float>::infinity();
	const float ninf = -std::numeric_limits<float>::infinity();

	// NaN: 各floatフィールドはそのフィールドのMinへ置換され、警告が出る.
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = nan;
		if (!ActionTimelineEditor::ClampSettings(s) || s.ComboEndTime != 0.1f) { return 10; }
	}
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = 1.0f;
		s.Windows.push_back({ nan, 0.5f });
		if (!ActionTimelineEditor::ClampSettings(s) || s.Windows[0].Start != 0.0f) { return 11; }
	}
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = 1.0f;
		s.Windows.push_back({ 0.2f, nan });
		if (!ActionTimelineEditor::ClampSettings(s) || s.Windows[0].Duration != 0.01f) { return 12; }
	}
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = 1.0f;
		s.ComboStartTime = nan;
		if (!ActionTimelineEditor::ClampSettings(s) || s.ComboStartTime != 0.0f) { return 13; }
	}
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = 1.0f;
		s.ComboStartTime = 0.2f;
		s.MinComboTransTime = nan;
		if (!ActionTimelineEditor::ClampSettings(s) || s.MinComboTransTime != 0.2f) { return 14; }
	}

	// 有限値: 順序制約に従ってクランプされる.
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = 1.0f;
		s.ComboStartTime = 2.0f;
		s.MinComboTransTime = -1.0f;
		if (!ActionTimelineEditor::ClampSettings(s)) { return 15; }
		if (s.ComboStartTime != 1.0f || s.MinComboTransTime != 1.0f) { return 16; }
	}

	// 正負無限大: 従来のstd::clampと同じ処理順・結果を維持する.
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = pinf;
		if (!ActionTimelineEditor::ClampSettings(s) || s.ComboEndTime != 3600.0f) { return 17; }
	}
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = ninf;
		if (!ActionTimelineEditor::ClampSettings(s) || s.ComboEndTime != 0.1f) { return 18; }
	}
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = 1.0f;
		s.Windows.push_back({ pinf, 0.5f });
		const float expectedStart = std::max(0.0f, 1.0f - 0.01f);
		if (!ActionTimelineEditor::ClampSettings(s) || s.Windows[0].Start != expectedStart) { return 19; }
	}
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = 1.0f;
		s.Windows.push_back({ ninf, 0.5f });
		if (!ActionTimelineEditor::ClampSettings(s) || s.Windows[0].Start != 0.0f) { return 20; }
	}
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = 1.0f;
		s.Windows.push_back({ 0.2f, pinf });
		const float expectedDuration = std::max(0.01f, 1.0f - 0.2f);
		if (!ActionTimelineEditor::ClampSettings(s) || s.Windows[0].Duration != expectedDuration) { return 21; }
	}
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = 1.0f;
		s.ComboStartTime = pinf;
		if (!ActionTimelineEditor::ClampSettings(s) || s.ComboStartTime != 1.0f) { return 22; }
	}
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = 1.0f;
		s.ComboStartTime = 0.2f;
		s.MinComboTransTime = pinf;
		if (!ActionTimelineEditor::ClampSettings(s) || s.MinComboTransTime != 1.0f) { return 23; }
	}
	{
		ActionTimelineEditor::SettingsData s{};
		s.ComboEndTime = 1.0f;
		s.ComboStartTime = 0.2f;
		s.MinComboTransTime = ninf;
		if (!ActionTimelineEditor::ClampSettings(s) || s.MinComboTransTime != 0.2f) { return 24; }
	}
	return 0;
}
