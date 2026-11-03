#pragma once

#if _DEBUG

#include <atomic>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

#include "DebugBridgeRegistry.h"
#include "json/json.hpp"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026-08-23.
* @brief     : デバッグ用Named Pipeサーバー.
**********************************************************************************/

class DebugBridgeServer final
{
public:
	// ランタイム情報の取得処理.
	using RuntimeInfoResolver = std::function<nlohmann::json()>;

public:
	DebugBridgeServer();
	~DebugBridgeServer();

	DebugBridgeServer(const DebugBridgeServer&)            = delete;
	DebugBridgeServer& operator=(const DebugBridgeServer&) = delete;

	// サーバーを起動する(通信スレッド生成+パイプ待ち受け開始).
	bool Start(const std::wstring& PipeName);
	// サーバーを停止する(スレッド終了+パイプ破棄. 二重呼び出し安全).
	void Stop();
	// 受信済み要求を実行し応答を積む(毎フレーム、メインスレッドから呼ぶ).
	void Pump();
	/**********************************************************
	* @brief     : 固定ステップの応答を完了する.
	* @param[in] : Payload 結果データ.
	* @param[in] : Success 成功したか.
	**********************************************************/
	void CompleteFixedStep(const nlohmann::json& Payload, bool Success);

	// 起動状態の取得.
	bool IsRunning() const noexcept { return m_Running; }

	// ランタイム情報の取得処理を設定する. 実行はメインスレッドで行う.
	void SetRuntimeInfoResolver(RuntimeInfoResolver Resolver) { m_RuntimeInfoResolver = std::move(Resolver); }

	// 固定ステップの応答待ち状態の取得.
	bool HasDeferredFixedStep() const noexcept { return !m_DeferredFixedStepId.empty(); }

	// コマンド/クエリの明示登録窓口(後続Editorはここへ登録する).
	DebugBridgeRegistry& GetRegistry() noexcept { return m_Registry; }

private:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026-08-23.
	* @brief     : 通信スレッドから受け取った要求.
	**********************************************************************************/
	struct PendingRequest
	{
		std::string    Id;      // 要求ID.
		std::string    Command; // コマンド名.
		nlohmann::json Payload; // 要求データ.
	};

private:
	// 既定のコマンドを登録する.
	void RegisterDefaultCommands();
	// 1行の受信JSONを解析して要求キューへ積む(不正入力は握りつぶす).
	void EnqueueParsedLine(const std::string& Line);
	// 通信スレ本体(接続待ち→読み書きループ→切断→再接続待ち).
	void ThreadMain(std::wstring PipeName);

private:
	std::thread        m_Thread;          // 通信スレッド.
	std::atomic<bool>  m_Shutdown;        // 終了要求.
	std::atomic<bool>  m_Running;         // 起動状態.
	std::atomic<bool>  m_ForceDisconnect; // プロトコル違反時の強制切断要求.
	bool               m_DefaultCommandsRegistered; // 既定コマンドの登録済み状態.

	std::mutex m_Mutex; // 要求・応答キューのロック.
	std::deque<PendingRequest> m_RequestQueue; // 通信スレッド→メインスレッド.
	std::deque<std::string>    m_ResponseQueue; // メインスレッド→通信スレッド(送信待ち行).
	std::string m_DeferredFixedStepId; // 応答待ちの固定ステップ要求ID.
	RuntimeInfoResolver m_RuntimeInfoResolver; // ランタイム情報の取得処理.
	DebugBridgeRegistry m_Registry; // 登録済みコマンド/クエリ.
};

#endif // _DEBUG
