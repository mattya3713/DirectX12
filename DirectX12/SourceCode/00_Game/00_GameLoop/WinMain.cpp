#include "Main.h"
#include <crtdbg.h>
#include <filesystem>
#include <vector>
#include "99_Utility/Diagnostics/CrashDumpHandler.h"


/**********************************************************
* @brief     : ゲームを起動する.
* @param[in] : hInstance     アプリケーションのインスタンス.
* @param[in] : hPrevInstance 未使用.
* @param[in] : lpCmdLine     未使用.
* @param[in] : nCmdShow      未使用.
* @return    : INT           終了コード.
**********************************************************/
INT WINAPI WinMain(
	_In_ HINSTANCE hInstance,
	_In_opt_ HINSTANCE hPrevInstance,
	_In_ PSTR lpCmdLine,
	_In_ INT nCmdShow)
{
	// 実行ファイルの配置場所へカレントディレクトリを移す.
	// 切詰め時はバッファ長が戻るため、バッファを拡張して再試行する.
	std::vector<wchar_t> executable_path(MAX_PATH);
	DWORD path_capacity{ MAX_PATH };
	DWORD path_length{ GetModuleFileNameW(nullptr, executable_path.data(), path_capacity) };
	while ((path_length == path_capacity) && (path_capacity < MAXDWORD))
	{
		// DWORDの容量上限を超えない範囲で拡張する.
		path_capacity = ((MAXDWORD - path_capacity) < path_capacity) ? MAXDWORD : (path_capacity * 2);
		executable_path.resize(path_capacity);
		path_length = GetModuleFileNameW(nullptr, executable_path.data(), path_capacity);
	}
	if ((path_length != 0) && (path_length < path_capacity))
	{
		std::filesystem::current_path(std::filesystem::path(executable_path.data()).parent_path());
	}

	// 未処理例外時にDumps\へクラッシュダンプを書き出すようにする.
	Diagnostics::InstallCrashDumpHandler();

	// メモリリークを検出する.
	_CrtSetDbgFlag(_CRTDBG_ALLOC_MEM_DF | _CRTDBG_LEAK_CHECK_DF);

	std::unique_ptr<Main> p_main{ std::make_unique<Main>() };
	int exit_code{ 1 };

	// ウィンドウとゲームを初期化できた場合だけ実行する.
	if (SUCCEEDED(p_main->InitWindow(hInstance, 0, 0, WND_W, WND_H)) &&
		SUCCEEDED(p_main->Create()))
	{
		exit_code = p_main->Loop();
	}

	p_main->Release();
	return exit_code;
}
