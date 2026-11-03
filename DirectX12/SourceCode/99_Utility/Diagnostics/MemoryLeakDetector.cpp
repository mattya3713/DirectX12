#include "MemoryLeakDetector.h"

#include <crtdbg.h>
#include <Windows.h>

namespace {
	_CrtMemState g_StartState{};
}

namespace Diagnostics {

// リーク検知の開始地点を記録する.
void BeginMemoryLeakCheck()
{
	_CrtMemCheckpoint(&g_StartState);
}

// 開始地点から増えたメモリを報告する.
void EndMemoryLeakCheck()
{
	_CrtMemState end_state{};
	_CrtMemCheckpoint(&end_state);

	_CrtMemState diff_state{};
	if (_CrtMemDifference(&diff_state, &g_StartState, &end_state)) {
		// デバッガとstderrの両方へ出力する.
		_CrtSetReportMode(_CRT_WARN, _CRTDBG_MODE_DEBUG | _CRTDBG_MODE_FILE);
		_CrtSetReportFile(_CRT_WARN, _CRTDBG_FILE_STDERR);

		OutputDebugStringA("========== [MemoryLeakDetector] メモリリークを検出しました ==========\n");
		_CrtMemDumpStatistics(&diff_state);
		_CrtMemDumpAllObjectsSince(&g_StartState);
	}
}

} // namespace Diagnostics
