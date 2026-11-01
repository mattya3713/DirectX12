#pragma once

#include <memory>

class SceneBase;
#if _DEBUG
class GameplayReplayScene;
#endif

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : シーンを1つだけ所有し、切り替え・更新・描画を管理するシーンマネージャー.
*            : フェード/当たり判定連携はこのプロジェクトにまだ無いため未対応(導入時に追加).
* @pattern   : State(SceneBaseが状態、SceneManagerが状態を切り替えるコンテキスト).
**********************************************************************************/

class SceneManager final
{
public:
	// シーン一覧.
	enum class eList
	{
		MainScene,	// 通常のメインシーン.

#if _DEBUG
		AnimationTuning,	// アニメーション調整用シーン(デバッグ専用).
		MotionCompare,	// 移動アニメーション比較用シーン.
		AnimationSequence,
#endif // _DEBUG.

		Title,
		MAX,
	};

public:
	SceneManager();
	~SceneManager();	// unique_ptr<SceneBase>がここでSceneBaseの完全な型を要求するため.cpp側で定義する.

	SceneManager(const SceneManager&)            = delete;
	SceneManager& operator=(const SceneManager&) = delete;

	// 最初のシーンを読み込む(即時).
	void LoadData(eList InitialScene);

	// シーンの切り替えを予約する. 実際の切り替えは次のUpdate()の先頭で行う
	// (シーン自身のUpdate()実行中に呼ばれても、自分自身を即座に破棄しないようにするため).
	void LoadScene(eList Scene);

	// 敗北後の再挑戦を一度だけ予約する.
	void RetryMainScene();
	int GetContinueCount() const noexcept { return m_ContinueCount; }
	bool IsTitleActive() const noexcept;

	// 毎フレーム更新(シーンのUpdate→LateUpdateの順で呼ぶ).
	void Update();
	// 描画.
	void Draw();
	void DrawTitleOverlay();

#if _DEBUG
	// 現在アニメーション調整シーンが有効かを返す.
	bool IsAnimationTuningActive() const noexcept { return m_CurrentSceneID == eList::AnimationTuning || m_CurrentSceneID == eList::MotionCompare || m_CurrentSceneID == eList::AnimationSequence; }
	GameplayReplayScene* GetDebugFixedReplay() const noexcept;
	bool& ScenePanelOpenRef() noexcept { return m_IsScenePanelOpen; } // Scene切替パネル表示切替.
#endif // _DEBUG.

private:
	// シーンを生成する.
	void MakeScene(eList Scene);

private:
	std::unique_ptr<SceneBase> m_upScene;				// 現在のシーン.
	eList                      m_NextSceneID = eList::MAX;	// 予約中の切り替え先(MAXなら無し).
	int m_ContinueCount = 0;

#if _DEBUG
	eList m_CurrentSceneID = eList::MAX;	// デバッグ表示用.
	bool m_IsScenePanelOpen = false; // Scene切替パネル表示切替(MainSceneのWindowメニュー連動).
#endif // _DEBUG.
};
