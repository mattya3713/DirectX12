#pragma once

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <utility>

class MmdlResource;

// モデルの読み込み状態.
enum class eModelLoadState : uint8_t
{
	Loading   = 0, // CPU読み込みの待機・処理中.
	CpuParsed = 1, // CPUデータ準備済み.
	Failed    = 2, // 読み込み失敗.
	Ready     = 3, // GPU生成・接続済み.
	_MAX      = 4, // 状態数.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : モデルの読み込み状態と共有リソースを保持する.
**********************************************************************************/
class AsyncModelRequest final
{
	friend class AsyncModelLoader;

public:
	AsyncModelRequest() noexcept
		: m_FilePath		{ }
		, m_spResource		{ }
		, m_Error			{ }
		, m_State			{ eModelLoadState::Loading }
		, m_IsQueued		{ false }
		, m_IsFailureLogged	{ false }
		, m_Mutex			{ }
	{
	}

	AsyncModelRequest(const AsyncModelRequest&) = delete;
	AsyncModelRequest& operator=(const AsyncModelRequest&) = delete;

	// メインスレッドでGPU生成・接続を終えたらReadyへ進める.
	void MarkGpuAttached()
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		if (m_State == eModelLoadState::CpuParsed) { m_State = eModelLoadState::Ready; }
	}

	// パスの設定.
	const std::filesystem::path& GetPath() const noexcept { return m_FilePath; }

	// 読み込み状態の設定.
	eModelLoadState GetState() const
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		return m_State;
	}

	// 共有リソースの設定.
	std::shared_ptr<MmdlResource> GetResource() const
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		return m_spResource;
	}

	// エラーの設定.
	std::string GetError() const
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		return m_Error;
	}

	// キュー登録済みフラグの設定.
	bool IsQueued() const noexcept { return m_IsQueued.load(); }
	void SetQueued() noexcept { m_IsQueued.store(true); }

	// 失敗ログ出力済みフラグの設定.
	bool IsFailureLogged() const noexcept { return m_IsFailureLogged.load(); }
	void SetFailureLogged() noexcept { m_IsFailureLogged.store(true); }

private:
	// ワーカーで作成したCPUデータを公開.
	void Complete(std::shared_ptr<MmdlResource> Resource)
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		m_spResource = std::move(Resource);
		m_State      = eModelLoadState::CpuParsed;
	}

	// 失敗理由を公開. メッセージを確保できなくても失敗状態にする.
	void Fail(const char* Message)
	{
		std::lock_guard<std::mutex> lock(m_Mutex);
		try
		{
			m_Error = Message;
		}
		catch (const std::bad_alloc&)
		{
			// 文字列保存に失敗しても状態のみはFailedへ進める.
			m_Error.clear();
		}
		m_State = eModelLoadState::Failed;
	}

private:
	std::filesystem::path m_FilePath; // キュー登録前に設定するパス.

	std::shared_ptr<MmdlResource> m_spResource; // CPUパース済みの共有リソース.

	std::string		m_Error; // 失敗理由.
	eModelLoadState	m_State; // 読み込み状態.

	std::atomic<bool> m_IsQueued;			// キュー登録済みか.
	std::atomic<bool> m_IsFailureLogged;	// 失敗ログ出力済みか.
	mutable std::mutex m_Mutex;			// 状態・リソース・エラーの排他制御.
};
