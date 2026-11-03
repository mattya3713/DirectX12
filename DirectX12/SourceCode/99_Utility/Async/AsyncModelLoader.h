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

#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MmdlResource.h"
#include "AsyncModelRequest.h"

/**********************************************************************************
* @author    : Coder 青龍(せいりゅう).
* @date      : 2026/08/23.
* @brief     : モデルCPUパースをワーカースレッドで実行する非同期ローダー.
*            : スレッド境界: ワーカー=ファイル読込+CPUパース(LoadFromFiles) /
*            : メインスレッド=GPUリソース生成(CreateResources)と描画への接続.
*            : 同一パスの要求は同一リクエストへ収束(重複ロードなし).
**********************************************************************************/
class AsyncModelLoader final
{
public:
	AsyncModelLoader() = default;
	~AsyncModelLoader() { Shutdown(); }

	AsyncModelLoader(const AsyncModelLoader&)            = delete;
	AsyncModelLoader& operator=(const AsyncModelLoader&) = delete;

	// ワーカースレッドを起動する(MainScene::Createで呼ぶ).
	bool Initialize();

	// ワーカーを停止し、残りのジョブを処理してから終了する.
	void Shutdown();

	// モデルロードを要求する(同一正規化パスは同一リクエストを返す).
	std::shared_ptr<AsyncModelRequest> Request(const std::filesystem::path& Path);

private:
	void WorkerLoop();

	std::thread                                                    m_Worker;
	std::mutex                                                     m_QueueMutex;
	std::condition_variable                                        m_QueueCv;
	std::deque<std::shared_ptr<AsyncModelRequest>>                 m_JobQueue;
	std::unordered_map<std::string, std::weak_ptr<AsyncModelRequest>> m_RequestMap; // 重複要求排除用.
	std::atomic<bool>                                              m_Shutdown{ false };
};
