#pragma once

namespace Diagnostics {

	// 未処理例外とterminate時にDumpsへダンプの保存を試みる.
	// terminate時は例外コンテキストなしで保存する.
	void InstallCrashDumpHandler();

} // namespace Diagnostics
