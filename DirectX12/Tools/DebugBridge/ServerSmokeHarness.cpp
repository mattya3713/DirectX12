// DebugBridgeサーバーのスタンドアロン動作確認ハーネス(ゲーム起動なしで検証する).
// PowerShellクライアント(PipeClientSmokeTest.ps1)を子プロセスで起動し、
// Pump()を回しながら応答が正しく返るかを確認する.
// ビルド例(DirectX12ディレクトリから):
//   cl /nologo /EHsc /std:c++20 /W4 /I SourceCode /I Data\Library ^
//     tools\DebugBridge\ServerSmokeHarness.cpp ^
//     SourceCode\99_Utility\DebugBridge\DebugBridgeServer.cpp

#include <chrono>
#include <Windows.h>
#include <iostream>

#include "../../SourceCode/99_Utility/DebugBridge/DebugBridgeServer.h"

int main()
{
	DebugBridgeServer server;

	server.SetRuntimeInfoResolver([]() -> nlohmann::json {
		return {
			{ "player", { { "hp", 80.0 }, { "maxHp", 100.0 }, { "stateId", 0 }, { "combo", 3 } } },
			{ "boss",   { { "hp", 55.0 }, { "maxHp", 100.0 }, { "stateId", 2 } } },
			{ "timeScale", 1.0 },
			{ "paused", false },
		};
	});

	if (!server.Start(L"\\\\.\\pipe\\senzan.debugbridge.control.v1"))
	{
		std::cout << "[FAIL] server start" << std::endl;
		return 1;
	}

	// クライアントを起動し、終了するまでサーバーを更新する.
	wchar_t command[] = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\\DebugBridge\\PipeClientSmokeTest.ps1";
	STARTUPINFOW startup{};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process{};
	if (!CreateProcessW(nullptr, command, nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process))
	{
		std::cout << "[FAIL] client start" << std::endl;
		server.Stop();
		return 1;
	}
	CloseHandle(process.hThread);

	const auto start = std::chrono::steady_clock::now();
	DWORD wait_result = WAIT_TIMEOUT;
	while (std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count() < 15.0)
	{
		server.Pump();
		wait_result = WaitForSingleObject(process.hProcess, 5);
		if (wait_result != WAIT_TIMEOUT) { break; }
	}

	DWORD exit_code = 1;
	if (wait_result == WAIT_OBJECT_0) {
		if (!GetExitCodeProcess(process.hProcess, &exit_code)) { exit_code = 1; }
	}
	else {
		// このハーネスが起動した子プロセスだけを終了する.
		TerminateProcess(process.hProcess, 1);
		WaitForSingleObject(process.hProcess, 1000);
		std::cout << "[FAIL] client did not finish" << std::endl;
	}
	CloseHandle(process.hProcess);
	server.Stop();

	const bool pass = wait_result == WAIT_OBJECT_0 && exit_code == 0;
	std::cout << (pass ? "HARNESS PASS" : "HARNESS FAIL") << std::endl;
	return pass ? 0 : 1;
}
