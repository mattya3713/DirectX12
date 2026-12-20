#pragma once

#include <memory>

#include "00_Game/00_Scene/00_Base/SceneBase.h"

#if _DEBUG
#include "00_Game/00_Scene/10_Main/BattleRuntime.h"

class CutSceneEditor;
class LevelEditor;
class CombatTuningEditor;
class ParticleSystemEditor;
class SoundEventEditor;
class DirectX12;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/23.
* @brief     : 開発用シーン.
*            : 既存のエディター、Game View/Scene View、開発カメラ、デバッグ入力、試遊の開始・終了を扱う.
**********************************************************************************/
class DevelopMain final : public SceneBase
{
public:
	// レイアウトプリセット切替(Layoutメニュー用. 表示/非表示の一括切替のみでドック配置は変えない).
	enum class LayoutPreset
	{
		Default, // 全パネル表示(既定のフル編集画面).
		Game,    // Game Viewのみ(プレイテスト用).
	};

public:
	DevelopMain();
	~DevelopMain() override;

	void Initialize() override;
	void Create() override;
	void Update() override;
	void LateUpdate() override;
	void Draw() override;

	// 現在の調整値・レベル設定で戦闘を初期状態から試遊開始する.
	void StartPlaytest();

	// 戦闘中の一時状態をリセットして編集モードへ戻る.
	void ReturnToEditMode();

	// 試遊中か.
	bool IsPlaytesting() const noexcept { return m_IsPlaytesting; }

private:
	// 編集中の調整値を保持したまま戦闘ランタイムを初期状態へ再構築する.
	void RebuildBattleSession(bool LoadCombatTuningFromDisk);

	// LevelEditor上の作業中配置データを現在の戦闘ランタイムへ反映する.
	void ApplyWorkingLevelToRuntime();

	// Playerの移動設定を退避・復元する.
	void CaptureWorkingLocomotion();
	void ApplyWorkingLocomotion();

	void UpdateDebugInput();
	void UpdateDebugCameraToggle();
	void UpdateDebugWorld(bool IsPaused);
	void UpdateDebugTools();
	void ApplyLayoutPreset(LayoutPreset Preset);

private:
	std::unique_ptr<BattleRuntime>        m_upBattleRuntime;
	std::unique_ptr<CutSceneEditor>       m_upCutSceneEditor;
	std::unique_ptr<SoundEventEditor>     m_upSoundEventEditor;
	std::unique_ptr<ParticleSystemEditor> m_upParticleEditor;
	std::unique_ptr<LevelEditor>          m_upLevelEditor;
	std::unique_ptr<CombatTuningEditor>   m_upCombatTuningEditor;

	bool         m_IsPlaytesting;
	bool         m_IsLocomotionOpen;
	bool         m_IsColliderDebugVisible;
	bool         m_IsRenderingDemosVisible;
	LayoutPreset m_LayoutPreset;

	bool  m_HasWorkingLocomotion;
	float m_WorkingRunMoveSpeed;
	bool  m_WorkingRunAutoAnimSpeed;
	float m_WorkingRunManualAnimSpeed;
	bool  m_WorkingFootIKDebugEnabled;
};
#endif
