#pragma once

#include "00_Game/00_Scene/00_Base/SceneBase.h"
#include "00_Game/00_Scene/10_Main/BattleRuntime.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : 通常プレイ用のメイン戦闘シーン.
*            : ボス戦、ゲーム用HUD、勝敗確定、再挑戦・タイトル復帰、タイトル演出の引き継ぎを扱う.
**********************************************************************************/
class MainScene final : public SceneBase
{
public:
	MainScene();
	~MainScene() override;

	void Initialize() override;
	void Create() override;
	void Update() override;
	void LateUpdate() override;
	void Draw() override;

	// タイトル背景演出を開始する.
	void BeginTitlePresentation();

	/**********************************************************
	* @brief     : タイトル背景演出を更新する.
	* @param[in] : ConfirmMs    START確定後の経過時間(ミリ秒).
	* @param[in] : IsConfirming START確定演出中か.
	* @param[in] : IsHitStop    ヒットストップ中か.
	**********************************************************/
	void UpdateTitlePresentation(float ConfirmMs, bool IsConfirming, bool IsHitStop = false);

	// タイトル背景演出を終了して本戦へ引き継ぐ.
	void EndTitlePresentation();

	// 主人公とボスのモデルが両方とも描画できるか.
	bool AreBattleModelsReady() const noexcept;

#if _DEBUG
	// 撃破シーケンスのデバッグ用強制発動(QAプローブの演出確認用).
	void DebugStartFinisherSequence();
	void SetColliderDebugVisible(bool Visible) noexcept { m_BattleRuntime.SetColliderDebugVisible(Visible); }
	bool IsColliderDebugVisible() const noexcept { return m_BattleRuntime.IsColliderDebugVisible(); }
	void SetUseGameViewAspect(bool Enable) noexcept { m_UseGameViewAspect = Enable; }
#endif

	// 撃破演出の完了を通知する.
	void NotifyFinisherCutsceneFinished();

	// 撃破演出の進行状況(読み取り専用. QAプローブの確認用).
	bool IsFinisherPlaying() const noexcept { return m_BattleRuntime.IsFinisherPlaying(); }
	bool IsFinisherCompleted() const noexcept { return m_BattleRuntime.IsFinisherCompleted(); }
	bool IsVictoryResultVisible() const noexcept { return m_BattleRuntime.IsVictoryResultVisible(); }
	bool IsFinisherAnimationFallback() const noexcept { return m_BattleRuntime.IsFinisherAnimationFallback(); }
	bool IsBuiltinFinisher() const noexcept { return m_BattleRuntime.IsBuiltinFinisher(); }
	int  GetFinisherBossReactionStage() const noexcept { return m_BattleRuntime.GetFinisherBossReactionStage(); }

private:
	BattleRuntime m_BattleRuntime;
#if _DEBUG
	bool m_UseGameViewAspect;
#endif
};
