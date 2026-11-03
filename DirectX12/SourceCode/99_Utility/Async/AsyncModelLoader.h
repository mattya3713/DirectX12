#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>

class AsyncModelRequest;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : モデルのCPU読み込みをワーカーで実行する.
* @pattern   : Producer-Consumer.
**********************************************************************************/
class AsyncModelLoader final
{
public:
	AsyncModelLoader();
	~AsyncModelLoader() noexcept;

	AsyncModelLoader(const AsyncModelLoader&)            = delete;
	AsyncModelLoader& operator=(const AsyncModelLoader&) = delete;

	// 読み込みワーカーを開始.
	bool Initialize();

	// 残りの要求を処理してからワーカーを終了.
	void Shutdown();

	// 同じ正規化パスの読み込み要求を共有.
	std::shared_ptr<AsyncModelRequest> Request(const std::filesystem::path& Path);

private:
	// キューから取り出してCPUデータを準備.
	void WorkerLoop();

private:
	std::thread				m_Worker;		// 読み込みワーカー.
	std::mutex				m_QueueMutex;	// キューと要求表の排他制御.
	std::condition_variable m_QueueCv;		// 要求追加・終了の通知.

	std::deque<std::shared_ptr<AsyncModelRequest>> m_JobQueue; // 処理待ちの要求.

	std::unordered_map<std::string, std::weak_ptr<AsyncModelRequest>> m_RequestMap; // 重複要求の共有先.

	std::atomic<bool> m_IsShutdown; // 終了要求済みか.
};
