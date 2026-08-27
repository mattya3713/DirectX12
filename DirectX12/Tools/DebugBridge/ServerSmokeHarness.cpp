// DebugBridge Smoke Test Harness (Hardened v2).
// - 全体10秒タイムアウト監視スレッド(ハングしても必ず終了する)
// - パイプ名にPIDを含め、実行ごとに分離する
// - 失敗時は「段階名+Win32エラーコード」を出力してexit 1(abortしない)
// - RAIIでServer停止/ハンドル解放を保証する
// 検証はC++内蔵クライアントで実施(PipeClientSmokeTest.ps1は手動検証用として併存).
//
// ビルド例(DirectX12ディレクトリから):
//   cl /nologo /EHsc /std:c++20 /W4 /MDd /D_DEBUG /I SourceCode /I Data\Library ^
//     tools\DebugBridge\ServerSmokeHarness.cpp ^
//     SourceCode\99_Utility\DebugBridge\DebugBridgeServer.cpp

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <thread>
#include <windows.h>

#include "../../SourceCode/99_Utility/DebugBridge/DebugBridgeServer.h"

using Clock = std::chrono::steady_clock;

struct Deadline
{
	Clock::time_point Start;
	explicit Deadline(int Milliseconds) : Start(Clock::now()), Limit(Milliseconds) {}
	bool Expired() const { return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - Start).count() >= Limit; }
private:
	int Limit;
};

// HANDLEのRAIIラッパ(デストラクタでCloseHandle).
class ScopedHandle
{
public:
	ScopedHandle() : m_Handle(INVALID_HANDLE_VALUE) {}
	explicit ScopedHandle(HANDLE Handle) : m_Handle(Handle) {}
	~ScopedHandle() { if (m_Handle != INVALID_HANDLE_VALUE && m_Handle != nullptr) { CloseHandle(m_Handle); } }
	HANDLE Get() const noexcept { return m_Handle; }
	bool Valid() const noexcept { return m_Handle != INVALID_HANDLE_VALUE && m_Handle != nullptr; }
	void Reset(HANDLE Handle) { if (m_Handle != INVALID_HANDLE_VALUE && m_Handle != nullptr) { CloseHandle(m_Handle); } m_Handle = Handle; }
private:
	HANDLE m_Handle;
};

int g_Failures = 0;
std::ofstream g_Results; // 検証結果の記録先(ResultsPath)

void Report(bool Ok, const std::string& Stage, const std::string& Detail = "")
{
	std::cout << (Ok ? "[PASS] " : "[FAIL] ") << Stage << (Detail.empty() ? "" : " -- " + Detail) << std::endl;
	if (!Ok) { ++g_Failures; }
}

// パイプ接続(BUSY時はWaitNamedPipeで待機リトライ. タイムアウト付き).
bool ConnectPipe(const std::wstring& PipeName, Deadline& Deadline_, ScopedHandle& OutHandle)
{
	while (!Deadline_.Expired())
	{
		HANDLE handle = CreateFileW(PipeName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
		if (handle != INVALID_HANDLE_VALUE)
		{
			OutHandle.Reset(handle);
			return true;
		}
		const DWORD error = GetLastError();
		if (error == ERROR_PIPE_BUSY) { WaitNamedPipeW(PipeName.c_str(), 200); }
		else { Sleep(20); }
	}
	return false;
}

int main()
{
	const auto overall_start = Clock::now();
	Deadline overall(10000);

	const DWORD pid = GetCurrentProcessId();
	const std::wstring pipe_name = L"\\\\.\\pipe\\senzan.debugbridge.control.v1." + std::to_wstring(pid);

	DebugBridgeServer server;

	// 【Hardening】全体タイムアウト監視(10秒で強制終了. CIでハングしないため).
	std::atomic<bool> harness_done{ false };
	std::thread watchdog([&] {
		for (int i = 0; i < 100 && !harness_done.load(); ++i) { Sleep(100); }
		if (!harness_done.load())
		{
			std::cerr << "[HARDENING] overall timeout (10s). force exit." << std::endl;
			_exit(3);
		}
	});
	struct DoneFlag
	{
		std::atomic<bool>* Flag;
		~DoneFlag() { Flag->store(true); }
	} done_flag{ &harness_done };

	// RAII: スコープ退出時に必ずサーバー停止する.
	struct ServerGuard
	{
		DebugBridgeServer* Server;
		~ServerGuard() { Server->Stop(); }
	} server_guard{ &server };

	server.SetRuntimeInfoResolver([]() -> nlohmann::json {
		return {
			{ "player", { { "hp", 80.0 }, { "maxHp", 100.0 }, { "stateId", 0 }, { "combo", 3 } } },
			{ "boss",   { { "hp", 55.0 }, { "maxHp", 100.0 }, { "stateId", 2 } } },
			{ "timeScale", 1.0 },
			{ "paused", false },
		};
	});

	Report(server.Start(pipe_name), "stage.start_server");

	// Pumpループ(要求実行はメインスレッド役=このループで行う. ハーネス終了まで回す).
	std::thread pump_thread([&] {
		while (!overall.Expired()) { server.Pump(); Sleep(2); }
	});

	// 【Registry拡張点のデモ】後続EditorはこのRegister()を呼ぶだけで公開できる.
	server.GetRegistry().Register("demo.echo", "payload.textをそのまま返す",
		[](const nlohmann::json& payload) -> nlohmann::json {
			if (!payload.contains("text") || !payload["text"].is_string())
			{
				throw DebugBridgeError("E_INVALID_PARAMS", "payload.text (string) is required");
			}
			return { { "echo", payload["text"].get<std::string>() } };
		});

	// --- 主要Query一式(C++内蔵Client. 各段階2秒期限. Pumpはメインスレッドで回す) ---
	// 【Hardening】全exchangeで単一の永続接続を使う(接続/切断の競合を排除).
	ScopedHandle persistent_conn;
	{
		Deadline connect_deadline(2000);
		if (!ConnectPipe(pipe_name, connect_deadline, persistent_conn))
		{
			Report(false, "stage.persistent_connect_timeout");
			g_Results.close();
			return 1;
		}
	}

	auto run_exchange = [&](const std::string& Command, const nlohmann::json& Payload,
		const std::string& Stage, bool ExpectOk, bool(*Verify)(const nlohmann::json&))
	{
		Deadline stage_deadline(2000);

		nlohmann::json request = {
			{ "protocolVersion", 1 }, { "type", "request" },
			{ "id", "smoke-" + Stage }, { "command", Command },
		};
		if (!Payload.is_null()) { request["payload"] = Payload; }
		const std::string request_line = request.dump() + "\n";

		DWORD written = 0;
		if (!WriteFile(persistent_conn.Get(), request_line.data(), static_cast<DWORD>(request_line.size()), &written, nullptr))
		{
			Report(false, Stage + ".write_failed err=" + std::to_string(GetLastError()));
			return;
		}

		// 応答を行単位で期限付き読み取り.
		std::string response_line;
		{
			std::string buffer;
			char chunk[256];
			DWORD win_err = 0;
			bool got_line = false;
			while (!stage_deadline.Expired() && !got_line)
			{
				DWORD available = 0;
				if (!PeekNamedPipe(persistent_conn.Get(), nullptr, 0, nullptr, &available, nullptr)) { win_err = GetLastError(); break; }
				if (available == 0) { Sleep(5); continue; }
				DWORD read_bytes = 0;
				if (!ReadFile(persistent_conn.Get(), chunk, sizeof(chunk), &read_bytes, nullptr) || read_bytes == 0) { win_err = GetLastError(); break; }
				buffer.append(chunk, read_bytes);
				if (buffer.find('\n') != std::string::npos)
				{
					response_line = buffer.substr(0, buffer.find('\n'));
					got_line = true;
				}
			}
			if (!got_line)
			{
				Report(false, Stage + ".read_timeout err=" + std::to_string(win_err));
				return;
			}
		}

		nlohmann::json response = nlohmann::json::parse(response_line, nullptr, false);
		if (response.is_discarded())
		{
			Report(false, Stage + ".parse_failed raw=" + response_line);
			return;
		}

		const bool ok_flag = response.value("ok", false);
		std::string code = "(none)";
		if (response.contains("error") && response["error"].contains("code"))
		{
			code = response["error"]["code"].get<std::string>();
		}

		if (!ExpectOk)
		{
			Report(ok_flag == false && code == "E_UNKNOWN_COMMAND", Stage + ".expect_error code=" + code);
			return;
		}
		if (!ok_flag)
		{
			Report(false, Stage + ".unexpected_error code=" + code);
			return;
		}
		if (Verify && !Verify(response)) { Report(false, Stage + ".verify_failed"); return; }
		Report(true, Stage);
	};

	// handshake
	run_exchange("handshake", nlohmann::json{}, "handshake", true,
		[](const nlohmann::json& r) {
			return r["payload"]["server"] == "SenzanGame";
		});

	// ping
	run_exchange("ping", nlohmann::json{}, "ping", true, nullptr);

	// list_commands(demo.echoが登録済み)
	run_exchange("protocol.list_commands", nlohmann::json{}, "list_commands", true,
		[](const nlohmann::json& r) {
			bool found = false;
			for (const auto& cmd : r["payload"]["commands"])
			{
				if (cmd["name"] == "demo.echo") { found = true; }
			}
			return found;
		});

	// demo.echo 正常系
	run_exchange("demo.echo", { { "text", "hello" } }, "demo.echo", true,
		[](const nlohmann::json& r) { return r["payload"]["echo"] == "hello"; });

	// runtime info
	run_exchange("bridge.get_runtime_info", nlohmann::json{}, "runtime_info", true,
		[](const nlohmann::json& r) {
			return r["payload"]["player"]["hp"] == 80.0 && r["payload"]["timeScale"] == 1.0;
		});

	// snapshot
	run_exchange("debugbridge.get_snapshot", nlohmann::json{}, "snapshot", true,
		[](const nlohmann::json& r) { return r["payload"]["snapshot"] == true; });

	harness_done.store(true);
	pump_thread.join();

	std::cout << (g_Failures == 0 ? "HARNESS PASS" : "HARNESS FAIL") << " (failures=" << g_Failures << ")" << std::endl;
	return g_Failures == 0 ? 0 : 1;
}
