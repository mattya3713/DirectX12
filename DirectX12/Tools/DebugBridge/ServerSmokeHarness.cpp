// DebugBridgeサーバーのスタンドアロン動作確認ハーネス(ゲーム起動なしで検証する).
// PowerShellクライアント(PipeClientSmokeTest.ps1)を子プロセスで起動し、
// Pump()を回しながら応答が正しく返るかを確認する.
// ビルド例(DirectX12ディレクトリから):
//   cl /nologo /EHsc /std:c++20 /W4 /utf-8 /MDd /D_DEBUG /I SourceCode /I Data\Library ^
//     tools\DebugBridge\ServerSmokeHarness.cpp ^
//     SourceCode\99_Utility\DebugBridge\DebugBridgeServer.cpp /Fe:ServerSmokeHarness.exe
//   ServerSmokeHarness.exe

#include <algorithm>
#include <chrono>
#include <Windows.h>
#include <iostream>
#include <string>

#include "../../SourceCode/99_Utility/DebugBridge/DebugBridgeServer.h"

int main()
{
	DebugBridgeServer server{};

	server.SetRuntimeInfoResolver([]() -> nlohmann::json {
		return {
			{ "player", { { "hp", 80.0 }, { "maxHp", 100.0 }, { "stateId", 0 }, { "combo", 3 } } },
			{ "boss",   { { "hp", 55.0 }, { "maxHp", 100.0 }, { "stateId", 2 } } },
			{ "timeScale", 1.0 },
			{ "paused", false },
		};
	});

	// テスト専用のコマンドを登録してからサーバーを起動する.
	server.GetRegistry().Register("demo.echo", "Echo a string", [](const nlohmann::json& Payload) -> nlohmann::json {
		if (!Payload.contains("text") || !Payload.at("text").is_string()) {
			throw DebugBridgeError("E_INVALID_PARAMS", "payload.text (string) is required");
		}
		return { { "echo", Payload.at("text") } };
	});
	const std::wstring pipe_name{ L"senzan.debugbridge.smoke." + std::to_wstring(GetCurrentProcessId()) };
	if (!server.Start(L"\\\\.\\pipe\\" + pipe_name))
	{
		std::cout << "[FAIL] server start" << std::endl;
		return 1;
	}

	// クライアントを起動し、終了するまでサーバーを更新する.
	std::wstring command = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -File tools\\DebugBridge\\PipeClientSmokeTest.ps1 -CheckRegistry -PipeName " + pipe_name;
	SECURITY_ATTRIBUTES security{};
	security.nLength = sizeof(security);
	security.bInheritHandle = TRUE;
	HANDLE output_read{};
	HANDLE output_write{};
	if (!CreatePipe(&output_read, &output_write, &security, 0)) {
		std::cout << "[FAIL] client output pipe" << std::endl;
		server.Stop();
		return 1;
	}
	if (!SetHandleInformation(output_read, HANDLE_FLAG_INHERIT, 0)) {
		CloseHandle(output_read);
		CloseHandle(output_write);
		server.Stop();
		return 1;
	}
	STARTUPINFOW startup{};
	startup.cb = sizeof(startup);
	startup.dwFlags = STARTF_USESTDHANDLES;
	startup.hStdOutput = output_write;
	startup.hStdError = output_write;
	startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
	PROCESS_INFORMATION process{};
	if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process))
	{
		std::cout << "[FAIL] client start" << std::endl;
		CloseHandle(output_read);
		CloseHandle(output_write);
		server.Stop();
		return 1;
	}
	CloseHandle(process.hThread);
	CloseHandle(output_write);

	// 出力パイプが満杯にならないよう実行中も読み取る.
	const auto drain_output = [&]() {
		DWORD available{};
		while (PeekNamedPipe(output_read, nullptr, 0, nullptr, &available, nullptr) && available > 0) {
			char buffer[1024]{};
			DWORD read{};
			if (!ReadFile(output_read, buffer, (std::min)(available, static_cast<DWORD>(sizeof(buffer))), &read, nullptr) || read == 0) { break; }
			std::cout.write(buffer, read);
		}
	};

	const auto deadline{ std::chrono::steady_clock::now() + std::chrono::seconds{ 15 } };
	DWORD wait_result{ WAIT_TIMEOUT };
	while (std::chrono::steady_clock::now() < deadline)
	{
		if (!server.IsRunning()) {
			std::cout << "[FAIL] server stopped before client completed" << std::endl;
			break;
		}
		server.Pump();
		drain_output();
		wait_result = WaitForSingleObject(process.hProcess, 5);
		if (wait_result != WAIT_TIMEOUT) { break; }
	}

	DWORD exit_code{ 1 };
	if (wait_result == WAIT_OBJECT_0) {
		if (!GetExitCodeProcess(process.hProcess, &exit_code)) { exit_code = 1; }
	}
	else {
		// このハーネスが起動した子プロセスだけを終了する.
		TerminateProcess(process.hProcess, 1);
		WaitForSingleObject(process.hProcess, 1000);
		std::cout << "[FAIL] client did not finish" << std::endl;
	}
	drain_output();
	CloseHandle(output_read);
	CloseHandle(process.hProcess);
	server.Stop();

	const bool pass{ wait_result == WAIT_OBJECT_0 && exit_code == 0 };
	std::cout << (pass ? "HARNESS PASS" : "HARNESS FAIL") << std::endl;
	return pass ? 0 : 1;
}
