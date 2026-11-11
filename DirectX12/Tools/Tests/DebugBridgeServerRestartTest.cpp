#include "99_Utility/DebugBridge/DebugBridgeServer.h"

#if _DEBUG
#include <crtdbg.h>
#include <cstdlib>
#include <exception>
#include <thread>
#include <chrono>
#include <Windows.h>

int main()
{
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
    _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    std::set_terminate([] { std::_Exit(86); });
    {
        DebugBridgeServer server{};
        server.GetRegistry().Register("custom", "custom command", [](const nlohmann::json&) {
            return nlohmann::json{{ "ok", true }};
        });
        const std::wstring pipe{ L"\\\\.\\pipe\\senzan_restart_test_" + std::to_wstring(GetCurrentProcessId()) };
        if (!server.Start(pipe)) { return 1; }

        // 接続待ちが始まったパイプを、クライアントなしで停止する.
        bool listening{};
        for (int wait{ 0 }; wait < 200 && !listening; ++wait)
        {
            listening = WaitNamedPipeW(pipe.c_str(), NMPWAIT_NOWAIT) != FALSE;
            if (!listening) { std::this_thread::sleep_for(std::chrono::milliseconds{ 10 }); }
        }
        if (!listening) { return 6; }
        server.Stop();
        if (!server.Start(pipe)) { return 2; }
        if (!server.GetRegistry().Contains("custom")) { return 5; }
        server.Stop();
        server.Stop();
    }
    for (int i{ 0 }; i < 5; ++i)
    {
        DebugBridgeServer server{};
        server.Start(L"invalid-pipe-name");
        for (int wait{ 0 }; wait < 20 && server.IsRunning(); ++wait)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds{ 100 });
        }
        if (server.IsRunning()) { return 3; }
        server.Stop();
        const std::wstring pipe{ L"\\\\.\\pipe\\senzan_recovery_test_" + std::to_wstring(GetCurrentProcessId()) };
        if (!server.Start(pipe)) { return 4; }
        server.Stop();
    }
    return 0;
}
#else
int main() { return 0; }
#endif
