/**********************************************************************************
* @file      : BattleRuntime.h.
* @brief     : 通常戦闘と開発シーンの試遊で共用する戦闘ランタイム.
**********************************************************************************/
#pragma once

#include <filesystem>
#include <memory>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "00_Game/00_Scene/Level/LevelData.h"
#include "00_Game/40_Collision/00_Box/BoxCollider.h"
#include "99_Utility/Transform/Transform.h"

class MmdlRenderer;
class MstcRenderer;
class MstcActor;
class DirectionLight;
class SpriteRenderer;
class TextRenderer;
class Player;
class Boss;
class Enemy;
class EnemyDefinitionCatalog;
class PooledEnemyFactory;
class ThirdPersonCamera;
class LockOnCamera;
class DebugCamera;
class CameraBase;
class DirectX12;
class CutScenePlayer;
class ParticleSystem;
class UILayoutRuntime;
class ScreenText;
class AsyncModelLoader;
class AsyncModelRequest;
class PrimitiveMeshRenderer;
class AstralStageRenderer;
class SoundEventEditor;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : 通常戦闘シーンと開発シーンの試遊で共有する戦闘の生成・更新・描画基盤.
**********************************************************************************/
class BattleRuntime final
{
public:
	// 撃破演出の進行状態.
	enum class FinisherPhase
	{
		None,      // 通常戦闘中.
		Playing,   // 撃破成立〜演出再生中(Combat/AI停止. CutScenePlayerへ制御移譲).
		Completed, // 演出完了通知済み(ゲーム状態を次へ進めた状態).
	};

public:
	BattleRuntime();
	~BattleRuntime();

	BattleRuntime(const BattleRuntime&)            = delete;
	BattleRuntime& operator=(const BattleRuntime&) = delete;

	// 状態を初期化する.
	void Initialize();

	// 戦闘ワールド・キャラクター・UI・エフェクトを生成する.
	void Create(bool LoadCombatTuningFromDisk = true);

	// タイトル背景演出を開始する.
	void BeginTitlePresentation();

	/**********************************************************
	* @brief     : タイトル背景演出を更新する.
	* @param[in] : ConfirmMs    START確定後の経過時間(ミリ秒).
	* @param[in] : IsConfirming START確定演出中か.
	* @param[in] : IsHitStop    ヒットストップ中か.
	**********************************************************/
	void UpdateTitlePresentation(float ConfirmMs, bool IsConfirming, bool IsHitStop = false);

	// タイトル背景演出を終了して通常戦闘へ引き継ぐ.
	void EndTitlePresentation();

	// 主人公とボスのモデルが両方とも描画できるか.
	bool AreBattleModelsReady() const noexcept;

	// 非同期ロードが完了したモデルをGPUへ接続する.
	void AttachReadyModels();

	/**********************************************************
	* @brief     : シーンカメラを更新してDirectX12へ設定する.
	* @param[in] : pDx12             DirectX12デバイス.
	* @param[in] : UseGameViewAspect GameViewのサイズからアスペクト比を決めるか.
	**********************************************************/
	void UpdateSceneCamera(DirectX12* pDx12, bool UseGameViewAspect);

	/**********************************************************
	* @brief     : 平行光源を更新してDirectX12へ設定する.
	* @param[in] : pDx12          DirectX12デバイス.
	* @param[in] : DrawDebugPanel デバッグパネルを描画するか.
	**********************************************************/
	void UpdateSceneLight(DirectX12* pDx12, bool DrawDebugPanel);

	/**********************************************************
	* @brief     : 勝敗の確定と結果画面からの遷移を処理する.
	* @param[in] : pDx12                DirectX12デバイス.
	* @param[in] : AllowSceneTransition タイトル復帰・再挑戦のシーン遷移を行うか.
	* @return    : シーン遷移を予約した場合はtrue.
	**********************************************************/
	bool UpdateBattleResult(DirectX12* pDx12, bool AllowSceneTransition);

	/**********************************************************
	* @brief     : 戦闘中のキャラクター・敵・撃破判定・エフェクト・HUDを1フレーム進める.
	* @param[in] : pDx12    DirectX12デバイス.
	* @param[in] : IsPaused 一時停止中か.
	**********************************************************/
	void UpdateCombatFrame(DirectX12* pDx12, bool IsPaused);

	// 編集モード中(戦闘開始前)のステージ・モデル・プレビュー演出を更新する.
	void UpdateEditPreviewFrame();

	// カメラ追従の最終確定とシーン定数バッファ更新を行う.
	void LateUpdate();

	// シーンとHUDを描画する.
	void Draw(bool ShowResultOverlay = true);

	// レベルJSONファイルから静的オブジェクトとスポーン地点を再構築する.
	void LoadLevelFromJson(const std::filesystem::path& Path);

	/**********************************************************
	* @brief     : レベル記述データから静的オブジェクトとスポーン地点を再構築する.
	* @param[in] : Level      適用するレベルデータ.
	* @param[in] : SourcePath レベル種別判定用の元パス.
	**********************************************************/
	void ApplyLevelDesc(const LevelDesc& Level, const std::filesystem::path& SourcePath);

	// 撃破演出の完了を通知する.
	void NotifyFinisherCutsceneFinished();

	// 撃破演出の進行状況(読み取り専用. QAプローブの確認用).
	bool IsFinisherPlaying() const noexcept { return m_FinisherPhase == FinisherPhase::Playing; }
	bool IsFinisherCompleted() const noexcept { return m_FinisherPhase == FinisherPhase::Completed; }
	bool IsVictoryResultVisible() const noexcept
	{
		return m_IsGameOver && m_IsPlayerWinner && m_FinisherPhase != FinisherPhase::Playing;
	}
	bool IsFinisherAnimationFallback() const noexcept { return m_IsFinisherAnimationFallback; }
	bool IsBuiltinFinisher() const noexcept { return m_IsBuiltinFinisher; }
	int  GetFinisherBossReactionStage() const noexcept { return m_FinisherBossReactionStage; }

	bool IsGameOver() const noexcept { return m_IsGameOver; }
	bool IsPlayerWinner() const noexcept { return m_IsPlayerWinner; }
	bool IsRetrySceneQueued() const noexcept { return m_IsRetrySceneQueued; }
	bool IsTitleSceneQueued() const noexcept { return m_IsTitleSceneQueued; }

	Player*            GetPlayer() const noexcept { return m_upPlayer.get(); }
	Boss*              GetBoss() const noexcept { return m_upBoss.get(); }
	CutScenePlayer*    GetCutScenePlayer() const noexcept { return m_upCutScenePlayer.get(); }
	ParticleSystem*    GetParticleSystem() const noexcept { return m_upParticleSystem.get(); }
	ThirdPersonCamera* GetThirdPersonCamera() const noexcept { return m_pThirdPersonCamera; }
	LockOnCamera*      GetLockOnCamera() const noexcept { return m_pLockOnCamera; }
	DebugCamera*       GetDebugCamera() const noexcept { return m_pDebugCamera; }
	const std::filesystem::path& GetLevelPath() const noexcept { return m_LevelPath; }

#if _DEBUG
	// 撃破シーケンスのデバッグ用強制発動(演出確認用. 正式な発動経路はゲージMAX+ヒット).
	void DebugStartFinisherSequence();

	void SetColliderDebugVisible(bool Visible) noexcept { m_IsColliderDebugVisible = Visible; }
	bool IsColliderDebugVisible() const noexcept { return m_IsColliderDebugVisible; }
	bool& ColliderDebugVisibleRef() noexcept { return m_IsColliderDebugVisible; }

	void SetRenderingDemosVisible(bool Visible) noexcept { m_IsRenderingDemosVisible = Visible; }
	bool IsRenderingDemosVisible() const noexcept { return m_IsRenderingDemosVisible; }
	bool& RenderingDemosVisibleRef() noexcept { return m_IsRenderingDemosVisible; }
#endif

private:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/09/06.
	* @brief     : 配置された図形と当たり判定を保持する.
	**********************************************************************************/
	struct LevelPrimitiveInstance final
	{
		LevelPrimitiveInstance()
			: Desc         {}
			, ObjTransform {}
			, Collider     { nullptr }
		{
		}

		LevelPrimitiveInstance(const LevelPrimitiveInstance&)            = delete;
		LevelPrimitiveInstance& operator=(const LevelPrimitiveInstance&) = delete;
		LevelPrimitiveInstance(LevelPrimitiveInstance&&)                 = delete;
		LevelPrimitiveInstance& operator=(LevelPrimitiveInstance&&)      = delete;

		LevelPrimitiveDesc           Desc;         // 図形の設定.
		Transform                    ObjTransform; // 配置姿勢. Colliderが参照する.
		std::unique_ptr<BoxCollider> Collider;     // 当たり判定.
	};

private:
	void SpawnEnemiesFromLevel(const LevelDesc& Level);
	void UpdateStagePresentation();
	void UpdateCombatHud(bool IsPaused);
	void UpdateSceneEffects(bool IsPaused, bool WasFinisherPlaying);

	void DrawSceneContents(bool UseParallelRecording, bool ShowResultOverlay);
	void DrawSceneEffects(DirectX12& Dx12);
	void DrawPlayerDamageCue(DirectX12& Dx12);
	void DrawScreenText(DirectX12& Dx12);
	void DrawCombatHud(DirectX12& Dx12);
	void DrawComboHud(DirectX12& Dx12);
	void DrawResultOverlay(DirectX12& Dx12);
	int  GetDisplayComboCount() const noexcept;
	void RefreshComboPresentation();

	void TickFinisherSequence();
	void BeginFinisherSequence();
	bool TryPlayBuiltinFinisher();
	void UpdateBuiltinFinisherShake(float Elapsed);
	void PlayBuiltinBossReaction(bool IsFinal);
	void TickFinisherVisuals();

private:
	std::shared_ptr<MmdlRenderer>   m_spMmdlRenderer;
	std::unique_ptr<DirectionLight> m_upDirectionLight;
	std::unique_ptr<SpriteRenderer> m_upSpriteRenderer;
	std::unique_ptr<TextRenderer>   m_upTextRenderer;

	std::unique_ptr<Player> m_upPlayer;
	std::unique_ptr<Boss>   m_upBoss;

	// レベルJSONのEnemySpawnsから生成した雑魚敵(実体の所有はPooledEnemyFactoryのプール).
	std::unique_ptr<EnemyDefinitionCatalog> m_upEnemyCatalog;
	std::unique_ptr<PooledEnemyFactory>     m_upPooledEnemyFactory;
	std::vector<Enemy*>                     m_pEnemies;
	std::unordered_set<Enemy*>              m_MeshAssignedEnemies;
#if _DEBUG
	size_t m_EnemySpawnPlanned;
	size_t m_EnemySpawnedCount;
	size_t m_EnemyNewAllocCount;
	std::vector<std::pair<std::string, std::string>> m_EnemySpawnIssues;
#endif

	std::unique_ptr<CutScenePlayer>   m_upCutScenePlayer;
	std::unique_ptr<ParticleSystem>   m_upParticleSystem;
	std::unique_ptr<UILayoutRuntime>  m_upUILayoutRuntime;
	std::unique_ptr<SoundEventEditor> m_upRuntimeSoundEvents; // 通常プレイ時の効果音イベント再生ランタイム.
	float  m_PlayerDamageCueTime;
	bool   m_IsUltReadySnapshotAvailable;
	bool   m_IsUltReadyPreviousFrame;
	double m_UltReadyElapsed;
	bool   m_IsUltBurstEnabled;
	int    m_LastDisplayCombo;
	bool   m_IsComboChanged;
	std::unique_ptr<ScreenText> m_upScreenText;

	std::unique_ptr<PrimitiveMeshRenderer>               m_upPrimitiveRenderer;
	std::unique_ptr<AstralStageRenderer>                 m_upAstralStageRenderer;
	float                                                m_AstralStageTime;
	float                                                m_AstralStagePulse;
	float                                                m_AstralStageLight;
	std::vector<std::unique_ptr<LevelPrimitiveInstance>> m_LevelPrimitiveInstances;

#if _DEBUG
	bool m_IsColliderDebugVisible;
	bool m_IsRenderingDemosVisible;
#endif

	// 非同期モデルロード(Debug/Release共通).
	std::unique_ptr<AsyncModelLoader>  m_upAsyncModels;
	std::shared_ptr<AsyncModelRequest> m_PlayerModelRequest;
	std::shared_ptr<AsyncModelRequest> m_BossModelRequest;

	// レベルデータから復元した静的オブジェクト.
	std::shared_ptr<MstcRenderer>           m_spMstcRenderer;
	std::vector<std::unique_ptr<MstcActor>> m_LevelActors;
	std::filesystem::path                   m_LevelPath;

	ThirdPersonCamera* m_pThirdPersonCamera;
	LockOnCamera*      m_pLockOnCamera;
	DebugCamera*       m_pDebugCamera;
	CameraBase*        m_pTitleCamera;
	Transform          m_TitleBossBattleTransform;
	bool               m_IsTitlePresentation;
	bool               m_IsTitlePoseReady;
	bool               m_IsTitleHudVisible;
	float              m_TitleHudProgress;
	float              m_TitleComboAlpha;

	bool   m_IsGameOver;
	bool   m_IsPlayerWinner;
	bool   m_IsRetryPending;
	bool   m_IsRetrySceneQueued;
	bool   m_IsTitleSceneQueued;
	double m_ResultElapsed;

	FinisherPhase     m_FinisherPhase;
	bool              m_IsFinisherAnimationFallback;
	float             m_FinisherFallbackClipEnd;
	bool              m_IsBuiltinFinisher;
	int               m_NextFinisherShakeIndex;
	int               m_NextFinisherEffectIndex;
	float             m_FinisherBurstTimes[11];
	int               m_FinisherBurstCount;
	float             m_FinisherFinalSlashTime;
	bool              m_IsFinisherFinalPose;
	bool              m_IsFinisherSlashEnabled;
	DirectX::XMFLOAT3 m_FinisherEffectCenter;
	bool              m_IsFinisherBossReactionEnabled;
	int               m_FinisherBossReactionStage;
	float             m_BuiltinFinisherEndTime;
};
