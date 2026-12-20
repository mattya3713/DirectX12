#pragma once

#include <cstdint>
#include <memory>

class SceneBase;
#if _DEBUG
class GameplayReplayScene;
#endif

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : シーンの所有・切り替え予約・更新・描画を管理する.
* @pattern   : State.
**********************************************************************************/
class SceneManager final
{
public:
	// シーン一覧.
	enum class eList : uint8_t
	{
		MainScene = 0, // 通常戦闘.
#if _DEBUG
		DevelopMain,       // 開発シーン.
		AnimationTuning,   // アニメーション調整.
		MotionCompare,     // 移動モーションの比較.
		AnimationSequence, // モーションの順次再生.
		HrcDemo,           // 2D照明の比較.
#endif
		Title, // タイトル.
		_MAX
	};

public:
	SceneManager() noexcept;
	~SceneManager() noexcept;

	SceneManager(const SceneManager&)            = delete;
	SceneManager& operator=(const SceneManager&) = delete;

	// 最初のシーンを即時に読み込む.
	void LoadData(eList InitialScene);

	// 次のUpdate先頭で切り替えるシーンを予約. 更新中のシーンは破棄しない.
	void LoadScene(eList Scene) noexcept;

	// 敗北後の再挑戦を一度だけ予約.
	void RetryMainScene() noexcept;

	void Update();
	void Draw();

	// タイトルの最前面UIを描画.
	void DrawTitleOverlay();

	// コンテニュー回数の設定.
	int GetContinueCount() const noexcept { return m_ContinueCount; }

	// タイトル表示中か.
	bool IsTitleActive() const noexcept;

#if _DEBUG
	// アニメーション調整シーンが有効か.
	bool IsAnimationTuningActive() const noexcept { return m_CurrentSceneID == eList::AnimationTuning || m_CurrentSceneID == eList::MotionCompare || m_CurrentSceneID == eList::AnimationSequence; }

	// 開発シーン(DevelopMain)が有効か.
	bool IsDevelopMainActive() const noexcept { return m_CurrentSceneID == eList::DevelopMain; }

	// 開発・検証用UI(ドッキングホスト・コンソール・Profiler・シーン切替)を表示するシーンか.
	bool IsDevelopmentSceneActive() const noexcept
	{
		return m_CurrentSceneID == eList::DevelopMain || IsAnimationTuningActive();
	}

	// 固定リプレイの設定. 非所有.
	GameplayReplayScene* GetDebugFixedReplay() const noexcept;

	// シーン切り替えパネルの表示状態の設定.
	bool& ScenePanelOpenRef() noexcept { return m_IsScenePanelOpen; }
#endif

private:
	// シーンを生成.
	void MakeScene(eList Scene);

#if _DEBUG
	// 起動引数に--devが含まれるか確認.
	static bool HasDevelopmentLaunchArg() noexcept;

	// 検証用の初期シーンを選択.
	static eList SelectDebugInitialScene(eList InitialScene);

	// Player検証用のシーンへ差し替える.
	void LoadDebugPlayerProbe();

	// シーン切り替えパネルを描画.
	void DrawDebugScenePanel();
#endif

private:
	std::unique_ptr<SceneBase> m_upScene; // 現在のシーン(所有).

	eList m_NextSceneID;   // 予約したシーン. _MAXなら予約なし.
	int   m_ContinueCount; // コンテニュー回数.

#if _DEBUG
	eList m_CurrentSceneID;   // デバッグ表示用のシーンID.
	bool  m_IsScenePanelOpen; // 切り替えパネルを表示するか.
#endif
};
