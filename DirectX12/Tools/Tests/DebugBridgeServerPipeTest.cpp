#include "99_Utility/DebugBridge/DebugBridgeServer.h"

#if _DEBUG
#include <Windows.h>
#include <crtdbg.h>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <string>

int main()
{
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	std::set_terminate([] { std::_Exit(86); });

	DebugBridgeServer server{};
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
	CloseHandle(client);
	server.Stop();

	const auto parsed{ nlohmann::json::parse(response, nullptr, false) };
	if (parsed.is_discarded() || parsed.value("id", "") != "test" || !parsed.value("ok", false) ||
		!parsed.contains("payload") || !parsed["payload"].value("pong", false))
	{
		std::cerr << "unexpected response: " << response << '\n';
		return 4;
	}
	return 0;
}
#else
int main() { return 0; }
#endif
