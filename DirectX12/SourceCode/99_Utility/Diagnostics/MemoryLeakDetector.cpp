#include "MemoryLeakDetector.h"

#include <crtdbg.h>

namespace Diagnostics {

// 静的オブジェクトの破棄を終えるCRTにリーク検査を任せる.
void EnableMemoryLeakCheck() noexcept
{
#if _DEBUG
	const int flags = _CrtSetDbgFlag(_CRTDBG_REPORT_FLAG);
	_CrtSetDbgFlag(flags | _CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);
	_CrtSetReportMode(_CRT_WARN, _CRTDBG_MODE_DEBUG | _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_WARN, _CRTDBG_FILE_STDERR);
#endif
}

} // namespace Diagnostics
