#pragma once

#include <filesystem>
#include <memory>
#include <unordered_set>
#include <vector>

#include "00_Game/00_Scene/00_Base/SceneBase.h"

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
class CutScenePlayer;
class ParticleSystem;
class EventBus;
class UILayoutRuntime;
class ScreenText;
// 非同期モデルロードはDebug/Release共通の機能(Player/Bossのモデル読込に常時使う).
class AsyncModelLoader;
class AsyncModelRequest;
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

#if _DEBUG
	// 撃破シーケンスのデバッグ用強制発動(演出確認用. 正式な発動経路はゲージMAX+ヒット).
	void DebugStartFinisherSequence();
#endif

public:
	// 【演出完了通知API】撃破カットシーン側から呼ぶ(演出完了→ゲーム状態を次へ進める).
	// カットシーン内容自体はユーザー実装。本メソッドは状態区切りのみ担当する.
	void NotifyFinisherCutsceneFinished();

private:
	std::shared_ptr<MmdlRenderer> m_pMmdlRenderer;
	std::unique_ptr<DirectionLight> m_upDirectionLight; // 平行光源(デバッグパネルで方向・色を調整可能).
	std::unique_ptr<SpriteRenderer> m_upSpriteRenderer; // Sprite2D/Sprite3D描画基盤.
	std::unique_ptr<TextRenderer>    m_upTextRenderer;  // テキスト描画.

	std::unique_ptr<Player>      m_upPlayer;
	std::unique_ptr<Boss>        m_upBoss;

	std::unique_ptr<CutScenePlayer> m_upCutScenePlayer; // カットシーンランタイム再生.
	std::unique_ptr<ParticleSystem> m_upParticleSystem; // パーティクルシステム(VFX基盤).
	std::unique_ptr<UILayoutRuntime> m_upUILayoutRuntime; // layout.jsonランタイムUI(HPバー等のHUD).
	std::unique_ptr<ScreenText>      m_upScreenText;      // 画面空間テキスト一時表示基盤(ダメージポップアップ・ボス名等).

	// 非同期モデルロード(Debug/Release共通. ロード完了前もゲーム更新を継続するために使う).
	std::unique_ptr<AsyncModelLoader>  m_upAsyncModels;      // 非同期モデルローダー.
	std::shared_ptr<AsyncModelRequest> m_PlayerModelRequest; // Playerモデルのロード要求.
	std::shared_ptr<AsyncModelRequest> m_BossModelRequest;   // Bossモデルのロード要求.

	// レベルデータ(Data\Json\Level配下)から復元した静的オブジェクト.
	std::shared_ptr<MstcRenderer>               m_pMstcRenderer;
	std::vector<std::unique_ptr<MstcActor>>     m_LevelActors;
	std::filesystem::path                       m_LevelPath; // 現在読み込んでいるレベルJSON.

	ThirdPersonCamera* m_pThirdPersonCamera = nullptr; // 追従対象を渡すための非所有ポインタ(所有はCameraManager).
	LockOnCamera*      m_pLockOnCamera      = nullptr; // Player/Boss位置を渡すための非所有ポインタ(所有はCameraManager).

	bool m_IsGameOver = false;     // 勝敗確定フラグ(確定後はPlayer/Bossの更新を止める).
	bool m_WinnerIsPlayer = false; // true=Player勝利(WIN). false=Boss勝利(LOSE).

	enum class FinisherPhase
	{
		None,      // 通常戦闘中.
		Playing,   // 撃破成立〜演出再生中(Combat/AI停止. CutScenePlayerへ制御移譲).
		Completed, // 演出完了通知済み(ゲーム状態を次へ進めた状態).
	};
	FinisherPhase m_FinisherPhase = FinisherPhase::None;
	float m_PrevBossHpForFinisher = -1.0f; // 前フレームのBoss HP(必殺ヒット検出用).

	void TickFinisherSequence();      // ゲージ加速・成立判定・演出開始フックを毎フレーム処理する.
	void BeginFinisherSequence();     // 撃破成立: 戦闘停止+イベント発行+演出開始フックを呼ぶ.
};
