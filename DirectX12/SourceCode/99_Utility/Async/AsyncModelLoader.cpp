#include "stdafx.h"
#include "AsyncModelLoader.h"

#include <stdexcept>
#include <string>
#include <utility>

#include "AsyncModelRequest.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MmdlResource.h"

namespace {
	// Debugの比較用. 通常は先読みを使う.
	bool IsTexturePredecodeEnabled()
	{
#if _DEBUG
		char value[8]{};
		const DWORD length = GetEnvironmentVariableA("SENZAN_MODEL_TEXTURE_PREDECODE", value, sizeof(value));
		if (length == 0) { return true; }
		if (length >= sizeof(value)) { throw std::runtime_error(std::string("SENZAN_MODEL_TEXTURE_PREDECODEの値が長すぎます")); }
		if (length == 1 && value[0] == '1') { return true; }
		if (length == 1 && value[0] == '0') { return false; }
		throw std::runtime_error(std::string("SENZAN_MODEL_TEXTURE_PREDECODEの値が不正です: ") + value);
#else
		return true;
#endif
	}
}

// 初期化.
AsyncModelLoader::AsyncModelLoader()
	: m_Worker		{ }
	, m_QueueMutex	{ }
	, m_QueueCv		{ }
	, m_JobQueue		{ }
	, m_RequestMap	{ }
	, m_IsShutdown	{ false }
{
}

// ワーカーの終了待ち.
AsyncModelLoader::~AsyncModelLoader() noexcept
{
	Shutdown();
}

// ワーカーの開始.
bool AsyncModelLoader::Initialize()
{
	if (m_Worker.joinable()) { return true; }

	m_IsShutdown.store(false);
	m_Worker = std::thread([this]() { WorkerLoop(); });
	return true;
}

// 待機中の要求を処理してから終了.
void AsyncModelLoader::Shutdown()
{
	if (!m_Worker.joinable()) { return; }

	{
		// 待機条件と同じロックで終了を通知する.
		std::lock_guard<std::mutex> lock(m_QueueMutex);
		m_IsShutdown.store(true);
	}
	m_QueueCv.notify_all();
	m_Worker.join();
}

// 読み込み要求の共有とキュー登録.
std::shared_ptr<AsyncModelRequest> AsyncModelLoader::Request(const std::filesystem::path& Path)
{
	const std::string key = Path.lexically_normal().generic_string();

	std::shared_ptr<AsyncModelRequest> request{};
	bool enqueue = false;

	{
		std::lock_guard<std::mutex> lock(m_QueueMutex);

		// 期限切れエントリを掃除しつつ同一パスの要求を検索.
		for (auto it = m_RequestMap.begin(); it != m_RequestMap.end(); )
		{
			if (it->second.expired()) { it = m_RequestMap.erase(it); continue; }
			++it;
		}

		const auto map_it = m_RequestMap.find(key);
		if (map_it != m_RequestMap.end())
		{
			request = map_it->second.lock();
			if (!request)
			{
				// 掃除後に破棄された共有先は作り直す.
				m_RequestMap.erase(map_it);
			}
		}

		if (!request)
		{
			request = std::make_shared<AsyncModelRequest>();
			request->m_FilePath = Path; // ワーカーが読むパスはキュー登録前に設定する.
			m_RequestMap[key] = request;
		}

		// 登録判定とキュー追加を同じロック内で行い、二重登録と登録漏れを防ぐ.
		if (request->GetState() == eModelLoadState::Loading && !request->IsQueued())
		{
			m_JobQueue.push_back(request); // 失敗時はフラグを立てないので再要求できる.
			request->SetQueued();
			enqueue = true;
		}
	}

	if (enqueue) { m_QueueCv.notify_one(); }

	return request;
}

// CPU読み込みを順に処理.
void AsyncModelLoader::WorkerLoop()
{
	while (true)
	{
		std::shared_ptr<AsyncModelRequest> job{};

		// 要求が来るまで待ち、終了時も残りを処理する.
		{
			std::unique_lock<std::mutex> lock(m_QueueMutex);
			m_QueueCv.wait(lock, [this]() { return m_IsShutdown.load() || !m_JobQueue.empty(); });

			if (m_IsShutdown.load() && m_JobQueue.empty()) { return; }

			job = std::move(m_JobQueue.front());
			m_JobQueue.pop_front();
		}

		try
		{
			// CPUデータと画像を準備してから公開する.
			auto resource = std::make_shared<MmdlResource>(job->GetPath());
			resource->LoadFromFiles(); // CPUパースのみ(GPUリソース生成はメインスレッドで行う).
			if (IsTexturePredecodeEnabled()) { resource->PrepareTextures(); }
			job->Complete(std::move(resource));
		}
		catch (const std::exception& e)
		{
			job->Fail(e.what());
		}
		catch (...)
		{
			job->Fail("unknown error");
		}
	}
}
