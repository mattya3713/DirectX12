#pragma once

#include <filesystem>
#include <memory>
#include <unordered_set>
#include <vector>

#include "00_Game/00_Scene/00_Base/SceneBase.h"
#include "00_Game/00_Scene/Level/LevelData.h"
#include "99_Utility/Transform/Transform.h"
#include "00_Game/40_Collision/00_Box/BoxCollider.h"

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
class ModelPreviewPanel;
class ThirdPersonCamera;
class LockOnCamera;
class DebugCamera;
class CameraBase;
class DirectX12;
class CutScenePlayer;
class ParticleSystem;
class EventBus;
class UILayoutRuntime;
class ScreenText;
// 非同期モデルロードはDebug/Release共通の機能(Player/Bossのモデル読込に常時使う).
class AsyncModelLoader;
class AsyncModelRequest;
class PrimitiveMeshRenderer; // レベルプリミティブ描画(Debug/Release共通. 配置結果はビルド構成に関わらず描画する).
class AstralStageRenderer;
#if _DEBUG
class CutSceneEditor;
class LevelEditor;
class CombatTuningEditor;
class ParticleSystemEditor;
class SoundEventEditor;
#endif

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : メインシーン.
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
	void BeginTitlePresentation();
	void UpdateTitlePresentation(float ConfirmMs, bool IsConfirming, bool IsHitStop = false);
	void EndTitlePresentation();
	bool AreTitleModelsReady() const noexcept;

#if _DEBUG
	// 撃破シーケンスのデバッグ用強制発動(演出確認用. 正式な発動経路はゲージMAX+ヒット).
	void DebugStartFinisherSequence();
	void SetColliderDebugVisible(bool Visible) noexcept { m_IsColliderDebugVisible = Visible; }
	bool IsColliderDebugVisible() const noexcept { return m_IsColliderDebugVisible; }
#endif

public:
	// 撃破演出の完了を通知する.
	void NotifyFinisherCutsceneFinished();

	// 撃破演出の進行状況(読み取り専用. QAプローブの確認用).
	bool IsFinisherPlaying() const noexcept { return m_FinisherPhase == FinisherPhase::Playing; }
	bool IsFinisherCompleted() const noexcept { return m_FinisherPhase == FinisherPhase::Completed; }
	bool IsVictoryResultVisible() const noexcept
	{
		return m_IsGameOver && m_WinnerIsPlayer && m_FinisherPhase != FinisherPhase::Playing;
	}
	bool IsFinisherAnimationFallback() const noexcept { return m_FinisherAnimationFallback; }
	bool IsBuiltinFinisher() const noexcept { return m_IsBuiltinFinisher; }
	int  GetFinisherBossReactionStage() const noexcept { return m_FinisherBossReactionStage; }

private:
	std::shared_ptr<MmdlRenderer> m_pMmdlRenderer;
	std::unique_ptr<DirectionLight> m_upDirectionLight; // 平行光源(デバッグパネルで方向・色を調整可能).
	std::unique_ptr<SpriteRenderer> m_upSpriteRenderer; // Sprite2D/Sprite3D描画基盤.
	std::unique_ptr<TextRenderer>    m_upTextRenderer;    // テキスト描画.

	std::unique_ptr<Player>      m_upPlayer;
	std::unique_ptr<Boss>        m_upBoss;

	// レベルJSONのEnemySpawnsから生成した雑魚敵(実体の所有はPooledEnemyFactoryのプール).
	std::unique_ptr<EnemyDefinitionCatalog> m_upEnemyCatalog;       // 遅延ロード(初回スポーン時にJSONから読む).
	std::unique_ptr<PooledEnemyFactory>     m_upPooledEnemyFactory; // 敵実体プール(再ロード時は破棄せず返却して再利用する).
	std::vector<Enemy*>                     m_pEnemies;             // 使用中の敵(非所有. 所有はプール).
	std::unordered_set<Enemy*>              m_MeshAssignedEnemies;  // メッシュ割当済みインスタンス(再利用時に再アタッチしてGPU再allocを避ける).
#if _DEBUG
	// 敵スポーン結果とプール統計のDEBUG表示用.
	size_t m_EnemySpawnPlanned  = 0; // 直近ロードの計画数(除外前).
	size_t m_EnemySpawnedCount  = 0; // 直近ロードの生成成功数.
	size_t m_EnemyNewAllocCount = 0; // 直近ロードでの新規生成数(再ロード後に0なら全個体が再利用).
	std::vector<std::pair<std::string, std::string>> m_EnemySpawnIssues; // (DefinitionId, 理由).
#endif

	std::unique_ptr<CutScenePlayer> m_upCutScenePlayer; // カットシーンランタイム再生.
	std::unique_ptr<ParticleSystem> m_upParticleSystem; // パーティクルシステム(VFX基盤).
	std::unique_ptr<UILayoutRuntime> m_upUILayoutRuntime; // layout.jsonランタイムUI(HPバー等のHUD).
	bool m_HasUltReadySnapshot = false;
	bool m_WasUltReady = false;
	double m_UltReadyElapsed = 0.0;
	bool m_IsUltBurstEnabled = false;
	int m_LastDisplayCombo = 0;
	bool m_IsComboChanged = false;
	std::unique_ptr<ScreenText>      m_upScreenText;      // 画面空間テキスト一時表示基盤(ダメージポップアップ・ボス名等).
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/09/06.
	* @brief     : 配置された図形と当たり判定を保持する.
	**********************************************************************************/
	struct LevelPrimitiveInstance final
	{
		LevelPrimitiveInstance()
			: Desc         { }
			, ObjTransform { }
			, Collider     { nullptr }
		{
		}

		LevelPrimitiveInstance(const LevelPrimitiveInstance&) = delete;
		LevelPrimitiveInstance& operator=(const LevelPrimitiveInstance&) = delete;
		LevelPrimitiveInstance(LevelPrimitiveInstance&&) = delete;
		LevelPrimitiveInstance& operator=(LevelPrimitiveInstance&&) = delete;

		LevelPrimitiveDesc Desc;    // 図形の設定.
		Transform ObjTransform;     // 配置姿勢. Colliderが参照する.
		std::unique_ptr<BoxCollider> Collider; // 当たり判定.
	};
	std::unique_ptr<PrimitiveMeshRenderer> m_upPrimitiveRenderer;
	std::unique_ptr<AstralStageRenderer> m_upAstralStageRenderer;
	float m_AstralStageTime = 0.0f;
	float m_AstralStagePulse = 0.0f;
	float m_AstralStageLight = 0.0f;
	std::vector<std::unique_ptr<LevelPrimitiveInstance>> m_LevelPrimitiveInstances;

#if _DEBUG
	std::unique_ptr<CutSceneEditor> m_upCutSceneEditor; // カットシーン編集ツール(デバッグのみ).
	std::unique_ptr<SoundEventEditor> m_upSoundEventEditor; // Sound Event編集ツール(デバッグのみ).
	std::unique_ptr<ParticleSystemEditor> m_upParticleEditor; // パーティクル編集ツール(デバッグのみ).
	std::unique_ptr<LevelEditor>    m_upLevelEditor;    // レベルシーン編集ツール(デバッグのみ).
	std::unique_ptr<CombatTuningEditor> m_upCombatTuningEditor; // Combat調整ツール(デバッグのみ).
	bool m_IsLocomotionOpen = false; // Player Locomotion表示切替(Windowメニュー連動).
	bool m_IsColliderDebugVisible = true; // コライダー形状表示切替(Windowメニュー連動. 既定ON).
	bool m_IsRenderingDemosVisible = false; // 描画確認用デモ(Sprite/テキスト)の表示切替(Windowメニュー連動).
#endif

	// 非同期モデルロード(Debug/Release共通. ロード完了前もゲーム更新を継続するために使う).
	std::unique_ptr<AsyncModelLoader>  m_upAsyncModels;      // 非同期モデルローダー.
	std::shared_ptr<AsyncModelRequest> m_PlayerModelRequest; // Playerモデルのロード要求.
	std::shared_ptr<AsyncModelRequest> m_BossModelRequest;   // Bossモデルのロード要求.

	// レベルデータ(Data\Json\Level配下)から復元した静的オブジェクト.
	std::shared_ptr<MstcRenderer>               m_pMstcRenderer;
	std::vector<std::unique_ptr<MstcActor>>     m_LevelActors;
	std::filesystem::path                       m_LevelPath; // 現在読み込んでいるレベルJSON.

	void LoadLevelFromJson(const std::filesystem::path& Path); // レベルJSONから静的オブジェクト・スポーンを再構築する.
	void SpawnEnemiesFromLevel(const struct LevelDesc& Level); // 敵スポーン計画をPool経由でEnemy実体へ変換する(容量枯渇等の失敗個体はログしてスキップ).

	// 勝敗を確定し、シーン遷移を予約した場合はtrueを返す.
	bool UpdateBattleResult(DirectX12* pDx12);
	void UpdateSceneCamera(DirectX12* pDx12);
	void UpdateSceneLight(DirectX12* pDx12);
	void UpdateStagePresentation();
	void AttachReadyModels();
	void UpdateCombatHud(bool IsPaused);
	void UpdateSceneEffects(bool IsPaused, bool WasFinisherPlaying);

	// 1パス分のシーン描画内容(UseParallelRecordingがfalseの間は並列スロットを使わずメインリストへ直列記録する.
	// 並列スロットは1パス目で使用済みのため、2パス目(Scene View向け)は直列で記録する必要がある).
	void DrawSceneContents(bool UseParallelRecording);
	void DrawScreenText(DirectX12& Dx12);
	void DrawCombatHud(DirectX12& Dx12);
	void DrawComboHud(DirectX12& Dx12);
	void DrawResultOverlay(DirectX12& Dx12);
	int GetDisplayComboCount() const noexcept;
	void RefreshComboPresentation();

	ThirdPersonCamera* m_pThirdPersonCamera = nullptr; // 追従対象を渡すための非所有ポインタ(所有はCameraManager).
	LockOnCamera*      m_pLockOnCamera      = nullptr; // Player/Boss位置を渡すための非所有ポインタ(所有はCameraManager).
	DebugCamera*       m_pDebugCamera       = nullptr; // Scene View用に常時Tickするための非所有ポインタ(所有はCameraManager).
	CameraBase*        m_pTitleCamera       = nullptr;
	Transform m_TitleBossBattleTransform;
	bool m_IsTitlePresentation = false;
	bool m_IsTitlePoseReady = false;
	bool m_IsTitleHudVisible = false;
	float m_TitleHudProgress = 1.0f;
	float m_TitleComboAlpha = 1.0f;

	bool m_IsGameOver = false;     // 勝敗確定フラグ(確定後はPlayer/Bossの更新を止める).
	bool m_WinnerIsPlayer = false; // true=Player勝利(WIN). false=Boss勝利(LOSE).
	bool m_IsRetryPending = false;
	bool m_IsRetrySceneQueued = false;
	bool m_IsTitleSceneQueued = false;
	double m_ResultElapsed = 0.0;

	// 撃破演出の進行状態.
	enum class FinisherPhase
	{
		None,      // 通常戦闘中.
		Playing,   // 撃破成立〜演出再生中(Combat/AI停止. CutScenePlayerへ制御移譲).
		Completed, // 演出完了通知済み(ゲーム状態を次へ進めた状態).
	};
	FinisherPhase m_FinisherPhase = FinisherPhase::None;
	bool  m_FinisherAnimationFallback = false; // 登録済みカットシーンが無く、現在の必殺クリップで完了まで進める状態.
	float m_FinisherFallbackClipEnd   = 0.0f;  // フォールバック時の実クリップ終端(秒).

	// 登録済みFinisher.jsonが無い時に使う内蔵演出の状態.
	bool  m_IsBuiltinFinisher         = false; // 内蔵トラックで再生中か.
	int   m_NextFinisherShakeIndex    = -1;
	int   m_NextFinisherEffectIndex   = 0;     // 次に消費するバースト番号(0〜m_FinisherBurstCount-1).
	float m_FinisherBurstTimes[11]{};          // 内蔵演出のバースト時刻(秒).
	int   m_FinisherBurstCount        = 0;     // 連撃10回と最終斬撃.
	float m_FinisherFinalSlashTime    = 0.0f;  // 最終斬撃へ切り替える時刻(秒).
	bool  m_IsFinisherFinalPose       = false; // 最終斬撃クリップへ切り替え済みか.
	bool  m_IsFinisherSlashEnabled    = true;  // 撃破演出のスラッシュリボン表示(Debugの環境変数で切替).
	DirectX::XMFLOAT3 m_FinisherEffectCenter{ 0.0f, 0.0f, 0.0f }; // バーストの発生位置(Boss中心).

	// 内蔵撃破演出中のBoss見た目リアクション(0=なし, 1=被弾, 2=死亡).
	bool  m_IsFinisherBossReactionEnabled = true; // Debugの環境変数で切替(Releaseでは常にtrue).
	int   m_FinisherBossReactionStage      = 0;
	float m_BuiltinFinisherEndTime         = 0.0f; // 内蔵演出の終了時刻(TotalDuration. 別時計は持たない).

	void TickFinisherSequence();      // ゲージ加速・成立判定・演出開始フックを毎フレーム処理する.
	void BeginFinisherSequence();     // 撃破成立: 戦闘停止+イベント発行+演出開始フックを呼ぶ.
	bool TryPlayBuiltinFinisher();    // 登録JSONが無い時の内蔵演出を開始する(成功時true).
	void UpdateBuiltinFinisherShake(float Elapsed);
	void PlayBuiltinBossReaction(bool IsFinal); // 内蔵演出中のBossをメッシュだけで被弾→死亡へ切り替える.
	void TickFinisherVisuals();       // 撃破演出中の見た目だけを進める(Combat/AIは動かさない).
#if _DEBUG
	void UpdateDebugInput();
	void UpdateDebugWorld(bool IsPaused);
	void UpdateDebugTools();

	// レイアウトプリセット切替(Layoutメニュー用. 表示/非表示の一括切替のみでドック配置は変えない).
	enum class LayoutPreset
	{
		Default, // 全パネル表示(既定のフル編集画面).
		Game,    // Game Viewのみ(プレイテスト用).
	};
	LayoutPreset m_LayoutPreset = LayoutPreset::Default; // 直近適用プリセット(MenuItemの選択表示用).

	void ApplyLayoutPreset(LayoutPreset Preset); // 各パネルのOpenRef()へプリセットを一括反映する.
#endif
};
