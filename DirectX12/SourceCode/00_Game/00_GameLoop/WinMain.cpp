#include "Main.h"
#include <crtdbg.h>
#include <filesystem>
#include "99_Utility/Diagnostics/CrashDumpHandler.h"


/**********************************************************
* @brief      : ゲームを起動する.
* @param[in]  : hInstance     アプリケーションのインスタンス.
* @param[in]  : hPrevInstance 未使用.
* @param[in]  : lpCmdLine     コマンドライン.
* @param[in]  : nCmdShow      初期表示方法.
* @return     : 終了コード.
**********************************************************/
INT WINAPI WinMain(
	_In_ HINSTANCE hInstance,
	_In_opt_ HINSTANCE hPrevInstance,
	_In_ PSTR lpCmdLine,
	_In_ INT nCmdShow)
{
	wchar_t executable_path[MAX_PATH]{};
	if (GetModuleFileNameW(nullptr, executable_path, MAX_PATH) != 0)
	{
		std::filesystem::current_path(std::filesystem::path(executable_path).parent_path());
	}

	// 未処理例外時にDumps\へクラッシュダンプを書き出すようにする.
	Diagnostics::InstallCrashDumpHandler();

	// メモリリークを検出する.
	_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);

	std::unique_ptr<Main> p_main = std::make_unique<Main>();
	int exit_code = 1;

	// ウィンドウとゲームを初期化できた場合だけ実行する.
	if (SUCCEEDED(p_main->InitWindow(hInstance, 0, 0, WND_W, WND_H)) &&
		SUCCEEDED(p_main->Create()))
	{
		exit_code = p_main->Loop();
	}

	p_main->Release();
	return exit_code;
}
