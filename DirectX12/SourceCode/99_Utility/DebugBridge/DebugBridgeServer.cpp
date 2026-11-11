#include "DebugBridgeServer.h"

#if _DEBUG

#include <windows.h>

#include <iostream>

#include <algorithm>
#include <iterator>

// 初期化.
DebugBridgeServer::DebugBridgeServer()
	: m_Thread                    {}
	, m_Shutdown                  { false }
	, m_Running                   { false }
	, m_ForceDisconnect           { false }
	, m_DefaultCommandsRegistered { false }
	, m_Mutex                     {}
	, m_RequestQueue              {}
	, m_ResponseQueue             {}
	, m_DeferredFixedStepId       {}
	, m_RuntimeInfoResolver       {}
	, m_Registry                  {}
{
}

// 終了.
DebugBridgeServer::~DebugBridgeServer()
{
	Stop();
}

// サーバーを起動する.
bool DebugBridgeServer::Start(const std::wstring& PipeName)
{
	if (m_Running) { return true; }
	if (m_Thread.joinable()) { m_Thread.join(); }

	m_Shutdown        = false;
	m_ForceDisconnect = false;
	m_DeferredFixedStepId.clear();
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		m_RequestQueue.clear();
		m_ResponseQueue.clear();
	}

	if (!m_DefaultCommandsRegistered)
	{
		RegisterDefaultCommands();
		m_DefaultCommandsRegistered = true;
	}

	// パイプ名はスレッドへ値渡しする(lifetimeを共有しないため).
	m_Running = true;
	try
	{
		m_Thread = std::thread(&DebugBridgeServer::ThreadMain, this, PipeName);
	}
	catch (...)
	{
		m_Running = false;
		throw;
	}
	return true;
}

// サーバーを停止する.
void DebugBridgeServer::Stop()
{
	m_Shutdown = true;
	if (m_Thread.joinable()) { m_Thread.join(); }
	m_Running = false;
}

// 受信済み要求を実行して応答を積む(必ずメインスレッドから呼ぶ).
void DebugBridgeServer::Pump()
{
	std::deque<PendingRequest> batch{};
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		batch.swap(m_RequestQueue);
	}

	constexpr size_t kMaxBatchPerFrame = 16; // 溢れた要求は次フレームへ持ち越し.
	size_t processed{ 0 };

	while (!batch.empty() && processed < kMaxBatchPerFrame)
	{
		const PendingRequest request{ std::move(batch.front()) };
		batch.pop_front();
		++processed;

		nlohmann::json response = {
			{ "protocolVersion", 1 },
			{ "type", "response" },
			{ "id", request.Id },
		};

		try
		{
			if (request.Command == "qa.fixed_step" && !m_DeferredFixedStepId.empty())
			{
				response["ok"] = false;
				response["error"] = { { "code", "E_BUSY" }, { "message", "a step response is already pending" } };
			}
			else if (request.Command == "qa.fixed_step" && request.Id.empty())
			{
				response["ok"] = false;
				response["error"] = { { "code", "E_INVALID_PARAMS" }, { "message", "step request id is required" } };
			}
			else if (request.Command == "protocol.list_commands")
			{
				std::cerr << "[DBG] list_commands branch entered" << std::endl;
				nlohmann::json commands = nlohmann::json::array();
				for (const auto& entry : m_Registry.GetEntries())
				{
					commands.push_back({ { "name", entry.Name }, { "description", entry.Description } });
				}
				response["ok"] = true;
				response["payload"] = { { "commands", commands } };
			}
			else if (m_Registry.Contains(request.Command))
			{
				const nlohmann::json empty_payload{};
				const nlohmann::json& payload = request.Payload.is_object() ? request.Payload : empty_payload;
				response["ok"] = true;
				response["payload"] = m_Registry.Execute(request.Command, payload);
			}
			else
			{
				response["ok"] = false;
				response["error"] = { { "code", "E_UNKNOWN_COMMAND" }, { "message", "unknown command: " + request.Command } };
			}
		}
		catch (...)
		{
			response["ok"] = false;
			response["error"] = { { "code", "E_INTERNAL" }, { "message", "unexpected exception in command handler" } };
		}
		if (request.Command == "qa.fixed_step" && response.value("ok", false) &&
			response["payload"].is_object() && response["payload"].value("deferred", false)) {
			if (m_DeferredFixedStepId.empty()) {
				m_DeferredFixedStepId = request.Id;
				continue;
			}
			response["ok"] = false;
			response["error"] = { { "code", "E_BUSY" }, { "message", "a step response is already pending" } };
			response.erase("payload");
		}

		std::lock_guard<std::mutex> lock(m_Mutex);
		m_ResponseQueue.push_back(response.dump() + "\n"); // 応答は1メッセージ1行.
	}

	if (!batch.empty())
	{
		// 処理中に届いた要求より先に、未処理分を戻す.
		std::lock_guard<std::mutex> lock(m_Mutex);
		m_RequestQueue.insert(m_RequestQueue.begin(),
			std::make_move_iterator(batch.begin()), std::make_move_iterator(batch.end()));
	}
}

// 固定ステップの応答を完了する.
void DebugBridgeServer::CompleteFixedStep(const nlohmann::json& Payload, bool Success)
{
	if (m_DeferredFixedStepId.empty()) { return; }
	nlohmann::json response = {
		{ "protocolVersion", 1 }, { "type", "response" }, { "id", m_DeferredFixedStepId }, { "ok", Success }
	};
	if (Success) { response["payload"] = Payload; }
	else { response["error"] = { { "code", "E_QA_STEP" }, { "message", Payload.value("message", "step failed") } }; }
	m_DeferredFixedStepId.clear();
	std::lock_guard<std::mutex> lock(m_Mutex);
	m_ResponseQueue.push_back(response.dump() + "\n");
}

// 既定コマンド群を登録する.
void DebugBridgeServer::RegisterDefaultCommands()
{
	m_Registry.Register("handshake", "接続初期化. Server情報と登録コマンド一覧を返す",
		[this](const nlohmann::json&) -> nlohmann::json {
			nlohmann::json commands = nlohmann::json::array();
			for (const auto& entry : m_Registry.GetEntries()) { commands.push_back(entry.Name); }
			return { { "server", "SenzanGame" }, { "commands", commands } };
		});

	m_Registry.Register("ping", "疎通確認. pongを返す",
		[](const nlohmann::json&) -> nlohmann::json {
			return { { "pong", true } };
		});

	m_Registry.Register("bridge.get_runtime_info", "Player/Boss/TimeScale等のランタイム状態を取得する",
		[this](const nlohmann::json&) -> nlohmann::json {
			return m_RuntimeInfoResolver ? m_RuntimeInfoResolver() : nlohmann::json{};
		});

	m_Registry.Register("debugbridge.get_snapshot", "runtime_infoにsnapshotフラグを付けたもの",
		[this](const nlohmann::json&) -> nlohmann::json {
			nlohmann::json payload = m_RuntimeInfoResolver ? m_RuntimeInfoResolver() : nlohmann::json{};
			payload["snapshot"] = true;
			return payload;
		});
}

// 受信した1行JSONを解析して要求キューへ積む(不正入力は握りつぶしゲームを落とさない).
void DebugBridgeServer::EnqueueParsedLine(const std::string& Line)
{
	std::string request_id{};
	try
	{
		nlohmann::json parsed = nlohmann::json::parse(Line, nullptr, /*allow_exceptions=*/false);
		if (parsed.is_discarded() || !parsed.is_object()) { return; }
		if (!parsed.contains("type") || !parsed["type"].is_string() || parsed["type"] != "request") { return; } // ClientはRequestのみ送る.
		request_id = parsed.contains("id") && parsed["id"].is_string() ? parsed["id"].get<std::string>() : "";

		// 整数型と対応版を確かめてから受理する.
		if (!parsed.contains("protocolVersion") || !parsed["protocolVersion"].is_number_integer() ||
			parsed["protocolVersion"] != 1)
		{
			// メジャー不一致: E_PROTOCOL_VERSION応答後に強制切断する(docs §4.2).
			nlohmann::json response = {
				{ "protocolVersion", 1 },
				{ "type", "response" },
				{ "id", request_id },
				{ "ok", false },
				{ "error", { { "code", "E_PROTOCOL_VERSION" }, { "message", "unsupported major version" } } },
			};
			std::lock_guard<std::mutex> lock(m_Mutex);
			m_ResponseQueue.push_back(response.dump() + "\n");
			m_ForceDisconnect = true;
			return;
		}

		PendingRequest request{};
		request.Id      = request_id;
		request.Command = parsed.contains("command") && parsed["command"].is_string() ? parsed["command"].get<std::string>() : "";
		if (parsed.contains("payload") && parsed["payload"].is_object()) { request.Payload = parsed["payload"]; }

		std::lock_guard<std::mutex> lock(m_Mutex);
		std::cerr << "[DBG] enqueue id=" << request.Id << " cmd=" << request.Command << std::endl;
		m_RequestQueue.push_back(std::move(request));
	}
	catch (...)
	{
		// 解析例外は要求の入口で止める.
		m_ForceDisconnect = true;
		try
		{
			const nlohmann::json response = {
				{ "protocolVersion", 1 }, { "type", "response" }, { "id", request_id }, { "ok", false },
				{ "error", { { "code", "E_INTERNAL" }, { "message", "unexpected exception in request parser" } } }
			};
			std::lock_guard<std::mutex> lock(m_Mutex);
			m_ResponseQueue.push_back(response.dump() + "\n");
		}
		catch (...)
		{
			// 応答を確保できなければ切断だけ行う.
		}
	}
}

// 通信スレ本体: 接続待ち→行読み取り/応答送信→切断→再接続待ちを繰り返す.
// NOTE: ゲーム状態には一切触れず、キューの受け渡しのみを行う(スレッド境界).
void DebugBridgeServer::ThreadMain(std::wstring PipeName)
{
	HANDLE pipe{ CreateNamedPipeW(
		PipeName.c_str(),
		PIPE_ACCESS_DUPLEX | FILE_FLAG_OVERLAPPED,
		PIPE_TYPE_BYTE | PIPE_READMODE_BYTE | PIPE_WAIT,
		1,     // 同時接続は1クライアント(v1. 待ち受け中の2番目は接続できない).
		4096, 4096,
		0, nullptr) };

	if (pipe == INVALID_HANDLE_VALUE)
	{
		m_Running = false; // 作成失敗(既に起動済み等). ゲームには影響させず終了.
		return;
	}

	const HANDLE connect_event{ CreateEventW(nullptr, TRUE, FALSE, nullptr) };
	if (!connect_event)
	{
		CloseHandle(pipe);
		m_Running = false;
		return;
	}

	while (!m_Shutdown)
	{
		OVERLAPPED connect_overlapped{};
		connect_overlapped.hEvent = connect_event;
		ResetEvent(connect_event);
		if (!ConnectNamedPipe(pipe, &connect_overlapped))
		{
			const DWORD error{ GetLastError() };
			if (error == ERROR_IO_PENDING)
			{
				DWORD wait_result{ WAIT_TIMEOUT };
				while (!m_Shutdown && wait_result == WAIT_TIMEOUT)
				{
					wait_result = WaitForSingleObject(connect_event, 100);
				}

				DWORD bytes{};
				if (m_Shutdown || wait_result != WAIT_OBJECT_0)
				{
					// キャンセル要求の後も、接続処理が完了するまでOVERLAPPEDを保持する.
					CancelIoEx(pipe, &connect_overlapped);
					GetOverlappedResult(pipe, &connect_overlapped, &bytes, TRUE);
					break;
				}
				if (!GetOverlappedResult(pipe, &connect_overlapped, &bytes, FALSE)) { continue; }
			}
			else if (error != ERROR_PIPE_CONNECTED)
			{
				Sleep(50);
				continue;
			}
			// 接続待ちより先にClientが繋がった場合も処理へ進む.
		}

		if (m_Shutdown) { break; }

		// 行単位で要求を受け取り、応答を返す.
		std::string buffer{};
		char chunk[1024]{};
		DWORD read_bytes{ 0 };
		bool disconnected{ false };

		while (!m_Shutdown && !disconnected)
		{
			try
			{
				DWORD available{ 0 };
				if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr))
				{
					disconnected = true; // Client切断.
					break;
				}

				// 応答の送信(入力の有無に関係なく毎回フラッシュする).
				for (;;)
				{
					std::string line_to_send{};
					{
						std::lock_guard<std::mutex> lock(m_Mutex);
						if (m_ResponseQueue.empty()) { break; }
						line_to_send.swap(m_ResponseQueue.front());
						m_ResponseQueue.pop_front();
					}
					DWORD written{ 0 };
					if (!WriteFile(pipe, line_to_send.data(), static_cast<DWORD>(line_to_send.size()), &written, nullptr))
					{
						disconnected = true;
						break;
					}
				}
				if (disconnected || m_ForceDisconnect.load()) { break; }

				if (available == 0) { Sleep(5); continue; } // 入力無し. 少し待って再ポーリング.

				if (!ReadFile(pipe, chunk, sizeof(chunk), &read_bytes, nullptr) || read_bytes == 0)
				{
					disconnected = true;
					break;
				}
				buffer.append(chunk, read_bytes);

				size_t newline_pos{ 0 };
				while ((newline_pos = buffer.find('\n')) != std::string::npos)
				{
					std::string line{ buffer.substr(0, newline_pos) };
					buffer.erase(0, newline_pos + 1);
					if (!line.empty()) { EnqueueParsedLine(line); }
					// エラー応答を送ってから切断する.
					if (m_ForceDisconnect.load()) { break; }
				}
			}
			catch (...)
			{
				// 受信処理の例外では接続を閉じる.
				disconnected = true;
			}
		}

		FlushFileBuffers(pipe);
		DisconnectNamedPipe(pipe); // 切断→次のClientの再接続待ちへ戻る.
		m_ForceDisconnect = false;
	}

	CloseHandle(connect_event);
	CloseHandle(pipe);
	m_Running = false;
}

#endif // _DEBUG
