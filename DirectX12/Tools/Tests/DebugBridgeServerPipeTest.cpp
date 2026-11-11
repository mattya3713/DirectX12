#include "99_Utility/DebugBridge/DebugBridgeServer.h"

#if _DEBUG
#include <Windows.h>
#include <crtdbg.h>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>
#include <string_view>
#include <thread>

int main(int ArgCount, char** pArgs)
{
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	std::set_terminate([] { std::_Exit(86); });

	const std::string_view mode{ ArgCount > 1 ? pArgs[1] : "unread-error" };
	DebugBridgeServer server{};
	server.GetRegistry().Register("large", "", [](const nlohmann::json&)
	{
		return nlohmann::json{ { "data", std::string(128 * 1024, 'x') } };
	});
	const std::wstring pipe_name{ L"\\\\.\\pipe\\senzan_test_" + std::to_wstring(GetCurrentProcessId()) };
	if (!server.Start(pipe_name)) { return 1; }

	HANDLE client{ INVALID_HANDLE_VALUE };
	for (int i{ 0 }; i < 200 && client == INVALID_HANDLE_VALUE; ++i)
	{
		client = CreateFileW(pipe_name.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
		if (client == INVALID_HANDLE_VALUE) { Sleep(10); }
	}
	if (client == INVALID_HANDLE_VALUE)
	{
		std::cerr << "connect failed: " << GetLastError() << '\n';
		server.Stop();
		return 2;
	}

	const std::string request{ "{\"protocolVersion\":1,\"type\":\"request\",\"id\":\"test\",\"command\":\"ping\",\"payload\":{}}\n" };
	DWORD written{};
	if (!WriteFile(client, request.data(), static_cast<DWORD>(request.size()), &written, nullptr) || written != request.size())
	{
		std::cerr << "write failed: " << GetLastError() << '\n';
		CloseHandle(client);
		server.Stop();
		return 3;
	}

	std::string response{};
	for (int i{ 0 }; i < 200; ++i)
	{
		server.Pump();
		DWORD available{};
		if (!PeekNamedPipe(client, nullptr, 0, nullptr, &available, nullptr)) { break; }
		if (available != 0)
		{
			char buffer[1024]{};
			DWORD read{};
			if (!ReadFile(client, buffer, sizeof(buffer), &read, nullptr)) { break; }
			response.append(buffer, read);
			if (response.find('\n') != std::string::npos) { break; }
		}
		Sleep(10);
	}
	const auto parsed{ nlohmann::json::parse(response, nullptr, false) };
	if (parsed.is_discarded() || parsed.value("id", "") != "test" || !parsed.value("ok", false) ||
		!parsed.contains("payload") || !parsed["payload"].value("pong", false))
	{
		std::cerr << "unexpected response: " << response << '\n';
		CloseHandle(client);
		return 4;
	}
	// 応答を読まないケースでは、データがパイプに届くまで待ってから停止する.
	const std::string pending_request{ mode == "unread-large" ?
		"{\"protocolVersion\":1,\"type\":\"request\",\"id\":\"large\",\"command\":\"large\"}\n" :
		"{\"protocolVersion\":2,\"type\":\"request\",\"id\":\"bad\",\"command\":\"ping\"}\n" };
	if (!WriteFile(client, pending_request.data(), static_cast<DWORD>(pending_request.size()), &written, nullptr) ||
		written != pending_request.size())
	{
		CloseHandle(client);
		return 5;
	}

	DWORD available{};
	for (int i{ 0 }; i < 200 && available == 0; ++i)
	{
		server.Pump();
		if (!PeekNamedPipe(client, nullptr, 0, nullptr, &available, nullptr)) { break; }
		if (available == 0) { Sleep(10); }
	}
	if (available == 0)
	{
		CloseHandle(client);
		return 6;
	}

	// エラー応答を読む場合は、内容を受け取ってから切断される.
	if (mode == "read-error")
	{
		char error_response[1024]{};
		DWORD read{};
		const bool received{ ReadFile(client, error_response, sizeof(error_response), &read, nullptr) != FALSE };
		const auto error{ nlohmann::json::parse(error_response, error_response + read, nullptr, false) };
		bool disconnected{};
		for (int i{ 0 }; i < 200 && !disconnected; ++i)
		{
			disconnected = !PeekNamedPipe(client, nullptr, 0, nullptr, nullptr, nullptr);
			if (!disconnected) { Sleep(10); }
		}
		CloseHandle(client);
		return received && disconnected && error.is_object() && error.contains("error") &&
			error["error"].value("code", "") == "E_PROTOCOL_VERSION" ? 0 : 8;
	}

	std::thread stop_thread{ [&server] { server.Stop(); } };
	if (WaitForSingleObject(stop_thread.native_handle(), 3000) != WAIT_OBJECT_0)
	{
		std::cerr << "server did not stop with an unread response\n";
		std::_Exit(7);
	}
	stop_thread.join();
	CloseHandle(client);
	return 0;
}
#else
int main() { return 0; }
#endif
