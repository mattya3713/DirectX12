#include "MainScene.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <new>
#include <stdexcept>
#include <system_error>
#include <thread>
#include <vector>

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MmdlRenderer.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlMesh.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/Mstc/MstcActor.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/Mstc/MstcRenderer.h"
#include "10_Ggraphic/20_Render/Light/DirectionLight.h"
#include "10_Ggraphic/20_Render/Sprite/SpriteRenderer.h"
#include "10_Ggraphic/20_Render/Sprite/TextRenderer.h"
#include "20_Resource/Font/FontLoader.h"
#include "00_Game/20_UI/UILayoutRuntime.h"
#include "00_Game/20_UI/ScreenText.h"
#include "00_Game/20_UI/ScreenTextEvents.h"
#include "10_Ggraphic/20_Render/Particle/ParticleSystem.h"
#include "10_Ggraphic/20_Render/PostProcess/PostProcessPipeline.h"
#if _DEBUG
#include "10_Ggraphic/20_Render/Debug/DebugColliderRenderer.h"
#endif
#include "10_Ggraphic/20_Render/Primitive/PrimitiveMeshRenderer.h"
#include "10_Ggraphic/20_Render/Stage/AstralStageRenderer.h"
#include "00_Game/40_Collision/CollisionDetector.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/30_Camera/30_Debug/DebugCamera.h"
#include "00_Game/30_Camera/40_Third/ThirdPersonCamera.h"
#include "00_Game/30_Camera/60_LockOn/LockOnCamera.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/50_Keyframe/KeyframeCamera.h"
#include "00_Game/50_Input/Input.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/PlayerAccessKeys.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/10_Enemy/Enemy.h"
#include "00_Game/50_Enemy/Definition/EnemyDefinitionCatalog.h"
#include "00_Game/50_Enemy/Factory/PooledEnemyFactory.h"
#include "00_Game/50_Enemy/Planner/EnemySpawnPlanner.h"
#include "00_Game/60_Combat/CombatCoordinator.h"
#include "00_Game/80_CutScene/CutScenePlayer.h"
#include "00_Game/80_CutScene/FinisherChoreography.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/Debug/Imgui/CombatDebugHud.h"
#include "99_Utility/Debug/Imgui/LevelEditor.h"
#include "99_Utility/Debug/Imgui/CombatTuningEditor.h"
#include "99_Utility/Debug/Imgui/DebugConsole.h"
#include "99_Utility/Localization/LocalizationTable.h"
#include "99_Utility/Settings/SettingsManager.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "99_Utility/Debug/Imgui/ParticleSystemEditor.h"
#include "99_Utility/Debug/Imgui/SoundEventEditor.h"
#include "99_Utility/Async/AsyncModelLoader.h"
#include "99_Utility/Async/AsyncModelRequest.h"
#include "99_Utility/ECS/World.h"
#include "99_Utility/ECS/SampleComponents.h"
#include "99_Utility/Debug/PlaytestRecorder.h"
#include "99_Utility/Debug/Imgui/ModelPreviewPanel.h"
#include "99_Utility/Debug/Imgui/GameView.h"
#include "99_Utility/Debug/Imgui/EditorSceneView.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/Event/EventBus.h"
#include "99_Utility/Profiling/Profiler.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/String/String.h"
#include "00_Game/00_Scene/SceneManager.h"

#if _DEBUG
#include "99_Utility/Debug/Imgui/CutSceneEditor.h"
#endif

namespace {
	class TitleIntroCamera final : public CameraBase
	{
	public:
		void Update() override {}
	};

	float TitleEase(float Progress, float X1, float Y1, float X2, float Y2)
	{
		const float progress = std::clamp(Progress, 0.0f, 1.0f);
		if (progress <= 0.0f) { return 0.0f; }
		if (progress >= 1.0f) { return 1.0f; }
		float low = 0.0f, high = 1.0f;
		for (int i = 0; i < 24; ++i) {
			const float t = (low + high) * 0.5f;
			const float x = 3.0f * (1.0f - t) * (1.0f - t) * t * X1 + 3.0f * (1.0f - t) * t * t * X2 + t * t * t;
			if (x < progress) { low = t; } else { high = t; }
		}
		const float t = (low + high) * 0.5f;
		return 3.0f * (1.0f - t) * (1.0f - t) * t * Y1 + 3.0f * (1.0f - t) * t * t * Y2 + t * t * t;
	}

	constexpr size_t MAX_ACTIVE_ENEMIES = 32; // 敵プールの容量上限(同時生成数の上限でもある).
	constexpr const char* ASTRAL_STAGE_LEVEL_FILE = "arena_astral.json";
	constexpr const char* LEGACY_ULT_SPARKLE_TEXTURE_PATH = "Data\\Image\\LegacyHUD\\Sparkle.png";
	constexpr const char* LEGACY_COMBO_GRADATION_PATH = "Data\\Image\\LegacyCombo\\Gradation.png";
	constexpr float PLAYER_DAMAGE_CUE_DURATION = 0.24f; // 被弾時の画面端演出の長さ(秒).
	constexpr float PLAYER_DAMAGE_CUE_FADE     = 0.20f; // 画面端が消えるまでの時間(秒).
	constexpr const char* LEGACY_RESULT_TEXTURE_PATHS[] = {
		"Data\\Image\\LegacyResult\\White.png",
		"Data\\Image\\LegacyResult\\Defeat.png",
		"Data\\Image\\LegacyResult\\SelectBack.png",
		"Data\\Image\\LegacyResult\\SelectFrame.png",
		"Data\\Image\\LegacyResult\\S_Continue.png",
		"Data\\Image\\LegacyResult\\Victory.png",
		"Data\\Image\\LegacyResult\\S_End.png",
	};
	constexpr const char* LEGACY_COMBO_TEXTURE_PATHS[] = {
		"Data\\Image\\LegacyCombo\\Combo.png",
		"Data\\Image\\LegacyCombo\\Number0.png",
		"Data\\Image\\LegacyCombo\\Number1.png",
		"Data\\Image\\LegacyCombo\\Number2.png",
		"Data\\Image\\LegacyCombo\\Number3.png",
		"Data\\Image\\LegacyCombo\\Number4.png",
		"Data\\Image\\LegacyCombo\\Number5.png",
		"Data\\Image\\LegacyCombo\\Number6.png",
		"Data\\Image\\LegacyCombo\\Number7.png",
		"Data\\Image\\LegacyCombo\\Number8.png",
		"Data\\Image\\LegacyCombo\\Number9.png",
	};

	DirectX::XMFLOAT4 LegacyComboColor(int Combo) noexcept
	{
		const float ratio = static_cast<float>(std::clamp(Combo, 0, 999)) / 999.0f;
		const float stops[] = { 0.0f, 0.3f, 0.6f, 1.0f };
		const DirectX::XMFLOAT4 colors[] = {
			{ 1.0f, 1.0f, 1.0f, 1.0f },
			{ 0.1f, 0.6f, 0.896f, 1.0f },
			{ 0.0f, 0.9f, 0.2f, 1.0f },
			{ 1.0f, 0.75f, 0.2f, 1.0f },
		};
		const int segment = ratio <= stops[1] ? 0 : (ratio <= stops[2] ? 1 : 2);
		const float t = (ratio - stops[segment]) / (stops[segment + 1] - stops[segment]);
		const DirectX::XMFLOAT4& from = colors[segment];
		const DirectX::XMFLOAT4& to = colors[segment + 1];
		return { from.x + (to.x - from.x) * t, from.y + (to.y - from.y) * t,
			from.z + (to.z - from.z) * t, from.w + (to.w - from.w) * t };
	}

	void DrawLegacyResultSelection(SpriteRenderer& Renderer, ID3D12Resource* pWhite,
		float OriginX, float OriginY, float Fit, float CenterY, double Elapsed)
	{
		if (!pWhite || !std::isfinite(Elapsed) || Elapsed < 0.0 || Elapsed >= 0.7) { return; }
		struct Line { float X, Y, TargetX, TargetY, Width, Height, Angle, Boost; };
		constexpr Line lines[] = {
			{ -133.199f, 0.0f, -105.0f, -68.0f, 70.4f, 7.92f, -1.222f, 1.0f },
			{ 17.0f, -32.0f, 192.0f, -31.0f, 281.6f, 5.04f, 0.0f, 3.8f },
			{ 132.848f, 0.0f, 112.0f, 57.0f, 70.4f, 7.92f, -1.222f, 1.0f },
			{ -18.0f, 31.0f, -192.0f, 32.0f, 281.6f, 5.04f, 0.0f, 3.8f },
		};
		const float t = static_cast<float>(Elapsed / 0.7);
		const float move = std::sqrt((std::max)(0.0f, 1.0f - (t - 1.0f) * (t - 1.0f)));
		const float alpha = 1.0f - t * t * t;
		for (const Line& line : lines) {
			const float dx = line.TargetX - line.X;
			const float dy = line.TargetY - line.Y;
			const float length = std::sqrt(dx * dx + dy * dy);
			const float x = 640.0f + line.X + dx / length * 38.0f * move * line.Boost;
			const float y = CenterY + line.Y + dy / length * 38.0f * move;
			Renderer.DrawSprite2DRotated(pWhite, OriginX + x * Fit, OriginY + y * Fit,
				line.Width * (1.0f - move) * Fit, line.Height * Fit, line.Angle, { 1.0f, 1.0f, 1.0f, alpha });
		}
	}

	// レベルオブジェクトの位置・回転(オイラー角・度)・スケールからワールド行列を作る.
	DirectX::XMMATRIX ComposeLevelObjectWorld(const DirectX::XMFLOAT3& Position,
		const DirectX::XMFLOAT3& RotationDeg, const DirectX::XMFLOAT3& Scale)
	{
		constexpr float deg_to_rad = 3.14159265358979f / 180.0f;
		const DirectX::XMVECTOR rotation = DirectX::XMQuaternionRotationRollPitchYaw(
			RotationDeg.x * deg_to_rad, RotationDeg.y * deg_to_rad, RotationDeg.z * deg_to_rad);
		return DirectX::XMMatrixTransformation(
			DirectX::g_XMZero,                          // 拡縮基準点(原点).
			DirectX::XMQuaternionIdentity(),            // 拡縮軸の向き(ワールド軸).
			DirectX::XMLoadFloat3(&Scale),
			DirectX::g_XMZero,                          // 回転基準点(原点).
			rotation,
			DirectX::XMLoadFloat3(&Position));
	}

}

// 初期化.
MainScene::MainScene()
	: m_spMmdlRenderer                {}
#if _DEBUG
	, m_EnemySpawnPlanned             { 0 }
	, m_EnemySpawnedCount             { 0 }
	, m_EnemyNewAllocCount            { 0 }
#endif
	, m_PlayerDamageCueTime           { 0.0f }
	, m_IsUltReadySnapshotAvailable   { false }
	, m_IsUltReadyPreviousFrame       { false }
	, m_UltReadyElapsed               { 0.0 }
	, m_IsUltBurstEnabled             { false }
	, m_LastDisplayCombo              { 0 }
	, m_IsComboChanged                { false }
	, m_AstralStageTime               { 0.0f }
	, m_AstralStagePulse              { 0.0f }
	, m_AstralStageLight              { 0.0f }
#if _DEBUG
	, m_IsLocomotionOpen              { false }
	, m_IsColliderDebugVisible        { true }
	, m_IsRenderingDemosVisible       { false }
#endif
	, m_pThirdPersonCamera            { nullptr }
	, m_pLockOnCamera                 { nullptr }
	, m_pDebugCamera                  { nullptr }
	, m_pTitleCamera                  { nullptr }
	, m_IsTitlePresentation           { false }
	, m_IsTitlePoseReady              { false }
	, m_IsTitleHudVisible             { false }
	, m_TitleHudProgress              { 1.0f }
	, m_TitleComboAlpha               { 1.0f }
	, m_IsGameOver                    { false }
	, m_IsPlayerWinner                { false }
	, m_IsRetryPending                { false }
	, m_IsRetrySceneQueued            { false }
	, m_IsTitleSceneQueued            { false }
	, m_ResultElapsed                 { 0.0 }
	, m_FinisherPhase                 { FinisherPhase::None }
	, m_IsFinisherAnimationFallback   { false }
	, m_FinisherFallbackClipEnd       { 0.0f }
	, m_IsBuiltinFinisher             { false }
	, m_NextFinisherShakeIndex        { -1 }
	, m_NextFinisherEffectIndex       { 0 }
	, m_FinisherBurstTimes            {}
	, m_FinisherBurstCount            { 0 }
	, m_FinisherFinalSlashTime        { 0.0f }
	, m_IsFinisherFinalPose           { false }
	, m_IsFinisherSlashEnabled        { true }
	, m_FinisherEffectCenter          { 0.0f, 0.0f, 0.0f }
	, m_IsFinisherBossReactionEnabled { true }
	, m_FinisherBossReactionStage     { 0 }
	, m_BuiltinFinisherEndTime        { 0.0f }
#if _DEBUG
	, m_LayoutPreset                  { LayoutPreset::Default }
#endif
{
}

MainScene::~MainScene()
{
	if (CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>()) {
		for (const std::unique_ptr<LevelPrimitiveInstance>& instance : m_LevelPrimitiveInstances) {
			if (instance && instance->Collider) { p_detector->UnregisterCollider(instance->Collider.get()); }
		}
	}
	// カットシーンシステム・キャラクターの非所有参照を破棄前に解除する.
	ServiceLocator::Provide<CutScenePlayer>(nullptr);
	ServiceLocator::Provide<ParticleSystem>(nullptr);
	ServiceLocator::Provide<SoundEventEditor>(nullptr);
	ServiceLocator::Provide<Player>(nullptr);
	ServiceLocator::Provide<Boss>(nullptr);

	// Create()で購読したデモイベントを解除する(シーン再入のたびにハンドラが蓄積するのを防ぐ).
	if (EventBus* p_event_bus = ServiceLocator::Get<EventBus>()) {
		p_event_bus->UnsubscribeAll<BossDefeatedEvent>();
		p_event_bus->UnsubscribeAll<BossNameEvent>();
	}

	if (CombatCoordinator* p_combat_coordinator = ServiceLocator::Get<CombatCoordinator>()) {
		p_combat_coordinator->Clear();
	}

	// 非同期ローダーを停止(残ジョブ処理後にワーカー終了).
	if (m_upAsyncModels) { m_upAsyncModels->Shutdown(); }
}

void MainScene::Initialize()
{
	m_LastDisplayCombo = 0;
	m_IsComboChanged = false;
	m_IsBuiltinFinisher = false;
	m_NextFinisherEffectIndex = 0;
	m_FinisherBurstCount = 0;
	for (float& burst_time : m_FinisherBurstTimes) { burst_time = 0.0f; }
	m_FinisherFinalSlashTime = 0.0f;
	m_IsFinisherFinalPose = false;
	m_FinisherEffectCenter = { 0.0f, 0.0f, 0.0f };
	m_FinisherBossReactionStage = 0;
	m_BuiltinFinisherEndTime = 0.0f;

#if _DEBUG
	// 起動時だけ環境変数から初期値を取る(以降はWindowメニューのチェックで切り替える).
	char render_demos_text[8]{};
	const DWORD render_demos_length = GetEnvironmentVariableA("SENZAN_RENDER_DEMOS", render_demos_text, sizeof(render_demos_text));
	if (render_demos_length >= sizeof(render_demos_text)) {
		throw std::runtime_error("SENZAN_RENDER_DEMOS is too long (expected 0 or 1).");
	}
	if (render_demos_length > 0) {
		if (std::strcmp(render_demos_text, "1") == 0) {
			m_IsRenderingDemosVisible = true;
		}
		else if (std::strcmp(render_demos_text, "0") != 0) {
			throw std::runtime_error("SENZAN_RENDER_DEMOS must be 0, 1, or unset.");
		}
	}
#endif
}

void MainScene::Create()
{
	m_PlayerDamageCueTime = 0.0f;
	m_IsGameOver = false;
	m_IsPlayerWinner = false;
	m_IsRetryPending = false;
	m_IsRetrySceneQueued = false;
	m_IsTitleSceneQueued = false;
	m_ResultElapsed = 0.0;
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();

	// ユーザー設定の復元(ThirdPersonCameraのctorが参照するため登録前に読む).
	SettingsManager::Instance().Load();

	// 通常戦闘は旧版と同じロックオン構図.
	if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>()) {
		auto up_debug_camera = std::make_unique<DebugCamera>();
		m_pDebugCamera = up_debug_camera.get();
		p_camera_manager->Register("Debug", std::move(up_debug_camera));

		auto up_third_person = std::make_unique<ThirdPersonCamera>();
		m_pThirdPersonCamera = up_third_person.get();
		p_camera_manager->Register("Third", std::move(up_third_person));

		auto up_lock_on = std::make_unique<LockOnCamera>();
		m_pLockOnCamera = up_lock_on.get();
		p_camera_manager->Register("LockOn", std::move(up_lock_on));

		p_camera_manager->SetActive("LockOn");

	}

	try {
		m_spMmdlRenderer = std::make_shared<MmdlRenderer>(*p_dx12);
		m_upSpriteRenderer = std::make_unique<SpriteRenderer>(*p_dx12);
		m_upTextRenderer = std::make_unique<TextRenderer>(*m_upSpriteRenderer);
		m_spMstcRenderer = std::make_shared<MstcRenderer>(*p_dx12);
		for (const char* path : LEGACY_COMBO_TEXTURE_PATHS) {
			MyComPtr<ID3D12Resource> texture = p_dx12->GetTextureByPath(path);
		}
		MyComPtr<ID3D12Resource> combo_gradation = p_dx12->GetTextureByPath(LEGACY_COMBO_GRADATION_PATH);
		MyComPtr<ID3D12Resource> sparkle_texture = p_dx12->GetTextureByPath(LEGACY_ULT_SPARKLE_TEXTURE_PATH);
		for (const char* path : LEGACY_RESULT_TEXTURE_PATHS) {
			MyComPtr<ID3D12Resource> texture = p_dx12->GetTextureByPath(path);
		}
	}
	catch (const std::runtime_error& Msg) {
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogError(Msg.what());
		}
		std::wstring w_str = MyString::StringToWString(Msg.what());
		_ASSERT_EXPR(false, w_str.c_str());
	}

	// UI Layoutランタイム(layout.jsonを読み込み、欠損/破損時は既定表示へフォールバック).
	m_upUILayoutRuntime = std::make_unique<UILayoutRuntime>();
	if (!m_upUILayoutRuntime->LoadFromJson("Data/Json/UI/layout.json")) {
		m_upUILayoutRuntime->LoadDefaultLayout();
	}
	m_IsUltReadySnapshotAvailable = false;
	m_IsUltReadyPreviousFrame = false;
	m_UltReadyElapsed = 0.0;
	m_IsUltBurstEnabled = false;

	try {
		m_upPlayer = std::make_unique<Player>();
		Transform player_transform;
		player_transform.Position = { 0.0f, 0.0f, 0.0f };
		player_transform.Scale = { 1.36f, 1.36f, 1.36f }; // モデルサイズ検知パネルで実測し、当たり判定の高さ(2.0)に合わせて調整済み.
		m_upPlayer->SetTransform(player_transform);

		constexpr std::array<float, 5> hp_multipliers{ 1.0f, 0.9f, 0.8f, 0.6f, 0.5f };
		const SceneManager* cp_scene_manager = ServiceLocator::Get<SceneManager>();
		const int continue_count = cp_scene_manager ? std::clamp(cp_scene_manager->GetContinueCount(), 0, 4) : 0;
		m_upBoss = std::make_unique<Boss>(hp_multipliers[static_cast<std::size_t>(continue_count)]);
		Transform boss_transform;
		boss_transform.Position = { 0.0f, 0.0f, 8.0f };
		boss_transform.Scale = { 2.625f, 2.625f, 2.625f };
		m_upBoss->SetTransform(boss_transform);
		m_upBoss->PrepareSnowballs(*m_spMmdlRenderer);

		// モデルは非同期ロード(Updateは継続. CPUパース完了後にメインスレッドでGPU接続).
		m_upAsyncModels = std::make_unique<AsyncModelLoader>();
		m_upAsyncModels->Initialize();
		m_PlayerModelRequest = m_upAsyncModels->Request("Data/Model/mmdl/mskin/player.mskn");
		m_BossModelRequest   = m_upAsyncModels->Request("Data/Model/mmdl/mskin/boss.mskn");

		if (CombatCoordinator* p_combat_coordinator = ServiceLocator::Get<CombatCoordinator>()) {
			p_combat_coordinator->Initialize(PlayerCombatView{ *m_upPlayer }, BossCombatView{ *m_upBoss });
		}

		// カットシーンシステム用に実インスタンスを非所有参照として登録する
		// (CutScenePlayerのExistingInstanceトラックがServiceLocator経由で解決する).
		ServiceLocator::Provide<Player>(m_upPlayer.get());
		ServiceLocator::Provide<Boss>(m_upBoss.get());

#if _DEBUG
		// 隠し起動確認用(環境変数があれば走り速度・手動倍率だけ上書きする. 未指定は既定のまま).
		if (m_upPlayer) {
			char run_speed_text[64]{};
			const DWORD run_speed_length = GetEnvironmentVariableA("SENZAN_RUN_SPEED", run_speed_text, sizeof(run_speed_text));
			if (run_speed_length > 0 && run_speed_length < sizeof(run_speed_text)) {
				char* p_end = nullptr;
				const float value = std::strtof(run_speed_text, &p_end);
				if (p_end != run_speed_text && p_end && *p_end == '\0' && std::isfinite(value) && value >= 0.0f) {
					m_upPlayer->SetRunMoveSpeed(value);
				}
			}
			char manual_text[64]{};
			const DWORD manual_length = GetEnvironmentVariableA("SENZAN_RUN_ANIM_MANUAL", manual_text, sizeof(manual_text));
			if (manual_length > 0 && manual_length < sizeof(manual_text)) {
				char* p_end = nullptr;
				const float value = std::strtof(manual_text, &p_end);
				if (p_end != manual_text && p_end && *p_end == '\0' && std::isfinite(value) && value > 0.0f) {
					m_upPlayer->SetRunAutoAnimSpeed(false);
					m_upPlayer->SetRunManualAnimSpeed(value);
				}
			}
		}
#endif

		// EventBusデモ: Boss死亡イベントを購読し、ログへ出力する(実機確認用. 本格導入は別タスク).
		if (EventBus* p_event_bus = ServiceLocator::Get<EventBus>()) {
			p_event_bus->Subscribe<BossDefeatedEvent>([](const BossDefeatedEvent& Event) {
				if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
					p_debug_log->LogInfo("EventBus demo: BossDefeated (Who!=null: " + std::string(Event.Who ? "true" : "false") + ")");
				}
			});
		}

		// 画面空間テキスト基盤(ダメージポップアップ・ボス名表示等の共通表示システム).
		m_upScreenText = std::make_unique<ScreenText>();

		if (EventBus* p_event_bus = ServiceLocator::Get<EventBus>()) {
			p_event_bus->Subscribe<BossNameEvent>([this](const BossNameEvent& Event) {
				if (!m_upScreenText || Event.BossName.empty()) { return; }
				DirectX12* p_device = ServiceLocator::Get<DirectX12>();
				if (!p_device) { return; }
				const float width = static_cast<float>(p_device->GetBackBufferWidth());
				const float height = static_cast<float>(p_device->GetBackBufferHeight());
				const float scale = std::min(width / 1280.0f, height / 720.0f);
				if (scale <= 0.0f) { return; }
				// 開幕から動けるので、名前は戦闘領域に重ねない.
				m_upScreenText->Show(Event.BossName,
					std::max(12.0f * scale, width * 0.5f - 302.0f * scale), height * 0.04f + 44.0f * scale,
					3.0f, 0.8f * scale,
					{ 1.0f, 1.0f, 1.0f, 1.0f });
			});
		}

		// 戦闘開始の名前表示.
		if (EventBus* p_event_bus = ServiceLocator::Get<EventBus>()) {
			p_event_bus->Publish(BossNameEvent{ "Boss" });
		}

		m_upCutScenePlayer = std::make_unique<CutScenePlayer>();
		ServiceLocator::Provide<CutScenePlayer>(m_upCutScenePlayer.get());

		// パーティクルシステム(パイプライン構築+ServiceLocator登録).
		m_upParticleSystem = std::make_unique<ParticleSystem>();
		if (m_upParticleSystem->Initialize(p_dx12->GetDevice().Get())) {
			if (m_upSpriteRenderer) {
				MyComPtr<ID3D12Resource> line = p_dx12->GetTextureByPath("Data/Image/LegacyHit/Line01.png");
				MyComPtr<ID3D12Resource> glow = p_dx12->GetTextureByPath("Data/Image/LegacyHit/Particle01.png");
				m_upSpriteRenderer->PrepareTexture(line.Get());
				m_upSpriteRenderer->PrepareTexture(glow.Get());
				m_upParticleSystem->SetLegacyHitTextures(line.Get(), glow.Get());
				MyComPtr<ID3D12Resource> dodge_line = p_dx12->GetTextureByPath("Data/Image/LegacyDodge/Line01.png");
				if (!dodge_line.Get()) { throw std::runtime_error("Legacy dodge wave texture missing (Line01)."); }
				m_upSpriteRenderer->PrepareTexture(dodge_line.Get());
				m_upParticleSystem->SetLegacyDodgeTexture(dodge_line.Get());
				MyComPtr<ID3D12Resource> laser = p_dx12->GetTextureByPath("Data/Image/LegacyFinisher/LaserMain02.png");
				MyComPtr<ID3D12Resource> aurora = p_dx12->GetTextureByPath("Data/Image/LegacyFinisher/AuroraRing.png");
				MyComPtr<ID3D12Resource> particle = p_dx12->GetTextureByPath("Data/Image/LegacyFinisher/Particle02.png");
				if (!laser.Get() || !aurora.Get() || !particle.Get()) {
					throw std::runtime_error("Legacy finisher textures missing (LaserMain02/AuroraRing/Particle02).");
				}
				m_upSpriteRenderer->PrepareTexture(laser.Get());
				m_upSpriteRenderer->PrepareTexture(aurora.Get());
				m_upSpriteRenderer->PrepareTexture(particle.Get());
				m_upParticleSystem->SetLegacyFinisherTextures(laser.Get(), aurora.Get(), particle.Get());
			}
			ServiceLocator::Provide<ParticleSystem>(m_upParticleSystem.get());
		}

		// レベルデータ(Data\Json\Level配下)から静的オブジェクトを構築し、
		// スポーン地点指定(キーが有る場合のみ)でPlayer/Boss初期位置を上書きする.
		m_upPrimitiveRenderer = std::make_unique<PrimitiveMeshRenderer>(*p_dx12);
		const std::filesystem::path default_level_path = std::filesystem::path("Data/Json/Level") / ASTRAL_STAGE_LEVEL_FILE;
		if (std::filesystem::exists(default_level_path)) {
			LoadLevelFromJson(default_level_path);
		}

#if _DEBUG
		m_upCutSceneEditor = std::make_unique<CutSceneEditor>();

		m_upLevelEditor = std::make_unique<LevelEditor>();
		m_upLevelEditor->SetOnLevelChanged([this](const std::filesystem::path& Path) {
			LoadLevelFromJson(Path);
		});
		m_upLevelEditor->SetOnFocusRequested([this](const DirectX::XMFLOAT3& Target) {
			if (m_pDebugCamera) { m_pDebugCamera->FocusOn(Target); }
		});

		m_upParticleEditor = std::make_unique<ParticleSystemEditor>();

		// Sound Event EditorをServiceLocatorへ登録(Combat等からPlayCombatEventで呼べるように).
		m_upSoundEventEditor = std::make_unique<SoundEventEditor>();
		ServiceLocator::Provide<SoundEventEditor>(m_upSoundEventEditor.get());

		// Combat調整値のプリセット(Data\Json\Combat\tuning.json)があれば自動読込.
		m_upCombatTuningEditor = std::make_unique<CombatTuningEditor>();
		CombatTuning::Load("Data/Json/Combat/tuning.json");
#endif
	}
	catch (const std::runtime_error& Msg) {
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogError(Msg.what());
		}
		std::wstring w_str = MyString::StringToWString(Msg.what());
		_ASSERT_EXPR(false, w_str.c_str());
	}
}

void MainScene::BeginTitlePresentation()
{
	m_IsTitlePresentation = true;
	m_IsTitlePoseReady = false;
	m_IsTitleHudVisible = false;
	m_TitleHudProgress = 0.0f;
	m_TitleComboAlpha = 0.0f;
	if (m_upBoss) { m_TitleBossBattleTransform = m_upBoss->GetTransform(); }
	if (CameraManager* p_cameras = ServiceLocator::Get<CameraManager>()) {
		auto up_camera = std::make_unique<TitleIntroCamera>();
		m_pTitleCamera = up_camera.get();
		p_cameras->Register("TitleIntro", std::move(up_camera));
		p_cameras->SetActive("TitleIntro");
	}
}

// 両モデルのGPU資源が接続済みか確認する.
bool MainScene::AreBattleModelsReady() const noexcept
{
	return m_PlayerModelRequest && m_BossModelRequest &&
		m_PlayerModelRequest->GetState() == eModelLoadState::Ready &&
		m_BossModelRequest->GetState() == eModelLoadState::Ready;
}

void MainScene::UpdateTitlePresentation(float ConfirmMs, bool IsConfirming, bool IsHitStop)
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12 || !m_upPlayer || !m_upBoss || !m_pTitleCamera || !m_pLockOnCamera) { return; }
	AttachReadyModels();
	if (!m_IsTitlePoseReady && AreBattleModelsReady()) {
		m_upPlayer->PlayNamedClip("player_parry");
		m_upPlayer->ClearAnimationCrossFade();
		m_upPlayer->SetAnimationLooping(false);
		m_upPlayer->SetAnimPlaybackSpeed(0.0f);
		m_upPlayer->SetCurrentFrame(0.0f);
		m_IsTitlePoseReady = true;
	}
	if (IsHitStop) {
		m_upPlayer->SkipNextAnimationAdvance();
		m_upBoss->SkipNextAnimationAdvance();
	}
	const DirectX::XMFLOAT3 player = m_upPlayer->GetPosition();
	const DirectX::XMFLOAT3 boss = m_TitleBossBattleTransform.Position;
	float dx = boss.x - player.x, dz = boss.z - player.z;
	const float length = std::sqrt(dx * dx + dz * dz);
	if (length > 0.001f) { dx /= length; dz /= length; }
	else { dx = 0.0f; dz = 1.0f; }
	const float height = m_upPlayer->GetLocalHeight() * std::fabs(m_upPlayer->GetTransform().Scale.y);
	const float size = std::isfinite(height) && height > 0.1f ? height / 1.67f : 1.0f;
	const float blend = IsConfirming ? TitleEase((ConfirmMs - 140.0f) / 900.0f, 0.65f, 0.0f, 0.35f, 1.0f) : 0.0f;
	const float title_distance = (std::max)(length, 24.0f * size);
	Transform title_boss = m_TitleBossBattleTransform;
	title_boss.Position.x = player.x + dx * (title_distance + (length - title_distance) * blend);
	title_boss.Position.z = player.z + dz * (title_distance + (length - title_distance) * blend);
	m_upBoss->SetTransform(title_boss);
	m_upPlayer->MeshObject::Update();
	m_upBoss->MeshObject::Update();
	const DirectX::XMFLOAT3 title_eye{
		player.x + size * (-2.85f * dx - 0.57f * dz), player.y + size * 1.30f,
		player.z + size * (-2.85f * dz + 0.57f * dx) };
	const DirectX::XMFLOAT3 title_look{
		player.x + size * (12.2f * dx + 0.70f * dz), player.y + size * 1.90f,
		player.z + size * (12.2f * dz - 0.70f * dx) };
	const float width = static_cast<float>(p_dx12->GetBackBufferWidth());
	const float height_px = static_cast<float>(p_dx12->GetBackBufferHeight());
	const float aspect = width > 0.0f && height_px > 0.0f ? width / height_px : 16.0f / 9.0f;
	m_pLockOnCamera->SetAspect(aspect);
	m_pLockOnCamera->SetPlayerPosition(player);
	m_pLockOnCamera->SetBossPosition(boss);
	m_pLockOnCamera->SetSubjectHeights(height, m_upBoss->GetLocalHeight() * std::fabs(m_upBoss->GetTransform().Scale.y));
	m_pLockOnCamera->Update();
	const auto interpolate = [blend](const DirectX::XMFLOAT3& A, const DirectX::XMFLOAT3& B) {
		return DirectX::XMFLOAT3{ A.x + (B.x - A.x) * blend, A.y + (B.y - A.y) * blend, A.z + (B.z - A.z) * blend };
	};
	m_pTitleCamera->SetPosition(interpolate(title_eye, m_pLockOnCamera->GetPosition()));
	m_pTitleCamera->SetLook(interpolate(title_look, m_pLockOnCamera->GetLook()));
	m_pTitleCamera->SetAspect(aspect);
	const float title_fov = 2.0f * std::atan(std::tan(DirectX::XMConvertToRadians(28.0f)) / aspect);
	m_pTitleCamera->SetFovY(title_fov + (m_pLockOnCamera->GetFovY() - title_fov) * blend);
	m_pTitleCamera->UpdateViewProjection();
	p_dx12->SetCamera(m_pTitleCamera->GetViewMatrix(), m_pTitleCamera->GetProjMatrix(), m_pTitleCamera->GetPosition());
	UpdateStagePresentation();
	UpdateSceneLight(p_dx12);
	p_dx12->Update();
	m_IsTitleHudVisible = IsConfirming && ConfirmMs >= 880.0f;
	m_TitleHudProgress = IsConfirming ? TitleEase((ConfirmMs - 880.0f) / 300.0f, 0.23f, 1.0f, 0.32f, 1.0f) : 0.0f;
	m_TitleComboAlpha = IsConfirming ? TitleEase((ConfirmMs - 1020.0f) / 200.0f, 0.23f, 1.0f, 0.32f, 1.0f) : 0.0f;
	UpdateCombatHud(true);
}

void MainScene::EndTitlePresentation()
{
	m_IsTitlePresentation = false;
	if (m_IsTitlePoseReady && m_upPlayer) {
		m_upPlayer->SetNextAnimationBlendDuration(0.08f);
		m_upPlayer->SetAnimPlaybackSpeed(1.0f);
		m_upPlayer->ChangeState(PlayerState::eID::Idle);
	}
	m_IsTitlePoseReady = false;
	m_TitleHudProgress = 1.0f;
	m_TitleComboAlpha = 1.0f;
	if (m_upBoss) { m_upBoss->SetTransform(m_TitleBossBattleTransform); }
	if (CameraManager* p_cameras = ServiceLocator::Get<CameraManager>()) { p_cameras->SetActive("LockOn"); }
	if (DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>()) { p_dx12->SetRewindCaptureEnabled(true); }
}

void MainScene::Update()
{
	if (m_IsRetrySceneQueued || m_IsTitleSceneQueued) { return; }
#if _DEBUG
	UpdateDebugInput();
#endif

	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();

	UpdateSceneCamera(p_dx12);

	UpdateSceneLight(p_dx12);

	if (p_dx12) {
		Profiler::TraceScope trace_device{ Profiler::eTraceStage::DeviceUpdate };
		p_dx12->Update();
	}

	// Pauseアクション(ESC/コントローラーStart)でGameTimeの一時停止をトグルする.
	if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
		if (!m_IsGameOver && p_pad->IsActionDown(VirtualPad::eGameAction::Pause)) {
			GameTime::SetPaused(!GameTime::IsPaused());
		}
	}

#if _DEBUG
	// 一時停止中だと分かる表示(デバッグ用ImGui).
	if (GameTime::IsPaused()) {
		ImGui::Begin("Pause", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
		ImGui::Text("PAUSED (Press ESC/Start to resume)");
		ImGui::End();
	}
#endif

	if (UpdateBattleResult(p_dx12)) { return; }

	AttachReadyModels();

	// 片方だけ描画可能になっても戦闘は始めない.
	const bool are_models_ready = AreBattleModelsReady();

	// 一時停止中・勝敗確定後はPlayer/Bossの更新をスキップする(カメラ・ImGui・描画は止めない).
	const bool is_paused = GameTime::IsPaused();
	// Beginは通常更新の後に走るため、このフレームで開始した場合は見た目を二重に進めない.
	const bool was_finisher_playing = (m_FinisherPhase == FinisherPhase::Playing);

	// ヒットストップの影響を受けず、画面端の被弾表示を消す.
	const bool show_damage_cue = !is_paused && !m_IsGameOver && !m_IsTitlePresentation &&
		m_FinisherPhase == FinisherPhase::None && p_dx12 && !p_dx12->IsRewindActive();
	m_PlayerDamageCueTime = show_damage_cue
		? std::max(0.0f, m_PlayerDamageCueTime - GameTime::GetUnscaledDeltaTime()) : 0.0f;

	if (m_upPlayer && !is_paused && !m_IsGameOver) {
		Profiler::TraceScope trace_player{ Profiler::eTraceStage::PlayerUpdate };
		if (are_models_ready) {
			// この更新でHPが減ったときだけ被弾表示を開始.
			const float previous_hp = m_upPlayer->GetHealth().GetHP();
			m_upPlayer->Update();
			if (show_damage_cue && m_upPlayer->GetHealth().GetHP() < previous_hp) {
				m_PlayerDamageCueTime = PLAYER_DAMAGE_CUE_DURATION;
			}
		}
		else { m_upPlayer->MeshObject::Update(); }
	}

	if (m_upBoss && m_upPlayer) {
		// 当フレームの踏み込み・回避後の位置で狙う.
		m_upBoss->SetTargetPos(m_upPlayer->GetPosition());
	}

	if (m_upBoss && !is_paused && !m_IsGameOver) {
		Profiler::TraceScope trace_boss{ Profiler::eTraceStage::BossUpdate };
		if (are_models_ready) { m_upBoss->Update(); }
		else { m_upBoss->MeshObject::Update(); }
	}

	// 両方の姿勢が更新された後、汎用当たり判定より先に刀と身体の接触順を確定する.
	if (are_models_ready && !is_paused && !m_IsGameOver && !m_IsTitlePresentation && m_upPlayer && m_upBoss) {
		m_upPlayer->ResolveBossSwordParry(*m_upBoss);
	}

	// 雑魚敵AI更新(Playerをターゲットとして毎フレーム渡す).
	if (are_models_ready && !is_paused && !m_IsGameOver && !m_pEnemies.empty()) {
		const DirectX::XMFLOAT3 player_pos = m_upPlayer ? m_upPlayer->GetPosition() : DirectX::XMFLOAT3{ 0.0f, 0.0f, 0.0f };
		for (Enemy* p_enemy : m_pEnemies) {
			p_enemy->SetTargetPos(player_pos);
			p_enemy->Update();
		}
	}

	// 撃破シーケンス基盤(ゲージ加速/成立判定/演出フック). Player/Boss更新後に呼ぶ.
	if (are_models_ready) { TickFinisherSequence(); }
	if (m_IsGameOver && p_dx12) { p_dx12->SetRewindCaptureEnabled(false); }

	UpdateCombatHud(is_paused);

	UpdateSceneEffects(is_paused, was_finisher_playing);

#if _DEBUG
	UpdateDebugWorld(is_paused);
	UpdateDebugTools();
#endif

	// 画面空間テキスト(一時停止中も残り時間を消費しない).
	if (m_upScreenText && !is_paused) {
		m_upScreenText->Update(GameTime::GetDeltaTime());
	}
}

// 勝敗を確定し、結果画面からの遷移を処理する.
bool MainScene::UpdateBattleResult(DirectX12* pDx12)
{
	// どちらかが倒れたら勝敗を確定する.
	const bool was_game_over = m_IsGameOver;
	if (!m_IsGameOver && m_upPlayer && m_upBoss) {
		const bool is_player_alive = m_upPlayer->GetHealth().IsAlive();
		const bool is_boss_alive = m_upBoss->GetHealth().IsAlive();
		if (!is_player_alive || !is_boss_alive) {
			m_IsGameOver = true;
			m_IsPlayerWinner = is_player_alive;
			m_upBoss->CancelSnowballs();
			m_upPlayer->ClearJustDodgeAfterimages();
			m_upPlayer->ClearJustDodgeCounterEffect();
		}
	}

	if (m_IsGameOver) {
		if (pDx12) { pDx12->SetRewindCaptureEnabled(false); }
		if (m_FinisherPhase != FinisherPhase::Playing) {
			const float time_scale = GameTime::GetTimeScale();
			if (std::isfinite(time_scale) && time_scale > 0.0f) {
				const double delta = static_cast<double>(GameTime::GetDeltaTime()) / time_scale;
				if (std::isfinite(delta) && delta > 0.0 && std::isfinite(m_ResultElapsed + delta)) {
					m_ResultElapsed += delta;
				}
			}
		}
		if (was_game_over && IsVictoryResultVisible()) {
			if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
				if (p_pad->IsActionDown(VirtualPad::eGameAction::Cancel)) {
					if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) {
						p_scene_manager->LoadScene(SceneManager::eList::Title);
						m_IsTitleSceneQueued = true;
						return true;
					}
				}
			}
		}
		if (!m_IsPlayerWinner && m_FinisherPhase != FinisherPhase::Playing) {
			if (was_game_over && !m_IsRetryPending) {
				if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
					if (p_pad->IsActionDown(VirtualPad::eGameAction::Cancel)) {
						m_IsRetryPending = true;
						GameTime::SetPaused(false);
						GameTime::SetTimeScale(1.0f, 0.0f);
						if (pDx12) { pDx12->StartRewindPlayback(); }
					}
				}
			}
			if (m_IsRetryPending && (!pDx12 || !pDx12->IsRewindActive())) {
				if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) {
					p_scene_manager->RetryMainScene();
					m_IsRetrySceneQueued = true;
					return true;
				}
			}
		}
	}
	return false;
}

void MainScene::UpdateSceneCamera(DirectX12* pDx12)
{
	if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>()) {
#if _DEBUG
		// F2でDebug⇔通常カメラを切り替える.
		if (Input::IsKeyDown(VK_F2)) {
			const bool is_debug_active = (p_camera_manager->GetActive() == static_cast<CameraBase*>(m_pDebugCamera));
			p_camera_manager->SetActive(is_debug_active ? "LockOn" : "Debug");
		}

		// F3でThird⇔LockOnカメラをトグルする(Bossを常に画面内に収める).
		if (Input::IsKeyDown(VK_F3)) {
			const bool is_lock_on_active = (p_camera_manager->GetActive() == static_cast<CameraBase*>(m_pLockOnCamera));
			p_camera_manager->SetActive(is_lock_on_active ? "Third" : "LockOn");
		}
#endif

		// ThirdPersonカメラへPlayerの位置を渡して追従させる(Sceneがカメラとオブジェクトを仲介する設計).
		if (m_pThirdPersonCamera && m_upPlayer && p_camera_manager->GetActive() == static_cast<CameraBase*>(m_pThirdPersonCamera)) {
			m_pThirdPersonCamera->SetTargetPosition(m_upPlayer->GetPosition());
		}

		// LockOnカメラへPlayer/Bossの位置を渡す(注視点をBossに固定するため).
		if (m_pLockOnCamera && m_upPlayer && m_upBoss && p_camera_manager->GetActive() == static_cast<CameraBase*>(m_pLockOnCamera)) {
			m_pLockOnCamera->SetPlayerPosition(m_upPlayer->GetPosition());
			m_pLockOnCamera->SetBossPosition(m_upBoss->GetPosition());
		}

		// 通常のロックオンは、両者が移動し終わってから一度だけ追従する.
		if (m_IsBuiltinFinisher && m_upCutScenePlayer && m_upCutScenePlayer->IsPlaying() && !GameTime::IsPaused()) {
			UpdateBuiltinFinisherShake(m_upCutScenePlayer->GetElapsedTime() + GameTime::GetDeltaTime());
		}
		if (p_camera_manager->GetActive() != static_cast<CameraBase*>(m_pLockOnCamera)) {
			p_camera_manager->Update();
		}

		// アクティブカメラの行列をDirectX12側へ反映.
		if (CameraBase* active_camera = p_camera_manager->GetActive()) {
			const ImVec2 scene_view_size = GameView::GetContentSize();
			if (scene_view_size.x > 0.0f && scene_view_size.y > 0.0f)
			{
				active_camera->SetAspect(scene_view_size.x / scene_view_size.y);
			}
			pDx12->SetCamera(
				active_camera->GetViewMatrix(),
				active_camera->GetProjMatrix(),
				active_camera->GetPosition());
		}

#if _DEBUG
		// DebugCameraはScene View用に常時Tickする(F2でアクティブな間はCameraManager側が更新するため省く.
		// ホバーしていない間は入力を一切反映しないため、通常のWASD移動が視点へ影響しない).
		if (m_pDebugCamera && p_camera_manager->GetActive() != static_cast<CameraBase*>(m_pDebugCamera)) {
			const ImVec2 editor_view_size = EditorSceneView::GetContentSize();
			if (editor_view_size.x > 0.0f && editor_view_size.y > 0.0f)
			{
				m_pDebugCamera->SetAspect(editor_view_size.x / editor_view_size.y);
			}
			m_pDebugCamera->Update(EditorSceneView::IsViewportHovered());
		}
#endif
	}
}

void MainScene::UpdateSceneLight(DirectX12* pDx12)
{
	// 平行光源をDirectX12側へ反映(UpdateSceneBuffer()がシーン定数バッファへ書き込む).
	if (m_upDirectionLight) {
#if _DEBUG
		if (!m_IsTitlePresentation) { m_upDirectionLight->DrawDebugPanel(); }
#endif
		const DirectX::XMFLOAT4 light_direction{
			m_upDirectionLight->GetDirection().x,
			m_upDirectionLight->GetDirection().y,
			m_upDirectionLight->GetDirection().z,
			m_upDirectionLight->GetShadowBias() };
		const DirectX::XMFLOAT4 light_color{
			m_upDirectionLight->GetColor().x,
			m_upDirectionLight->GetColor().y,
			m_upDirectionLight->GetColor().z,
			0.0f };
		pDx12->SetLight(
			m_upDirectionLight->GetLightViewMatrix(),
			m_upDirectionLight->GetLightProjMatrix(),
			light_direction,
			light_color);
	}
}

void MainScene::UpdateStagePresentation()
{
	if (m_LevelPath.filename() != ASTRAL_STAGE_LEVEL_FILE || GameTime::IsPaused()) { return; }
	const float delta_time = GameTime::GetDeltaTime();
	if (!std::isfinite(delta_time) || delta_time <= 0.0f) { return; }
	m_AstralStageTime += delta_time;
	const float pulse = m_upBoss && m_upBoss->GetCurrentStateID() == BossState::eID::ParryReaction ? 1.0f : 0.0f;
	m_AstralStagePulse += (pulse - m_AstralStagePulse) * (1.0f - std::exp(-8.0f * delta_time));
	const float light = m_IsBuiltinFinisher && m_FinisherPhase != FinisherPhase::None ? 1.0f : 0.0f;
	m_AstralStageLight += (light - m_AstralStageLight) * (1.0f - std::exp(-1.8f * delta_time));
}

void MainScene::AttachReadyModels()
{
	// 非同期モデルロードの完了取り込み(CPUパース完了→メインスレッドでGPU接続).
	if (m_upAsyncModels)
	{
		auto attach_when_ready = [&](std::shared_ptr<AsyncModelRequest>& request, Character& owner, const char* label, Profiler::eTraceStage Stage) {
			if (!request || request->GetState() != eModelLoadState::CpuParsed) { return; }
			Profiler::TraceScope trace_attach{ Stage };

			std::shared_ptr<MMdlMesh> mesh = std::make_shared<MMdlMesh>(request->GetResource(), *m_spMmdlRenderer);
			if (&owner == m_upPlayer.get()) {
				if (MmdlActor* p_actor = mesh->GetActor()) { p_actor->PrepareAfterimages(); }
			}
			owner.AttachMesh(mesh);
			request->MarkGpuAttached();

			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogInfo(std::string("Async model ready: ") + label);
			}
		};

		attach_when_ready(m_PlayerModelRequest, *m_upPlayer, "player", Profiler::eTraceStage::AttachPlayer);
		attach_when_ready(m_BossModelRequest,   *m_upBoss,   "boss", Profiler::eTraceStage::AttachBoss);

		// 失敗した要求は1回だけログへ出す(DEBUG表示. ゲーム自体は継続).
		for (std::shared_ptr<AsyncModelRequest>* request : { &m_PlayerModelRequest, &m_BossModelRequest })
		{
			if (*request && (*request)->GetState() == eModelLoadState::Failed && !(*request)->IsFailureLogged())
			{
				(*request)->SetFailureLogged();
				if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
					p_debug_log->LogError("Async model load failed: " + (*request)->GetPath().generic_string()
						+ " / " + (*request)->GetError());
				}
			}
		}

	}
}

void MainScene::UpdateCombatHud(bool IsPaused)
{
	// UI Layoutランタイム: HUD要素へゲーム値(HP)を反映する.
	if (m_upUILayoutRuntime && m_upPlayer && m_upBoss) {
		UIHudSnapshot snapshot{};
		snapshot.PlayerHpRatio = m_upPlayer->GetHealth().IsAlive()
			? (m_upPlayer->GetHealth().GetHP() / std::max(m_upPlayer->GetHealth().GetMaxHP(), 1.0f)) : 0.0f;
		snapshot.BossHpRatio = m_upBoss->GetHealth().IsAlive()
			? (m_upBoss->GetHealth().GetHP() / std::max(m_upBoss->GetHealth().GetMaxHP(), 1.0f)) : 0.0f;
		float ui_delta_time = 0.0f;
		if (!IsPaused) {
			const float time_scale = GameTime::GetTimeScale();
			if (std::isfinite(time_scale) && time_scale > 0.0f) {
				// HP表示の追従時間は戦闘スローに合わせない.
				const float unscaled_delta_time = GameTime::GetDeltaTime() / time_scale;
				if (std::isfinite(unscaled_delta_time) && unscaled_delta_time > 0.0f) {
					ui_delta_time = unscaled_delta_time;
				}
			}
		}
		m_upUILayoutRuntime->BindGameValues(snapshot, ui_delta_time);

		const float current_ult = m_upPlayer->GetCurrentUltValue();
		const float max_ult = m_upPlayer->GetMaxUltValue();
		const bool valid_ult = std::isfinite(current_ult) && current_ult >= 0.0f && std::isfinite(max_ult) && max_ult > 0.0f;
		const bool ready = valid_ult && current_ult >= max_ult;
		DirectX12* p_hud_dx12 = ServiceLocator::Get<DirectX12>();
		const bool suppress_sparkle = m_IsGameOver || m_FinisherPhase != FinisherPhase::None ||
			(p_hud_dx12 && p_hud_dx12->IsRewindActive());
		if (!valid_ult || suppress_sparkle) {
			// 表示復帰を満タン到達として扱わない.
			m_IsUltReadySnapshotAvailable = false;
			m_IsUltReadyPreviousFrame = false;
			m_UltReadyElapsed = 0.0;
			m_IsUltBurstEnabled = false;
		}
		else if (!m_IsUltReadySnapshotAvailable || !ready) {
			m_IsUltReadySnapshotAvailable = true;
			m_IsUltReadyPreviousFrame = ready;
			m_UltReadyElapsed = 0.0;
			m_IsUltBurstEnabled = false;
		}
		else if (!m_IsUltReadyPreviousFrame) {
			m_IsUltReadyPreviousFrame = true;
			m_UltReadyElapsed = 0.0;
			m_IsUltBurstEnabled = true;
		}
		else if (ui_delta_time > 0.0f) {
			const double next_elapsed = m_UltReadyElapsed + static_cast<double>(ui_delta_time);
			if (std::isfinite(next_elapsed)) { m_UltReadyElapsed = next_elapsed; }
			if (m_UltReadyElapsed >= 1.0) { m_IsUltBurstEnabled = false; }
		}
	}
	else {
		m_IsUltReadySnapshotAvailable = false;
		m_IsUltReadyPreviousFrame = false;
		m_UltReadyElapsed = 0.0;
		m_IsUltBurstEnabled = false;
	}
}

void MainScene::UpdateSceneEffects(bool IsPaused, bool WasFinisherPlaying)
{
	if (!IsPaused) { UpdateStagePresentation(); }
	// カットシーン再生(Player/Boss更新後に呼び、カットシーン側のTransformを優先させる).
	// 撃破シーケンス中(Playing)は戦闘停止後も演出側の更新を継続させる.
	if (m_upCutScenePlayer && !IsPaused && (!m_IsGameOver || m_FinisherPhase == FinisherPhase::Playing)) {
		m_upCutScenePlayer->Update(GameTime::GetDeltaTime());
	}
	if (!WasFinisherPlaying && !IsPaused && m_IsBuiltinFinisher && m_FinisherPhase == FinisherPhase::Playing) {
		// 開始フレームはCameraManagerの更新後に作られるため、初回分だけ進める.
		if (CameraManager* p_cameras = ServiceLocator::Get<CameraManager>()) {
			if (p_cameras->GetActiveName() == "CutScene_BuiltinFinisher" && p_cameras->GetActive()) {
				UpdateBuiltinFinisherShake(m_upCutScenePlayer->GetElapsedTime());
				p_cameras->GetActive()->Update();
			}
		}
	}

	// カットシーンがTransformを書いた後に、撃破演出中のメッシュだけを進める.
	if (WasFinisherPlaying || (m_IsBuiltinFinisher && m_FinisherPhase == FinisherPhase::Playing)) {
		TickFinisherVisuals();
	}

	// パーティクル更新(一時停止・勝敗確定後は止める. 撃破演出中は見せる).
	if (m_upParticleSystem && !IsPaused && (!m_IsGameOver || m_FinisherPhase == FinisherPhase::Playing)) {
		m_upParticleSystem->Update(GameTime::GetDeltaTime());
	}
	if (m_upParticleSystem && !IsPaused && m_IsBuiltinFinisher && m_FinisherPhase == FinisherPhase::Completed) {
		// Editorで停止したエフェクトは、後続キューでも再開しない.
		if (m_upParticleSystem->GetLegacyFinisherEffects().IsStarted() &&
			!m_upParticleSystem->GetLegacyFinisherEffects().IsFinishTriggered()) {
			if (!m_upBoss || !m_upCutScenePlayer) {
				throw std::runtime_error("Builtin finisher Spark requires Boss and CutScenePlayer.");
			}
			const float cutscene_elapsed = m_upCutScenePlayer->GetElapsedTime();
			if (!std::isfinite(cutscene_elapsed) || !std::isfinite(m_BuiltinFinisherEndTime)) {
				throw std::runtime_error("Builtin finisher Spark completion time is invalid.");
			}
			const float finish_elapsed = (std::max)(m_BuiltinFinisherEndTime, cutscene_elapsed);
			if (!m_upParticleSystem->TriggerLegacyFinisherFinish(m_upBoss->GetPosition(), finish_elapsed)) {
				throw std::runtime_error("Builtin finisher Spark trigger rejected.");
			}
		}
		m_upParticleSystem->SetLegacyFinisherElapsed(static_cast<float>(m_BuiltinFinisherEndTime + m_ResultElapsed));
	}
}

#if _DEBUG
void MainScene::UpdateDebugInput()
{
	// F1でアニメーション調整シーンへ切り替える.
	if (Input::IsKeyDown(VK_F1)) {
		if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) {
			p_scene_manager->LoadScene(SceneManager::eList::AnimationTuning);
		}
	}

	// F7で撃破シーケンスを強制発動する(演出確認用デバッグキー).
	if (Input::IsKeyDown(VK_F7)) {
		DebugStartFinisherSequence();
	}

	// 実入力に触れず、ai_command.txtの移動軸を読む.
	{
		static int s_AiCommandPollFrame = 0;
		if (++s_AiCommandPollFrame % 10 == 0) // 毎フレームI/Oすると重いので10フレームに1回だけ確認する.
		{
			Profiler::TraceScope trace_ai_poll{ Profiler::eTraceStage::AiCommandPoll };
			if (VirtualPad* p_pad_for_ai = ServiceLocator::Get<VirtualPad>()) {
				const std::filesystem::path ai_command_path = "ai_command.txt";
				if (std::filesystem::exists(ai_command_path)) {
					std::ifstream ai_command_file(ai_command_path);
					float ai_x = 0.0f;
					float ai_y = 0.0f;
					if (ai_command_file >> ai_x >> ai_y) {
						p_pad_for_ai->SetDebugMoveOverride(DirectX::XMFLOAT2{ ai_x, ai_y });
					}
				}
				else {
					p_pad_for_ai->SetDebugMoveOverride(std::nullopt);
				}
			}
		}
	}


	// Game View・Scene Viewのパネル(カメラブロックより先に描画し、サイズ・ホバー状態を今フレーム分に更新する).
	GameView::Draw();
	EditorSceneView::Draw();
}

void MainScene::UpdateDebugWorld(bool IsPaused)
{
	// ECS動作確認サンプル(雑魚敵/Ragdoll移行前の最小構成. 本格移行は別タスク).
	static ECS::World s_EcsSampleWorld;
	static bool s_EcsInitialized = false;
	if (!s_EcsInitialized)
	{
		for (int i = 0; i < 3; ++i)
		{
			const ECS::Entity entity = s_EcsSampleWorld.CreateEntity();
			auto& transform = s_EcsSampleWorld.AddComponent<ECS::TransformComponent>(entity);
			transform.Position = { static_cast<float>(i), 0.0f, 0.0f };
			s_EcsSampleWorld.AddComponent<ECS::HealthComponent>(entity);
		}

		// 既存GameObjectからEntityを参照するブリッジサンプル.
		if (m_upPlayer) {
			m_upPlayer->SetEntityHandle(s_EcsSampleWorld.CreateEntity());
		}

		s_EcsSampleWorld.AddSystem("sample_move", [](ECS::World& world, float delta_time) {
			world.ForEach<ECS::TransformComponent>([delta_time](const ECS::Entity&, ECS::TransformComponent& transform) {
				transform.Position.x += 0.5f * delta_time;
			});
		});

		s_EcsInitialized = true;

		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogInfo("ECS sample: entities=" + std::to_string(s_EcsSampleWorld.GetAliveEntityCount())
				+ " componentTypes=" + std::to_string(s_EcsSampleWorld.GetComponentTypeCount())
				+ " systems=" + std::to_string(s_EcsSampleWorld.GetSystemCount()));
		}
	}

	if (!IsPaused && !m_IsGameOver) {
		s_EcsSampleWorld.RunSystems(GameTime::GetDeltaTime());
		s_EcsSampleWorld.FlushDestroyed();
	}
}

void MainScene::UpdateDebugTools()
{
	// テキスト入力中はレイアウト切替を受け付けない.
	if (!ImGui::GetIO().WantTextInput && (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) {
		if (Input::IsKeyDown('1')) { ApplyLayoutPreset(LayoutPreset::Default); }
		if (Input::IsKeyDown('2')) { ApplyLayoutPreset(LayoutPreset::Game); }
	}
	if (ImGui::BeginMainMenuBar()) {
		if (ImGui::BeginMenu(IMGUI_JP("ウィンドウ"))) {
			ImGui::SeparatorText(IMGUI_JP("システム"));
			ImGui::MenuItem(IMGUI_JP("プロファイラー"), nullptr, &Profiler::Instance().OpenRef());
			ImGui::MenuItem(IMGUI_JP("コンソール"),  nullptr, &DebugConsole::OpenRef());
			ImGui::MenuItem(IMGUI_JP("プレイテスト記録"), nullptr, &PlaytestRecorder::Instance().OpenRef());

			ImGui::SeparatorText(IMGUI_JP("表示"));
			ImGui::MenuItem(IMGUI_JP("ゲームビュー"),   nullptr, &GameView::OpenRef());
			ImGui::MenuItem(IMGUI_JP("シーンビュー"),  nullptr, &EditorSceneView::OpenRef());
			if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) { ImGui::MenuItem(IMGUI_JP("シーン切り替え"), nullptr, &p_scene_manager->ScenePanelOpenRef()); }
			ImGui::MenuItem(IMGUI_JP("描画デモ"), nullptr, &m_IsRenderingDemosVisible);

			ImGui::SeparatorText(IMGUI_JP("戦闘"));
			if (m_upCombatTuningEditor) { ImGui::MenuItem(IMGUI_JP("戦闘調整エディター"), nullptr, &m_upCombatTuningEditor->OpenRef()); }
			ImGui::MenuItem(IMGUI_JP("戦闘デバッグHUD"), nullptr, &CombatDebugHud::OpenRef());
			ImGui::MenuItem(IMGUI_JP("プレイヤーの移動設定"), nullptr, &m_IsLocomotionOpen);
			ImGui::MenuItem(IMGUI_JP("当たり判定の表示"), nullptr, &m_IsColliderDebugVisible);

			ImGui::SeparatorText(IMGUI_JP("ステージ"));
			if (m_upLevelEditor) { ImGui::MenuItem(IMGUI_JP("レベルエディター"), nullptr, &m_upLevelEditor->OpenRef()); }

			ImGui::SeparatorText(IMGUI_JP("音声・エフェクト"));
			if (m_upSoundEventEditor) { ImGui::MenuItem(IMGUI_JP("効果音エディター"), nullptr, &m_upSoundEventEditor->OpenRef()); }
			if (m_upParticleEditor)   { ImGui::MenuItem(IMGUI_JP("パーティクルエディター"),    nullptr, &m_upParticleEditor->OpenRef()); }

			ImGui::SeparatorText(IMGUI_JP("演出"));
			if (m_upCutSceneEditor) { ImGui::MenuItem(IMGUI_JP("カットシーンエディター"), nullptr, &m_upCutSceneEditor->OpenRef()); }

			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu(IMGUI_JP("レイアウト"))) {
			if (ImGui::MenuItem(IMGUI_JP("既定"), "Ctrl+1", m_LayoutPreset == LayoutPreset::Default)) { ApplyLayoutPreset(LayoutPreset::Default); }
			if (ImGui::MenuItem(IMGUI_JP("プレイ用"), "Ctrl+2", m_LayoutPreset == LayoutPreset::Game)) { ApplyLayoutPreset(LayoutPreset::Game); }
			ImGui::Separator();
			if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) {
				if (ImGui::MenuItem(IMGUI_JP("アクションタイムライン"), "F3")) {
					p_scene_manager->LoadScene(SceneManager::eList::AnimationTuning);
				}
			}
			ImGui::EndMenu();
		}
		ImGui::EndMainMenuBar();
	}

	// カットシーン編集ツールとテスト再生(デバッグ用ImGui).
	if (m_upCutSceneEditor) {
		m_upCutSceneEditor->Draw();

		if (m_upCutScenePlayer && m_upCutScenePlayer->IsPlaying()) {
			ImGui::Begin(IMGUI_JP("カットシーン再生###Cut Scene Player"), nullptr, ImGuiWindowFlags_AlwaysAutoResize);
			ImGui::Text(IMGUI_JP("再生中: %.2f秒"), m_upCutScenePlayer->GetElapsedTime());
			if (ImGui::Button(IMGUI_JP("強制停止"))) {
				m_upCutScenePlayer->Stop();
				if (auto* p_post_process = ServiceLocator::Get<PostProcessPipeline>()) { p_post_process->ClearFinisherImpact(); }
			}
			ImGui::End();
		}
	}

	// レベルシーン編集ツール(デバッグ用ImGui).
	if (m_upLevelEditor) {
		m_upLevelEditor->Draw();
	}

	// Combat調整ツール(デバッグ用ImGui).
	if (m_upCombatTuningEditor) {
		m_upCombatTuningEditor->Draw();
	}

	// デバッグコンソールへのカスタムコマンド登録(コンソール実体は最初のDrawで生成されるため1度だけ).
	static bool s_CustomCommandsRegistered = false;
	if (!s_CustomCommandsRegistered) {
		if (DebugConsole* p_console = ServiceLocator::Get<DebugConsole>()) {
			s_CustomCommandsRegistered = true;

			// カメラ感度を変更してSettings.jsonへ永続化する(再起動後も復元される).
			p_console->RegisterCommand("cam_speed", [](const DebugConsole::CommandArgs& Args) {
				if (Args.size() < 2) { return; }
				CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>();
				ThirdPersonCamera* p_camera = p_camera_manager
					? dynamic_cast<ThirdPersonCamera*>(p_camera_manager->Find("Third")) : nullptr;
				if (!p_camera) { return; }
				const float speed = static_cast<float>(std::atof(Args[1].c_str()));
				if (speed <= 0.0f) { return; }
				p_camera->SetMouseRotationSpeed(speed);
				SettingsManager::Instance().Set("camera.mouse_rotation_speed", speed);
				SettingsManager::Instance().Save();
			});
			p_console->RegisterCommand("cam_distance", [](const DebugConsole::CommandArgs& Args) {
				if (Args.size() < 2) { return; }
				CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>();
				ThirdPersonCamera* p_camera = p_camera_manager
					? dynamic_cast<ThirdPersonCamera*>(p_camera_manager->Find("Third")) : nullptr;
				if (!p_camera) { return; }
				const float distance = static_cast<float>(std::atof(Args[1].c_str()));
				if (distance >= 2.0f && distance <= 30.0f) { p_camera->SetDistance(distance); }
			});

			// 言語切替(lang ja / lang en. ダミー翻訳デモ用).
			p_console->RegisterCommand("lang", [](const DebugConsole::CommandArgs& Args) {
				if (Args.size() < 2) { return; }
				LocalizationTable::Instance().SetLanguage(Args[1]);
			});

			// AI/自動テスト用の移動軸上書き(ai_move <x> <y>. 例: 右ストレイフ固定=ai_move 1 0).
			// 実キーボードの合成入力(フォーカス依存で不安定)を介さず、確実に一定方向へ動かし続けられる.
			p_console->RegisterCommand("ai_move", [](const DebugConsole::CommandArgs& Args) {
				if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
					if (Args.size() < 3) { return; }
					const float x = static_cast<float>(std::atof(Args[1].c_str()));
					const float y = static_cast<float>(std::atof(Args[2].c_str()));
					p_pad->SetDebugMoveOverride(DirectX::XMFLOAT2{ x, y });
				}
			});

			// ai_move上書きの解除(実キーボード入力へ戻す).
			p_console->RegisterCommand("ai_stop", [](const DebugConsole::CommandArgs&) {
				if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
					p_pad->SetDebugMoveOverride(std::nullopt);
				}
			});
			p_console->RegisterCommand("foot_ik", [](const DebugConsole::CommandArgs& Args) {
				if (Args.size() < 2) { return; }
				if (Player* p_player = ServiceLocator::Get<Player>()) {
					p_player->SetFootIKDebugEnabled(Args[1] != "0");
				}
			});

			// マウスカーソルトラッキング(中央固定・非表示)の有効/無効切替(既定は無効).
			// 実プレイでマウス視点操作を確認したい時だけ"cursor_track 1"で有効化する.
			p_console->RegisterCommand("cursor_track", [](const DebugConsole::CommandArgs& Args) {
				if (Args.size() < 2) { return; }
				ThirdPersonCamera::SetCursorTrackingEnabled(std::atoi(Args[1].c_str()) != 0);
			});
		}
	}

	// パーティクル編集ツール(デバッグ用ImGui).
	if (m_upParticleEditor) {
		m_upParticleEditor->Draw();
	}

	// Sound Event編集ツール(デバッグ用ImGui).
	if (m_upSoundEventEditor) {
		m_upSoundEventEditor->Draw();
	}

	// Playtest Recorder(F9で記録開始/停止. 入力/State/HP/カメラをCSV保存するデバッグ用).
	if (Input::IsKeyDown(VK_F9)) {
		PlaytestRecorder::Instance().Toggle();
		PlaytestRecorder::Instance().OpenRef() = true;
	}
	PlaytestRecorder::Instance().Tick();
	PlaytestRecorder::Instance().DrawImGui();

	// 勝敗確定後だと分かる表示(デバッグ用ImGui. 巻き戻り再生中は演出を見せるため隠す).
	DirectX12* p_dx12_for_result = ServiceLocator::Get<DirectX12>();
	const bool is_rewind_playing = p_dx12_for_result && p_dx12_for_result->IsRewindActive();
	if (m_IsGameOver && !is_rewind_playing && m_FinisherPhase != FinisherPhase::Playing) {
		ImGui::Begin("Game Result", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
		ImGui::TextUnformatted(m_IsPlayerWinner ? "WIN" : "LOSE");
		ImGui::End();
	}

	// 戦闘状態一括表示(HP/State/コンボ/必殺ゲージ/TimeScale/コライダー有効状態).
	CombatDebugHud::Draw(m_upPlayer.get(), m_upBoss.get());

	// 走り速度の確認用(移動速度・自動/手動・現在倍率. 再生倍率の変更はRunだけに影響する).
	if (m_IsLocomotionOpen) {
		if (Player* p_locomotion_player = ServiceLocator::Get<Player>()) {
			if (ImGui::Begin("Player Locomotion", &m_IsLocomotionOpen, ImGuiWindowFlags_AlwaysAutoResize)) {
				float run_speed = p_locomotion_player->GetRunMoveSpeed();
				if (ImGui::SliderFloat("Move Speed", &run_speed, 0.0f, 16.0f)) {
					p_locomotion_player->SetRunMoveSpeed(run_speed);
				}
				bool auto_anim = p_locomotion_player->IsRunAutoAnimSpeed();
				if (ImGui::Checkbox("Auto animation speed", &auto_anim)) {
					p_locomotion_player->SetRunAutoAnimSpeed(auto_anim);
				}
				float manual_speed = p_locomotion_player->GetRunManualAnimSpeed();
				ImGui::BeginDisabled(auto_anim);
				if (ImGui::SliderFloat("Manual speed", &manual_speed, 0.1f, 3.0f)) {
					p_locomotion_player->SetRunManualAnimSpeed(manual_speed);
				}
				ImGui::EndDisabled();
				ImGui::Text("Run playback: %.2fx", static_cast<double>(p_locomotion_player->GetDebugRunAnimSpeed()));
			}
			ImGui::End();
		}
	}
}
#endif

// 必殺ヒットの成立判定と瀕死時のゲージ充填.
void MainScene::TickFinisherSequence()
{
	if (!m_upPlayer || !m_upBoss) { return; }

	if (m_FinisherPhase == FinisherPhase::None && !m_IsGameOver && !GameTime::IsPaused())
	{
		// 成立判定: 今回の更新でBossが受理したPlayerの攻撃が、ゲージMAX中の必殺技なら撃破成立.
		// HP減少では判定しない(Bossのダメージ下限中でも成立させるため).
		if (m_upBoss->HasAcceptedHitFromCurrentAttack(*m_upPlayer) &&
			m_upPlayer->GetCurrentStateID() == PlayerState::eID::SpecialMove &&
			m_upPlayer->GetCurrentUltValue() >= m_upPlayer->GetMaxUltValue()) {
			BeginFinisherSequence();
			return;
		}

		// ボスHPが20%以下の間、空から約2秒で満タンになる速度で充填する.
		constexpr float GAUGE_BOOST_HP_RATIO = 0.2f;
		constexpr float GAUGE_BOOST_RATE     = 0.5f;
		const auto& boss_health = m_upBoss->GetHealth();
		const float delta_time = GameTime::GetDeltaTime();
		if (m_upPlayer->GetHealth().IsAlive() && boss_health.IsAlive() &&
			boss_health.GetHP() <= boss_health.GetMaxHP() * GAUGE_BOOST_HP_RATIO &&
			std::isfinite(delta_time) && delta_time > 0.0f) {
			m_upPlayer->ChargeUltByRatio(GAUGE_BOOST_RATE * delta_time);
		}
	}
}

// 登録済みFinisher.jsonが無い時の内蔵演出.
bool MainScene::TryPlayBuiltinFinisher()
{
	static_assert(sizeof(m_FinisherBurstTimes) / sizeof(m_FinisherBurstTimes[0]) == FinisherChoreography::BURST_COUNT);
#if _DEBUG
	// 0=従来フォールバック, 1/未設定=内蔵, それ以外=内蔵を無効化(Releaseでは無視).
	char override_text[16]{};
	const DWORD override_length = GetEnvironmentVariableA("SENZAN_BUILTIN_FINISHER", override_text, sizeof(override_text));
	if (override_length >= sizeof(override_text)) {
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogInfo("SENZAN_BUILTIN_FINISHER ignored (value too long)");
		}
		return false;
	}
	if (override_length > 0) {
		if (std::strcmp(override_text, "0") == 0) { return false; }
		if (std::strcmp(override_text, "1") != 0) {
			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogInfo(std::string("SENZAN_BUILTIN_FINISHER ignored: ") + override_text);
			}
			return false;
		}
	}

	// 同じカットシーンでVFXだけOFF/ON比較するための切替. 既定はON.
	m_IsFinisherSlashEnabled = true;
	char slash_text[16]{};
	const DWORD slash_length = GetEnvironmentVariableA("SENZAN_FINISHER_SLASH", slash_text, sizeof(slash_text));
	if (slash_length >= sizeof(slash_text)) {
		m_IsFinisherSlashEnabled = false;
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogWarning("SENZAN_FINISHER_SLASH ignored (value too long)");
		}
	}
	else if (slash_length > 0) {
		if (std::strcmp(slash_text, "0") == 0) {
			m_IsFinisherSlashEnabled = false;
		}
		else if (std::strcmp(slash_text, "1") != 0) {
			m_IsFinisherSlashEnabled = false;
			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogWarning(std::string("SENZAN_FINISHER_SLASH ignored: ") + slash_text);
			}
		}
	}

	// 同じカットシーンでBossリアクションだけOFF/ON比較するための切替. 既定はON.
	m_IsFinisherBossReactionEnabled = true;
	char reaction_text[16]{};
	const DWORD reaction_length = GetEnvironmentVariableA("SENZAN_FINISHER_BOSS_REACTION", reaction_text, sizeof(reaction_text));
	if (reaction_length >= sizeof(reaction_text)) {
		m_IsFinisherBossReactionEnabled = false;
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogWarning("SENZAN_FINISHER_BOSS_REACTION ignored (value too long)");
		}
	}
	else if (reaction_length > 0) {
		if (std::strcmp(reaction_text, "0") == 0) {
			m_IsFinisherBossReactionEnabled = false;
		}
		else if (std::strcmp(reaction_text, "1") != 0) {
			m_IsFinisherBossReactionEnabled = false;
			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogWarning(std::string("SENZAN_FINISHER_BOSS_REACTION ignored: ") + reaction_text);
			}
		}
	}
#endif

	if (!m_upPlayer || !m_upBoss || !m_upCutScenePlayer) { return false; }
	if (m_upPlayer->GetCurrentStateID() != PlayerState::eID::SpecialMove) { return false; }

	const float current_seconds = m_upPlayer->GetCurrentAnimationSeconds();
	const float clip_end_seconds = m_upPlayer->GetCurrentAnimationDurationSeconds();
	const float playback_speed = m_upPlayer->GetAnimPlaybackSpeed();
	if (!std::isfinite(current_seconds) || !std::isfinite(clip_end_seconds) || !std::isfinite(playback_speed)) { return false; }
	if (current_seconds < 0.0f || playback_speed <= 0.0f || clip_end_seconds <= current_seconds) { return false; }

	const Transform& player_transform = m_upPlayer->GetTransform();
	const Transform& boss_transform = m_upBoss->GetTransform();
	const DirectX::XMFLOAT4 player_sphere = m_upPlayer->GetBodyFramingSphere();
	const DirectX::XMFLOAT4 boss_sphere = m_upBoss->GetBodyFramingSphere();

	const auto is_finite3 = [](const DirectX::XMFLOAT3& Value) {
		return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z);
	};
	const auto is_finite4 = [](const DirectX::XMFLOAT4& Value) {
		return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z) && std::isfinite(Value.w);
	};
	if (!is_finite3(player_transform.Position) || !is_finite3(player_transform.Rotation) || !is_finite3(player_transform.Scale)) { return false; }
	if (!is_finite3(boss_transform.Position) || !is_finite3(boss_transform.Rotation) || !is_finite3(boss_transform.Scale)) { return false; }
	if (!is_finite4(player_sphere) || !is_finite4(boss_sphere)) { return false; }

	// 既存SkinMeshトラックは単一Scaleを使うため、非一様スケールはここで弾く.
	const DirectX::XMFLOAT3& player_scale = player_transform.Scale;
	if (!(player_scale.x > 0.0f) || !(player_scale.y > 0.0f) || !(player_scale.z > 0.0f)) { return false; }
	const float scale_tolerance = 1.0e-4f * player_scale.x;
	if (std::fabs(player_scale.y - player_scale.x) > scale_tolerance ||
		std::fabs(player_scale.z - player_scale.x) > scale_tolerance) { return false; }

	FinisherChoreography::Snapshot snapshot{};
	snapshot.Player = player_transform;
	snapshot.PlayerSphere = player_sphere;
	snapshot.Boss = boss_transform;
	snapshot.BossSphere = boss_sphere;
	snapshot.FinalSlashTime = FinisherChoreography::FINAL_SLASH_TIME;
	snapshot.BurstCount = FinisherChoreography::MakeBurstTimes(snapshot.BurstTimes);
	CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>();
	CameraBase* p_active_camera = p_camera_manager ? p_camera_manager->GetActive() : nullptr;
	if (!p_active_camera) { return false; }
	DirectX::XMFLOAT4X4 projection{};
	DirectX::XMStoreFloat4x4(&projection, p_active_camera->GetProjMatrix());
	snapshot.CameraAspect = projection._22 / projection._11;
	if (!std::isfinite(snapshot.CameraAspect) || !(snapshot.CameraAspect > 0.0f)) { return false; }

	CutSceneEvent builtin_event;
	if (!FinisherChoreography::Build(snapshot, builtin_event)) { return false; }

	// 障害物へ入る斬撃ルートだけ、発動時に選び直す.
	bool is_static_route_enabled = true;
#if _DEBUG
	char static_route_text[16]{};
	const DWORD static_route_length = GetEnvironmentVariableA("SENZAN_FINISHER_STATIC_ROUTE", static_route_text, sizeof(static_route_text));
	if (static_route_length >= sizeof(static_route_text)) {
		is_static_route_enabled = false;
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogWarning("SENZAN_FINISHER_STATIC_ROUTE ignored (value too long)");
		}
	}
	else if (static_route_length > 0) {
		if (std::strcmp(static_route_text, "0") == 0) {
			is_static_route_enabled = false;
		}
		else if (std::strcmp(static_route_text, "1") != 0) {
			is_static_route_enabled = false;
			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogWarning(std::string("SENZAN_FINISHER_STATIC_ROUTE ignored: ") + static_route_text);
			}
		}
	}
#endif

	if (is_static_route_enabled) {
		if (!m_LevelPrimitiveInstances.empty()) {
			// プリミティブは三角形を持たないため、ここで安全と断言しない.
			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogWarning("Builtin finisher: static clearance skipped (level primitives present)");
			}
		}
		else {
			std::vector<std::array<DirectX::XMFLOAT3, 3>> static_triangles;
			for (const std::unique_ptr<MstcActor>& actor : m_LevelActors) {
				if (actor) { actor->AppendWorldTriangles(static_triangles); }
			}

			if (!FinisherChoreography::FitStaticClearance(snapshot, static_triangles, builtin_event)) {
				// 固定候補がすべて塞がっていれば元の振付を残す.
				if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
					p_debug_log->LogWarning("Builtin finisher: no static-clear strike route, baseline kept");
				}
			}
		}
	}

	if (!m_upCutScenePlayer->PlayEvent(builtin_event, [this]() { NotifyFinisherCutsceneFinished(); }, FinisherChoreography::FOV_Y_DEGREES)) {
		m_IsBuiltinFinisher = false;
		m_NextFinisherEffectIndex = 0;
		m_FinisherBurstCount = 0;
		for (float& burst_time : m_FinisherBurstTimes) { burst_time = 0.0f; }
		m_FinisherFinalSlashTime = 0.0f;
		m_IsFinisherFinalPose = false;
		m_FinisherEffectCenter = { 0.0f, 0.0f, 0.0f };
		m_FinisherBossReactionStage = 0;
		m_BuiltinFinisherEndTime = 0.0f;
		return false;
	}

	m_IsBuiltinFinisher = true;
	m_NextFinisherEffectIndex = 0;
	m_FinisherBurstCount = snapshot.BurstCount;
	for (int i = 0; i < m_FinisherBurstCount; ++i) {
		m_FinisherBurstTimes[i] = snapshot.BurstTimes[i];
	}
	m_FinisherFinalSlashTime = snapshot.FinalSlashTime;
	m_IsFinisherFinalPose = false;
	m_FinisherEffectCenter = { boss_sphere.x, boss_sphere.y, boss_sphere.z };
	m_BuiltinFinisherEndTime = builtin_event.TotalDuration;
	if (!m_upParticleSystem || !m_upParticleSystem->StartLegacyFinisherEffects(
		snapshot.Player.Position, std::fabs(snapshot.Boss.Scale.y) / 7.0f)) {
		throw std::runtime_error("Builtin finisher legacy effect start rejected.");
	}
	m_upPlayer->PlayNamedClip("player_attack3");
	m_upPlayer->SetAnimationLooping(false);
	m_upPlayer->SetAnimPlaybackSpeed(3.0f);
	m_upPlayer->SetCurrentFrame(0.624f * 30.0f);

	bool is_afterimages_enabled = true;
#if _DEBUG
	char afterimages_text[16]{};
	SetLastError(ERROR_SUCCESS);
	const DWORD afterimages_length = GetEnvironmentVariableA("SENZAN_FINISHER_AFTERIMAGES", afterimages_text, sizeof(afterimages_text));
	if (afterimages_length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) {}
	else if (afterimages_length == 1 && (afterimages_text[0] == '0' || afterimages_text[0] == '1')) {
		is_afterimages_enabled = afterimages_text[0] == '1';
	}
	else {
		is_afterimages_enabled = false;
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			if (afterimages_length >= sizeof(afterimages_text)) {
				p_debug_log->LogWarning("SENZAN_FINISHER_AFTERIMAGES ignored (value too long)");
			}
			else {
				p_debug_log->LogWarning(std::string("SENZAN_FINISHER_AFTERIMAGES ignored: ") + afterimages_text);
			}
		}
	}
#endif
	if (is_afterimages_enabled) { m_upPlayer->StartFinisherAfterimages(builtin_event.TotalDuration); }

	PlayBuiltinBossReaction(false);
	return true;
}

// 内蔵撃破演出中のBossをメッシュだけで反応させる(State/AI/ラグドールは動かさない).
void MainScene::PlayBuiltinBossReaction(bool IsFinal)
{
	if (!m_IsFinisherBossReactionEnabled) { return; }
	if (!m_upBoss) { return; }
	if (m_FinisherBossReactionStage >= 2) { return; }
	if (!IsFinal && m_FinisherBossReactionStage == 1) { return; }

	m_FinisherBossReactionStage = IsFinal ? 2 : 1;
	m_upBoss->PlayNamedClip(IsFinal ? "boss_die" : "boss_take_damage");
	m_upBoss->SetAnimationLooping(false);
	m_upBoss->SetAnimPlaybackSpeed(1.0f);

	if (!IsFinal || !m_upCutScenePlayer) { return; }

	// boss_dieは尺が長いため、残りの演出時間に収まる速度で最後まで見せる.
	const float clip_seconds = m_upBoss->GetCurrentAnimationDurationSeconds();
	if (!std::isfinite(clip_seconds) || !(clip_seconds > 0.0f)) { return; }

	constexpr float SETTLE_SECONDS = 0.25f;
	const float remaining_budget = m_BuiltinFinisherEndTime - m_upCutScenePlayer->GetElapsedTime() - SETTLE_SECONDS;
	if (!std::isfinite(remaining_budget) || !(remaining_budget > 0.0f)) {
		// 残りが無い場合は最終姿勢だけ見せる(ActionFrameは30fps換算).
		m_upBoss->SetCurrentFrame(clip_seconds * 30.0f);
		return;
	}

	const float playback_rate = clip_seconds / remaining_budget;
	if (!std::isfinite(playback_rate) || !(playback_rate > 0.0f)) {
		m_upBoss->SetCurrentFrame(clip_seconds * 30.0f);
		return;
	}
	m_upBoss->SetAnimPlaybackSpeed(playback_rate);
}

// 撃破成立: 戦闘/AI停止+撃破イベント発行+演出開始フック.
void MainScene::BeginFinisherSequence()
{
	if (m_FinisherPhase != FinisherPhase::None) { return; }
	if (m_upPlayer) {
		m_upPlayer->ConsumeFinisherUlt(PlayerAccess::FinisherKey{});
		m_upPlayer->ClearJustDodgeAfterimages();
		m_upPlayer->ClearJustDodgeCounterEffect();
	}

	m_IsBuiltinFinisher = false;
	m_NextFinisherShakeIndex = -1;
	m_NextFinisherEffectIndex = 0;
	m_FinisherBurstCount = 0;
	for (float& burst_time : m_FinisherBurstTimes) { burst_time = 0.0f; }
	m_FinisherEffectCenter = { 0.0f, 0.0f, 0.0f };
	m_IsFinisherAnimationFallback = false;
	m_FinisherFallbackClipEnd = 0.0f;
	m_FinisherBossReactionStage = 0;
	m_BuiltinFinisherEndTime = 0.0f;
	m_FinisherFinalSlashTime = 0.0f;
	m_IsFinisherFinalPose = false;

	m_FinisherPhase  = FinisherPhase::Playing;
	m_IsPlayerWinner = true;
	m_IsGameOver     = true; // 既存ガードでPlayer/Boss/パーティクルの通常更新を停止させる.

	// 演出中は戦闘判定を落とす(Stateは変えず、コライダーだけ無効化する).
	if (m_upPlayer) {
		m_upPlayer->SetAttackColliderActive(false);
		m_upPlayer->SetParryColliderActive(false);
		m_upPlayer->SetDamageColliderActive(false);
		m_upPlayer->SetBodyColliderActive(false);
	}
	if (m_upBoss) {
		m_upBoss->SetAttackColliderActive(false);
		m_upBoss->SetDamageColliderActive(false);
		m_upBoss->SetBodyColliderActive(false);
	}

	// 撃破成立: Boss HPを下限無視で0へ.
	if (m_upBoss) {
		m_upBoss->ForceKill();
	}

	// 撃破成立イベント(EventBus購読者へ通知).
	if (EventBus* p_event_bus = ServiceLocator::Get<EventBus>()) {
		if (m_upBoss) { p_event_bus->Publish(BossDefeatedEvent{ m_upBoss.get() }); }
	}

	// 演出開始フック: カットシーン"Finisher"を再生し、完了時にNotifyFinisherCutsceneFinished()
	// を呼んでもらう。カットシーン未登録の場合は現在の必殺クリップを最後まで見せる.
	// 古いトラックが残っていても演出中にTransformを書き込まないよう、先に止める(GPUリソースは保持).
	if (m_upCutScenePlayer) { m_upCutScenePlayer->Stop(); }
	if (m_upCutScenePlayer && m_upCutScenePlayer->Play("Finisher", [this]() { NotifyFinisherCutsceneFinished(); })) {
		return; // 再生開始. 完了通知を待つ.
	}

	// 登録済みタイムラインが無い場合は内蔵の撃破演出を試す(失敗時だけ従来のフォールバックへ).
	if (TryPlayBuiltinFinisher()) {
		return;
	}

	// 登録済みタイムラインが無い場合のフォールバック: 現在の必殺クリップを等速のまま終端まで進める.
	// クリップや時間はリセットしない(タイマー3.6秒で推測しない).
	if (m_upPlayer) {
		const float current_seconds = m_upPlayer->GetCurrentAnimationSeconds();
		const float clip_end_seconds = m_upPlayer->GetCurrentAnimationDurationSeconds();
		const float playback_speed = m_upPlayer->GetAnimPlaybackSpeed();
		if (m_upPlayer->GetCurrentStateID() == PlayerState::eID::SpecialMove &&
			std::isfinite(clip_end_seconds) && clip_end_seconds > 0.0f &&
			std::isfinite(current_seconds) && current_seconds >= 0.0f &&
			std::isfinite(playback_speed) && playback_speed > 0.0f &&
			current_seconds < clip_end_seconds) {
			m_upPlayer->SetAnimationLooping(false);
			m_IsFinisherAnimationFallback = true;
			m_FinisherFallbackClipEnd = clip_end_seconds;
			return;
		}
	}

	NotifyFinisherCutsceneFinished();
}

// 【演出完了通知API】カットシーン側から呼ばれる(完了→状態区切りとして次状態へ).
void MainScene::NotifyFinisherCutsceneFinished()
{
	if (m_FinisherPhase != FinisherPhase::Playing) { return; }
	if (auto* p_post_process = ServiceLocator::Get<PostProcessPipeline>()) { p_post_process->ClearFinisherImpact(); }
	if (m_upPlayer) { m_upPlayer->ClearJustDodgeAfterimages(); }

	// 内蔵演出だけは終了時のカメラを残す(通常カメラへ戻すと決め姿がBossの背後に隠れるため).
	if (m_IsBuiltinFinisher) {
		CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>();
		CameraBase* p_movie_camera = p_camera_manager ? p_camera_manager->Find("CutScene_BuiltinFinisher") : nullptr;
		if (p_movie_camera) {
			CameraKeyframe result_keyframe{};
			result_keyframe.Position = p_movie_camera->GetPosition();
			result_keyframe.Look     = p_movie_camera->GetLook();
			result_keyframe.FovY     = p_movie_camera->GetFovY();
			result_keyframe.Duration = 0.0f;

			auto up_result_camera = std::make_unique<KeyframeCamera>(
				std::vector<CameraKeyframe>{ result_keyframe }, false, std::function<void()>{});
			CameraBase* p_result_camera = up_result_camera.get();

			DirectX::XMFLOAT4X4 movie_projection{};
			DirectX::XMStoreFloat4x4(&movie_projection, p_movie_camera->GetProjMatrix());
			const float aspect = movie_projection._22 / movie_projection._11;
			if (std::isfinite(aspect) && aspect > 0.0f) {
				p_result_camera->SetAspect(aspect);
			}
			p_result_camera->UpdateViewProjection();

			p_camera_manager->Register("FinisherResult", std::move(up_result_camera));
			p_camera_manager->SetActive("FinisherResult");
		}
	}

	// 完了: 以降は既存のWIN表示(Game Result)等の後続処理へ流れる.
	m_FinisherPhase = FinisherPhase::Completed;
	m_IsFinisherAnimationFallback = false;
	m_FinisherFallbackClipEnd = 0.0f;
}

void MainScene::UpdateBuiltinFinisherShake(float Elapsed)
{
	CameraManager* p_cameras = ServiceLocator::Get<CameraManager>();
	if (!p_cameras || p_cameras->GetActiveName() != "CutScene_BuiltinFinisher" ||
		!p_cameras->GetActive() || !m_upPlayer || !std::isfinite(Elapsed) || Elapsed < 0.0f) { return; }
	const float delta = GameTime::GetDeltaTime();
	const float scale = std::fabs(m_upPlayer->GetTransform().Scale.y) / 3.0f;
	if (!std::isfinite(delta) || delta < 0.0f || !std::isfinite(scale) || scale <= 0.0f) { return; }

	float end_time = -1.0f;
	if (m_NextFinisherShakeIndex < 0) {
		end_time = 0.2f;
		m_NextFinisherShakeIndex = 0;
	}
	while (m_NextFinisherShakeIndex < m_FinisherBurstCount &&
		Elapsed >= m_FinisherBurstTimes[m_NextFinisherShakeIndex]) {
		const bool is_final = m_NextFinisherShakeIndex == m_FinisherBurstCount - 1;
		end_time = m_FinisherBurstTimes[m_NextFinisherShakeIndex] + (is_final ? 0.4f : 0.1f);
		++m_NextFinisherShakeIndex;
	}
	if (end_time > Elapsed) {
		// CameraBaseは描画前にdeltaを進めるため、現在時刻の残りに戻す.
		const float duration = end_time - Elapsed + delta;
		p_cameras->GetActive()->ShakeIndependent(duration * scale, duration);
	}
}

// 撃破演出中の見た目だけを進める. Player/BossのState更新は呼ばない(攻撃・ヒット処理を再開させないため).
void MainScene::TickFinisherVisuals()
{
	if (GameTime::IsPaused()) { return; }

	// 内蔵演出のバースト消費. CutScenePlayerの経過時間だけを使い、別の時計は持たない.
	if (m_IsBuiltinFinisher && m_upCutScenePlayer) {
		ParticleSystem* p_particles = ServiceLocator::Get<ParticleSystem>();
		const float elapsed = m_upCutScenePlayer->GetElapsedTime();
		if (p_particles) { p_particles->SetLegacyFinisherElapsed(elapsed); }
		bool emit_afterimages = elapsed >= 0.0f && elapsed < m_FinisherBurstTimes[0];
		for (int i = 1; i < FinisherChoreography::RUSH_STRIKE_COUNT; ++i) {
			if (elapsed >= m_FinisherBurstTimes[i - 1] + FinisherChoreography::ARRIVAL_HOLD_SECONDS &&
				elapsed < m_FinisherBurstTimes[i]) {
				emit_afterimages = true;
			}
		}
		if (m_upPlayer) { m_upPlayer->SetFinisherAfterimageEmission(emit_afterimages); }
		const float rush_end = m_FinisherBurstTimes[FinisherChoreography::RUSH_STRIKE_COUNT - 1];
		if (elapsed >= m_FinisherFinalSlashTime) {
			if (!m_IsFinisherFinalPose) {
				m_upPlayer->PlayNamedClip("player_special_move3");
				m_upPlayer->SetAnimationLooping(false);
				m_upPlayer->SetAnimPlaybackSpeed(3.0f);
				m_IsFinisherFinalPose = true;
			}
			const float final_clip_seconds = m_upPlayer->GetCurrentAnimationDurationSeconds();
			if (std::isfinite(final_clip_seconds) && final_clip_seconds > 0.0f) {
				const float clip_seconds = std::min((elapsed - m_FinisherFinalSlashTime) * 3.0f, final_clip_seconds);
				m_upPlayer->SetCurrentFrame(clip_seconds * 30.0f);
			}
		}
		else {
			const float clip_seconds = 0.624f + std::fmod(
				std::min(elapsed, rush_end) * 3.0f + std::max(0.0f, elapsed - rush_end) * 2.0f, 1.248f);
			m_upPlayer->SetAnimPlaybackSpeed(elapsed < rush_end ? 3.0f : 2.0f);
			m_upPlayer->SetCurrentFrame(clip_seconds * 30.0f);
		}
		while (m_NextFinisherEffectIndex < m_FinisherBurstCount &&
			elapsed >= m_FinisherBurstTimes[m_NextFinisherEffectIndex]) {
			const int effect_index = m_NextFinisherEffectIndex;
			const bool is_final = (effect_index == m_FinisherBurstCount - 1);

			// 最後のキューでBossの死亡モーションと白黒演出を開始.
			if (is_final) {
				PlayBuiltinBossReaction(true);
				if (m_FinisherPhase == FinisherPhase::Playing) {
					if (auto* p_post_process = ServiceLocator::Get<PostProcessPipeline>()) { p_post_process->StartFinisherImpact(m_FinisherEffectCenter); }
				}
			}

			if (is_final && (!p_particles || !m_upBoss ||
				(p_particles->GetLegacyFinisherEffects().IsStarted() &&
					!p_particles->TriggerLegacyFinisherFinal(m_upBoss->GetPosition(), elapsed)))) {
				throw std::runtime_error("Builtin finisher final legacy effect trigger rejected.");
			}
			++m_NextFinisherEffectIndex;
		}
	}

	if (m_upPlayer) { m_upPlayer->MeshObject::Update(); }
	if (m_upBoss) { m_upBoss->MeshObject::Update(); }

	if (!m_IsFinisherAnimationFallback || m_FinisherPhase != FinisherPhase::Playing) { return; }

	// 実際のクリップ終端に達したら完了へ(ループさせないので終端で止まる).
	if (!m_upPlayer) { NotifyFinisherCutsceneFinished(); return; }
	const float current_seconds = m_upPlayer->GetCurrentAnimationSeconds();
	if (!std::isfinite(current_seconds) || current_seconds >= m_FinisherFallbackClipEnd) {
		NotifyFinisherCutsceneFinished();
	}
}

#if _DEBUG
// デバッグ用強制発動(演出確認用. 正式な発動経路はゲージMAX+ヒット).
void MainScene::DebugStartFinisherSequence()
{
	if (m_FinisherPhase != FinisherPhase::None || !m_upPlayer || !m_upBoss) { return; }

	m_upPlayer->ChargeUltByRatio(1.0f);
	BeginFinisherSequence();
}

// 各パネルの表示/非表示へプリセットを一括反映する(nullptrのパネルは触らない).
void MainScene::ApplyLayoutPreset(LayoutPreset Preset)
{
	const bool is_default = (Preset == LayoutPreset::Default);
	Profiler::Instance().OpenRef() = is_default;
	DebugConsole::OpenRef() = is_default;
	GameView::OpenRef() = true;
	EditorSceneView::OpenRef() = is_default;
	if (m_upCombatTuningEditor) { m_upCombatTuningEditor->OpenRef() = is_default; }
	CombatDebugHud::OpenRef() = false; // 既定・Game共通で非表示(Windowメニューから個別に開く).
	if (m_upLevelEditor) { m_upLevelEditor->OpenRef() = is_default; }
	if (m_upSoundEventEditor) { m_upSoundEventEditor->OpenRef() = is_default; }
	if (m_upParticleEditor) { m_upParticleEditor->OpenRef() = is_default; }
	if (m_upCutSceneEditor) { m_upCutSceneEditor->OpenRef() = is_default; }
	m_IsLocomotionOpen = is_default;
	m_IsColliderDebugVisible = is_default;
	PlaytestRecorder::Instance().OpenRef() = is_default;
	if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) { p_scene_manager->ScenePanelOpenRef() = is_default; }
	m_LayoutPreset = Preset;
}
#endif

void MainScene::LateUpdate()
{
	if (m_IsRetrySceneQueued || m_IsTitleSceneQueued) { return; }
	if (!m_upPlayer || !m_pThirdPersonCamera) { return; }
	CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>();
	DirectX12* p_dx = ServiceLocator::Get<DirectX12>();
	if (!p_camera_manager || !p_dx) { return; }
	CameraBase* p_active_camera = p_camera_manager->GetActive();
	if (!p_active_camera) { return; }
	const std::string& active_name = p_camera_manager->GetActiveName();
	// カットシーン用カメラはCutScenePlayerのUpdate後に切り替わるため、このフレームで反映する.
	// 名前判定は完了通知後もカメラが戻るまでの間を拾うため.
	const bool is_cutscene_camera = active_name.rfind("CutScene_", 0) == 0;
	const bool is_cutscene_playing = m_upCutScenePlayer && m_upCutScenePlayer->IsPlaying();
	const bool is_result_camera = m_IsBuiltinFinisher && m_FinisherPhase == FinisherPhase::Completed && active_name == "FinisherResult";
	if (!is_cutscene_camera && !is_cutscene_playing && !is_result_camera) {
		if (p_active_camera == static_cast<CameraBase*>(m_pLockOnCamera) && m_upBoss) {
			m_pLockOnCamera->SetPlayerPosition(m_upPlayer->GetPosition());
			m_pLockOnCamera->SetBossPosition(m_upBoss->GetPosition());
			m_pLockOnCamera->SetSubjectHeights(m_upPlayer->GetLocalHeight() * std::fabs(m_upPlayer->GetTransform().Scale.y),
				m_upBoss->GetLocalHeight() * std::fabs(m_upBoss->GetTransform().Scale.y));
			m_pLockOnCamera->Update();
		}
		else if (p_active_camera == static_cast<CameraBase*>(m_pThirdPersonCamera)) {
			if (!m_pThirdPersonCamera->RefreshFollowTarget(m_upPlayer->GetPosition())) { return; }
		}
		else if (active_name != "ParryReaction") { return; }
	}
	p_dx->SetCamera(
		p_active_camera->GetViewMatrix(),
		p_active_camera->GetProjMatrix(),
		p_active_camera->GetPosition());
	p_dx->UpdateSceneBuffer();
}

void MainScene::LoadLevelFromJson(const std::filesystem::path& Path)
{
	// 前フレームの静的メッシュをGPUが使い終わってから破棄する.
	if (!m_LevelActors.empty()) {
		DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
		if (!p_dx12) { return; }
		p_dx12->WaitForGPU();
	}
	m_LevelActors.clear();
	m_LevelPath.clear();
	if (CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>()) {
		for (const std::unique_ptr<LevelPrimitiveInstance>& instance : m_LevelPrimitiveInstances) {
			if (instance && instance->Collider) { p_detector->UnregisterCollider(instance->Collider.get()); }
		}
	}
	m_LevelPrimitiveInstances.clear();

	if (!m_spMstcRenderer) { return; }

	const LevelDesc level = LevelEditor::LoadLevelJson(Path);
	if (Path.filename() == ASTRAL_STAGE_LEVEL_FILE && !m_upAstralStageRenderer) {
		if (DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>()) {
			m_upAstralStageRenderer = std::make_unique<AstralStageRenderer>(*p_dx12);
		}
	}

	constexpr const char* MSTC_DIRECTORY = "Data/Model/mmdl/mstc/";
	for (const LevelObjectDesc& object : level.Objects)
	{
		try {
			auto actor = std::make_unique<MstcActor>(
				std::filesystem::path(MSTC_DIRECTORY) / object.MstcFile, *m_spMstcRenderer);
			actor->SetWorldMatrix(ComposeLevelObjectWorld(object.Position, object.RotationDeg, object.Scale));
			m_LevelActors.push_back(std::move(actor));
		}
		catch (const std::runtime_error& Msg) {
			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogError(Msg.what());
			}
		}
	}

	for (const LevelPrimitiveDesc& desc : level.Primitives) {
		auto instance = std::make_unique<LevelPrimitiveInstance>();
		instance->Desc = desc;
		instance->ObjTransform = Transform{
			desc.Position,
			{ DirectX::XMConvertToRadians(desc.RotationDeg.x), DirectX::XMConvertToRadians(desc.RotationDeg.y), DirectX::XMConvertToRadians(desc.RotationDeg.z) },
			desc.Scale };
		if (desc.HasCollision) {
			instance->Collider = std::make_unique<BoxCollider>(&instance->ObjTransform);
			instance->Collider->SetSize(desc.Scale); // 単位立方体(-0.5〜0.5)をScaleで拡縮した実サイズに合わせる.
			instance->Collider->SetMyMask(eCollisionGroup::StaticGeometry);
			instance->Collider->SetTargetMask(eCollisionGroup::PlayerBody | eCollisionGroup::EnemyBody);
		}
		m_LevelPrimitiveInstances.push_back(std::move(instance));
		const auto& stored_instance = m_LevelPrimitiveInstances.back();
		if (stored_instance->Collider) {
			if (CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>()) { p_detector->RegisterCollider(*stored_instance->Collider); }
		}
	}

	// スポーン地点(JSONにキーが有る場合のみ、MainScene::Createの既定値を上書きする).
	if (level.PlayerSpawn.HasValue && m_upPlayer) {
		Transform transform = m_upPlayer->GetTransform();
		transform.Position  = level.PlayerSpawn.Position;
		transform.Rotation.y = DirectX::XMConvertToRadians(level.PlayerSpawn.YawDeg);
		m_upPlayer->SetTransform(transform);
	}

	if (level.BossSpawn.HasValue && m_upBoss) {
		Transform transform = m_upBoss->GetTransform();
		transform.Position  = level.BossSpawn.Position;
		transform.Rotation.y = DirectX::XMConvertToRadians(level.BossSpawn.YawDeg);
		m_upBoss->SetTransform(transform);
	}

	// 敵実体は破棄せずプールへ返却する(コライダー解除もPooledEnemyFactory::Return側で完結.
	// 実体・メッシュ・コライダー登録は次のスポーンでの再利用に備えて保持される).
	for (Enemy* p_enemy : m_pEnemies) {
		if (m_upPooledEnemyFactory) {
			(void)m_upPooledEnemyFactory->Return(p_enemy);
		}
	}
	m_pEnemies.clear();

	if (!level.EnemySpawns.empty() && m_spMmdlRenderer) {
		SpawnEnemiesFromLevel(level);
	}

	m_LevelPath = Path;
}

// 敵スポーン計画をPool経由でEnemy実体へ変換する(容量枯渇等の失敗個体はログしてスキップ).
void MainScene::SpawnEnemiesFromLevel(const LevelDesc& Level)
{
	// カタログ・プールファクトリは初回スポーン時に1度だけ用意する(再ロードでは流用する).
	if (!m_upEnemyCatalog) {
		auto catalog = std::make_unique<EnemyDefinitionCatalog>();
		if (!catalog->Load("Data/Json/Enemy/Definitions.json")) {
			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogError("EnemyDefinitionCatalog: failed to load Data/Json/Enemy/Definitions.json");
			}
			return;
		}
		m_upEnemyCatalog = std::move(catalog);
	}

	if (!m_upPooledEnemyFactory) {
		m_upPooledEnemyFactory = std::make_unique<PooledEnemyFactory>(*m_upEnemyCatalog, MAX_ACTIVE_ENEMIES);
	}

#if _DEBUG
	m_EnemySpawnIssues.clear();
#endif

	const size_t created_before_load = m_upPooledEnemyFactory->GetStats().Created;

	const EnemySpawnPlanner planner(*m_upEnemyCatalog);
	const EnemySpawnPlan plan = planner.Plan(Level.EnemySpawns);

#if _DEBUG
	m_EnemySpawnPlanned = plan.Count();
	for (const EnemySpawnIssue& issue : plan.Issues) {
		m_EnemySpawnIssues.emplace_back(issue.DefinitionId, issue.Reason);
	}
#endif

	for (const EnemySpawnPlanEntry& entry : plan.Entries) {
		Enemy* p_enemy = m_upPooledEnemyFactory->Spawn(entry.Definition->Id, entry.Transform);
		if (!p_enemy) {
			// プール容量枯渇時は生成せずスキップ(Plannerの除外と同じく個体単位で継続する).
			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogError("PooledEnemyFactory: pool capacity full, spawn skipped (Id=" + entry.Definition->Id + ")");
			}
#if _DEBUG
			m_EnemySpawnIssues.emplace_back(entry.Definition->Id, "pool_capacity_full");
#endif
			continue;
		}

		// モデル割当は初回生成時のみ行う(返却された個体はメッシュ保持済みのため
		// 再アタッチするとGPUリソースの再allocが発生し、再ロードの新規allocゼロが崩れる).
		if (m_MeshAssignedEnemies.insert(p_enemy).second) {
			try {
				// ModelIdは未整備(ResourceCatalog将来導入)のため暫定で全敵にCubeを割当てる.
				p_enemy->AttachMesh(std::make_shared<MMdlMesh>(
					std::filesystem::path{"Data/Model/mmdl/mskin/Cube.mskn"}, *m_spMmdlRenderer));
			}
			catch (const std::runtime_error& Msg) {
				if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
					p_debug_log->LogError(Msg.what());
				}
				m_MeshAssignedEnemies.erase(p_enemy);
				(void)m_upPooledEnemyFactory->Return(p_enemy); // 使用中放置による容量リークを避けて即返却.
#if _DEBUG
				m_EnemySpawnIssues.emplace_back(entry.Definition->Id, "attach_mesh_failed");
#endif
				continue;
			}
		}

		m_pEnemies.push_back(p_enemy);
	}

#if _DEBUG
	m_EnemySpawnedCount  = m_pEnemies.size();
	m_EnemyNewAllocCount = m_upPooledEnemyFactory->GetStats().Created - created_before_load;

	if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
		p_debug_log->LogInfo("EnemySpawns(pool): planned=" + std::to_string(m_EnemySpawnPlanned)
			+ " spawned=" + std::to_string(m_EnemySpawnedCount)
			+ " new_alloc=" + std::to_string(m_EnemyNewAllocCount)
			+ " excluded=" + std::to_string(m_EnemySpawnIssues.size()));
	}
#endif
}

void MainScene::Draw()
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12) { return; }

	// 巻き戻り逆再生中: 通常描画を止め、リングバッファの内容をフルスクリーン表示する.
	if (p_dx12->IsRewindActive()) {
		p_dx12->DrawRewindFrame();
		return;
	}
	RefreshComboPresentation();
	if (m_upSpriteRenderer) { m_upSpriteRenderer->BeginFrame(); }

	// 1パス目(Game View向け. ゲームカメラ視点).
	DrawSceneContents(true);

#if _DEBUG
	// 2パス目(Scene View向け. DebugCamera視点. 閉じている間は丸ごと省く).
	if (!m_IsTitlePresentation && EditorSceneView::IsOpen() && m_pDebugCamera) {
		Profiler::Instance().GpuBegin("GPU:SceneView");
		p_dx12->UpdateEditorSceneBuffer(
			m_pDebugCamera->GetViewMatrix(),
			m_pDebugCamera->GetProjMatrix(),
			m_pDebugCamera->GetPosition());
		p_dx12->BeginEditorScenePass();
		DrawSceneContents(false);
		p_dx12->EndEditorScenePass();
		Profiler::Instance().GpuEnd("GPU:SceneView");
	}
#endif
}

int MainScene::GetDisplayComboCount() const noexcept
{
	if (!m_upPlayer) { return 0; }
	const int base_combo = std::clamp(m_upPlayer->GetCombo(), 0, 999);
	int display_combo = base_combo;
	if (m_IsBuiltinFinisher && (m_FinisherPhase == FinisherPhase::Playing || m_FinisherPhase == FinisherPhase::Completed)) {
		const int consumed_cues = std::clamp(m_NextFinisherEffectIndex, 0, FinisherChoreography::BURST_COUNT);
		// 演出分だけ表示へ足し、戦闘のコンボ倍率は変えない.
		display_combo = std::min(999, base_combo + std::min(consumed_cues, FinisherChoreography::RUSH_STRIKE_COUNT) * 2 +
			(consumed_cues > FinisherChoreography::RUSH_STRIKE_COUNT ? 5 : 0));
	}
	return display_combo;
}

void MainScene::RefreshComboPresentation()
{
	const int display_combo = GetDisplayComboCount();
	m_IsComboChanged = display_combo != m_LastDisplayCombo;
	m_LastDisplayCombo = display_combo;
}

void MainScene::DrawSceneContents(bool UseParallelRecording)
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12) { return; }

	// シャドウ深度パス(光源視点でPlayer/Bossをシャドウマップへ描く. メインパスの前に実施する).
	m_spMmdlRenderer->BeginShadowPass();

	if (m_upPlayer) {
		m_upPlayer->Draw();
	}

	if (m_upBoss) {
		m_upBoss->Draw();
	}

	for (Enemy* p_enemy : m_pEnemies) {
		p_enemy->Draw();
	}

	// シャドウマップをSRV状態へ遷移させ、メインパスのレンダーターゲットを復帰させる.
	m_spMmdlRenderer->EndShadowPass();

	m_spMmdlRenderer->BindMainPipeline();
	p_dx12->GetCommandList()->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	// 2パス目は外側のGPU:SceneViewで計測するため、内側の同名マーカーは1パス目だけ積む(同名だと計測スロットが上書きされる).
	if (UseParallelRecording) {
		Profiler::Instance().GpuBegin("GPU:Characters");
	}

#if _DEBUG
	// コライダー登録は並列記録の開始前に済ませる(描画自体はシーン内容の最後に直列で行う).
	// 2パス目では登録し直さない(ギズモ類はGame View側のままにする).
	if (UseParallelRecording && m_IsColliderDebugVisible && !m_IsTitlePresentation) {
		if (m_upPlayer) {
			m_upPlayer->DrawDebugColliders();
		}

		if (m_upBoss) {
			m_upBoss->DrawDebugColliders();
		}

		for (Enemy* p_enemy : m_pEnemies) {
			p_enemy->DrawDebugColliders();
		}
	}
#endif

	if (!UseParallelRecording)
	{
		// 2パス目(Scene View向け): 並列スロットは1パス目で使用済みのため、メインリストへ直列に記録する.
		p_dx12->RestoreMainRenderTargets();
		if (m_upPlayer) { m_upPlayer->Draw(); }
		if (m_upBoss) { m_upBoss->Draw(); }
	}
	else
	{
		// メインパスのキャラ描画を別スレッドの専用コマンドリストへ並行記録する.
		// (スロット0=Player/1=Boss. 各ワーカーは自分のスロットのリスト/アロケータしか触らないため、
		//  ディスクリプタヒープへの同時書き込みも発生しない).
		constexpr UINT RecorderCount = 2;

		const std::function<void()> record_tasks[RecorderCount] = {
			[this, p_dx12]() // スロット0: Player.
			{
				if (!p_dx12->BeginParallelRecording(0)) { return; }
				m_spMmdlRenderer->BindMainPipeline();   // PSO/RSはリストごとに独立しているためワーカー側でも設定する.
				p_dx12->RestoreMainRenderTargets();  // OM/ビューポートも同様(深度クリアは前半リストで済んでいるため行わない).
				if (m_upPlayer) { m_upPlayer->Draw(); }
				p_dx12->EndParallelRecording();
			},
			[this, p_dx12]() // スロット1: Boss.
			{
				if (!p_dx12->BeginParallelRecording(1)) { return; }
				m_spMmdlRenderer->BindMainPipeline();
				p_dx12->RestoreMainRenderTargets();
				if (m_upBoss) { m_upBoss->Draw(); }
				p_dx12->EndParallelRecording();
			},
		};

		// 起動済みのワーカーを待ち、未起動のスロットはメインスレッドで記録する.
		std::array<std::jthread, RecorderCount> record_threads{};
		UINT spawned_count{ 0 };
		try {
			for (; spawned_count < RecorderCount; ++spawned_count) {
				record_threads[spawned_count] = std::jthread(std::cref(record_tasks[spawned_count]));
			}
		}
		catch (const std::system_error&) {
			// スレッドを起動できなかったスロットは下で記録する.
		}
		catch (const std::bad_alloc&) {
			// ワーカー起動用の確保に失敗した場合も下で記録する.
		}
		for (UINT slot{ 0 }; slot < spawned_count; ++slot) { record_threads[slot].join(); }

		for (; spawned_count < RecorderCount; ++spawned_count) {
			record_tasks[spawned_count]();
		}
	}

	for (Enemy* p_enemy : m_pEnemies) {
		p_enemy->Draw();
	}

	// Player/Bossの並列リストは前半と後半の間に実行される.
	p_dx12->SwitchToDeferredMainList();
	if (UseParallelRecording) {
		Profiler::Instance().GpuEnd("GPU:Characters");
	}

#if _DEBUG
	// Sprite2D/Sprite3D描画基盤の動作確認表示(既定は非表示. Windowメニューで切り替える).
	if (m_IsRenderingDemosVisible && m_upSpriteRenderer) {
		ID3D12Resource* p_sprite_tex = p_dx12->GetTextureByPath("Data\\Image\\toon\\toon01.bmp").Get();
		if (p_sprite_tex) {
			m_upSpriteRenderer->DrawSprite2D(p_sprite_tex, 40.0f, 40.0f, 128.0f, 128.0f);
			if (m_upPlayer) {
				DirectX::XMFLOAT3 head_pos = m_upPlayer->GetPosition();
				head_pos.y += 2.6f;
				m_upSpriteRenderer->DrawSprite3D(p_sprite_tex, head_pos, 0.8f, 0.8f);
			}
		}
	}

	// テキスト描画の動作確認(既定フォント+ローカライズ).
	if (m_IsRenderingDemosVisible && m_upTextRenderer) {
		const int font_id = FontLoader::GetDefaultFont();
		m_upTextRenderer->DrawText2D(font_id, "FPS Demo / 日本語テスト", 40.0f, 180.0f, 0.75f);
		m_upTextRenderer->DrawTextLocalized(font_id, "test_hello", 40.0f, 220.0f, 0.75f);
	}
#endif

	// レベル静的オブジェクト(専用パイプラインへ切替て描画).
	if (m_upAstralStageRenderer && m_LevelPath.filename() == ASTRAL_STAGE_LEVEL_FILE) {
		AstralStageParameters stage{};
		stage.Animation = { m_AstralStageTime, 0.0f, m_AstralStagePulse, m_AstralStageLight };
		if (m_upPlayer) {
			const auto& position = m_upPlayer->GetPosition();
			stage.Player = { position.x, position.y, position.z,
				(std::max)(0.2f, m_upPlayer->GetLocalHeight() * std::fabs(m_upPlayer->GetTransform().Scale.y) * 0.3f) };
		}
		if (m_upBoss) {
			const auto& position = m_upBoss->GetPosition();
			stage.Boss = { position.x, position.y, position.z,
				(std::max)(0.2f, m_upBoss->GetLocalHeight() * std::fabs(m_upBoss->GetTransform().Scale.y) * 0.3f) };
			stage.Animation.y = 1.0f - std::clamp(m_upBoss->GetHealth().GetHP() /
				(std::max)(m_upBoss->GetHealth().GetMaxHP(), 1.0f), 0.0f, 1.0f);
		}
		p_dx12->RestoreMainRenderTargets();
		m_upAstralStageRenderer->Draw(stage);
	}
	if (!m_LevelActors.empty() && m_spMstcRenderer) {
		if (UseParallelRecording) {
			Profiler::Instance().GpuBegin("GPU:StaticLevel");
		}
		m_spMstcRenderer->BeforDraw();
		p_dx12->GetCommandList()->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		for (const std::unique_ptr<MstcActor>& actor : m_LevelActors) {
			actor->Draw();
		}
		if (UseParallelRecording) {
			Profiler::Instance().GpuEnd("GPU:StaticLevel");
		}
	}

	if (m_upPrimitiveRenderer) {
		// 両パスで毎回登録し直す(1パス目でDraw()がm_Pendingを消費するため.
		// 登録コストは軽量なので2パス目の再登録は問題ない).
		for (const std::unique_ptr<LevelPrimitiveInstance>& instance : m_LevelPrimitiveInstances) {
			m_upPrimitiveRenderer->RegisterPrimitive(instance->Desc.Shape, instance->ObjTransform.GetMatrix(), instance->Desc.Color);
		}
		// 1パス目はゲームカメラ、2パス目はDebugCameraの視点で描画する.
		if (!UseParallelRecording) {
			m_upPrimitiveRenderer->Draw(m_pDebugCamera->GetViewProjMatrix());
		}
		else {
			CameraBase* p_active_camera = nullptr;
			if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>()) {
				p_active_camera = p_camera_manager->GetActive();
			}
			// アクティブ未設定のフォールバック(通常は発生しないが、登録済みキューを残さないため).
			if (p_active_camera == nullptr) { p_active_camera = m_pDebugCamera; }
			if (p_active_camera != nullptr) {
				m_upPrimitiveRenderer->Draw(p_active_camera->GetViewProjMatrix());
			}
		}
	}

	DrawSceneEffects(*p_dx12);

#if _DEBUG
	// シーンをSRVとして合成する前に線を描く.
	if (UseParallelRecording) {
		if (DebugColliderRenderer* p_collider_renderer = ServiceLocator::Get<DebugColliderRenderer>()) {
			p_dx12->RestoreMainRenderTargets();
			p_collider_renderer->Draw();
		}
	}
#endif

	// 被弾表示とHUDはワールドより手前に描く.
	DrawPlayerDamageCue(*p_dx12);
	if (!m_IsTitlePresentation) { DrawScreenText(*p_dx12); }
	if (!m_IsTitlePresentation || m_IsTitleHudVisible) { DrawCombatHud(*p_dx12); }
	if (!m_IsTitlePresentation || m_TitleComboAlpha > 0.0f) { DrawComboHud(*p_dx12); }
	if (!m_IsTitlePresentation) { DrawResultOverlay(*p_dx12); }
}

// 不透明物を描いた後に、残像と半透明のエフェクトを重ねる.
void MainScene::DrawSceneEffects(DirectX12& Dx12)
{
	// 深度を書かない残像は、床の描画が終わってから重ねる.
	if (m_upPlayer) {
		m_spMmdlRenderer->BindMainPipeline();
		Dx12.RestoreMainRenderTargets();
		m_upPlayer->DrawJustDodgeAfterimages();
	}

	// パーティクル(半透明のためキャラ・静的オブジェクトの後. 深度書き込みなし).
	if (m_upParticleSystem) {
		m_upParticleSystem->Draw();
		if (m_upSpriteRenderer) {
			CameraBase* p_camera = nullptr;
			if (Dx12.IsDrawingEditorPass()) { p_camera = m_pDebugCamera; }
			else if (CameraManager* p_cameras = ServiceLocator::Get<CameraManager>()) { p_camera = p_cameras->GetActive(); }
			if (p_camera) {
				const DirectX::XMMATRIX inverse_view = DirectX::XMMatrixInverse(nullptr, p_camera->GetViewMatrix());
				DirectX::XMFLOAT3 camera_right{}, camera_up{};
				DirectX::XMStoreFloat3(&camera_right, DirectX::XMVector3Normalize(inverse_view.r[0]));
				DirectX::XMStoreFloat3(&camera_up, DirectX::XMVector3Normalize(inverse_view.r[1]));
				m_upParticleSystem->DrawLegacyHitEffects(*m_upSpriteRenderer, camera_right, camera_up);
				m_upParticleSystem->DrawLegacyDodgeWave(*m_upSpriteRenderer, camera_right, camera_up);
				// 咆哮の構えでは足元へ収束し、発動後は押し出し範囲が外へ広がる.
				if (m_upBoss && !m_IsTitlePresentation && !m_IsGameOver && !Dx12.IsRewindActive())
				{
					const float progress{ m_upBoss->GetShoutWindupProgress() };
					if (progress >= 0.0f)
					{
						const auto& position = m_upBoss->GetPosition();
						const float radius{ std::lerp(7.0f, 3.0f, progress) };
						const float opacity{ std::lerp(0.55f, 0.95f, progress) };
						m_upParticleSystem->DrawBossGroundRing(*m_upSpriteRenderer,
							{ position.x, 0.0f, position.z }, radius, { 0.45f, 0.9f, 1.0f, opacity });
					}
				}
				if (m_upBoss && m_upBoss->GetShoutCollider().IsActive())
				{
					const CapsuleCollider& shout = m_upBoss->GetShoutCollider();
					m_upParticleSystem->DrawBossGroundRing(*m_upSpriteRenderer, shout.GetPosition(), shout.GetRadius());
				}
				if (m_upBoss && m_upBoss->GetJumpOnlyWarning().w > 0.0f)
				{
					const auto& warning = m_upBoss->GetJumpOnlyWarning();
					m_upParticleSystem->DrawBossGroundRing(*m_upSpriteRenderer, {warning.x,warning.y,warning.z}, warning.w, {1.0f,0.25f,0.05f,0.9f});
				}
				if (m_upBoss && m_upBoss->GetLaserAttackCollider().IsActive())
				{
					const CapsuleCollider& laser = m_upBoss->GetLaserAttackCollider();
					DirectX::XMFLOAT3 start{}, end{};
					DirectX::XMVECTOR segment_start, segment_end;
					laser.GetSegment(segment_start, segment_end);
					DirectX::XMStoreFloat3(&start, segment_start);
					DirectX::XMStoreFloat3(&end, segment_end);
					m_upParticleSystem->DrawBossLaser(*m_upSpriteRenderer, start, end, laser.GetRadius(), camera_right);
				}
				m_upParticleSystem->DrawLegacyFinisherEffects(*m_upSpriteRenderer, camera_right, camera_up, m_IsFinisherSlashEnabled);
			}
		}
	}
}

// 画面の左右端を赤く染め、キャラクターが隠れたときにも被弾を伝える.
void MainScene::DrawPlayerDamageCue(DirectX12& Dx12)
{
	if (m_PlayerDamageCueTime <= 0.0f || !m_upSpriteRenderer || m_IsTitlePresentation ||
		m_IsGameOver || m_FinisherPhase != FinisherPhase::None || Dx12.IsRewindActive()) { return; }

	const MyComPtr<ID3D12Resource> gradient = Dx12.GetTextureByPath(LEGACY_COMBO_GRADATION_PATH);
	if (!gradient) { return; }

	// グラデーションの濃い側を画面の外へ向け、中央とHUDの視認性を保つ.
	const float width = static_cast<float>(Dx12.GetBackBufferWidth());
	const float height = static_cast<float>(Dx12.GetBackBufferHeight());
	const float edge_width = std::min(width * 0.15f, height * 0.18f);
	const float fade = std::min(1.0f, m_PlayerDamageCueTime / PLAYER_DAMAGE_CUE_FADE);
	const DirectX::XMFLOAT4 color{ 1.0f, 0.07f, 0.04f, 0.58f * fade * fade };
	m_upSpriteRenderer->DrawSprite2DRotated(gradient.Get(), edge_width * 0.5f, height * 0.5f,
		height, edge_width, DirectX::XM_PIDIV2, color);
	m_upSpriteRenderer->DrawSprite2DRotated(gradient.Get(), width - edge_width * 0.5f, height * 0.5f,
		height, edge_width, -DirectX::XM_PIDIV2, color);
}

// ワールド座標のテキストを画面へ投影.
void MainScene::DrawScreenText(DirectX12& Dx12)
{
	if (m_upScreenText && m_upTextRenderer && m_FinisherPhase != FinisherPhase::Playing) {
		// 現在のパス(1パス目=ゲームカメラ/2パス目=DebugCamera)の行列でワールド座標を投影する.
		const DirectX12::SceneData* p_scene_data = Dx12.GetMappedSceneData();
		if (p_scene_data) {
			const DirectX::XMMATRIX view_projection = DirectX::XMMatrixMultiply(p_scene_data->view, p_scene_data->proj);
			m_upScreenText->Draw(*m_upTextRenderer, view_projection,
				static_cast<float>(Dx12.GetBackBufferWidth()),
				static_cast<float>(Dx12.GetBackBufferHeight()));
		}
		else {
			// シーンデータが無い場合は画面固定座標だけを描画する.
			m_upScreenText->Draw(*m_upTextRenderer);
		}
	}
}

void MainScene::DrawCombatHud(DirectX12& Dx12)
{
	// 撃破演出と勝利画面では戦闘用HUDを隠す.
	if (m_upUILayoutRuntime && m_upSpriteRenderer && m_FinisherPhase == FinisherPhase::None) {
		m_upUILayoutRuntime->Draw(*m_upSpriteRenderer, m_TitleHudProgress);
		if (m_upPlayer && m_upTextRenderer) {
			const float canvas_width = static_cast<float>(Dx12.GetBackBufferWidth());
			const float canvas_height = static_cast<float>(Dx12.GetBackBufferHeight());
			const float scale = std::min(canvas_width / 1280.0f, canvas_height / 720.0f);
			const float max_ult = m_upPlayer->GetMaxUltValue();
			const float current_ult = m_upPlayer->GetCurrentUltValue();
			if (scale > 0.0f && std::isfinite(current_ult) && std::isfinite(max_ult) && max_ult > 0.0f) {
				const float ratio = std::clamp(current_ult / max_ult, 0.0f, 1.0f);
				const bool ready = ratio >= 1.0f;
				const float origin_x = (canvas_width - 1280.0f * scale) * 0.5f;
				const float origin_y = (canvas_height - 720.0f * scale) * 0.5f;
				const float x = origin_x + (36.0f - 480.0f * (1.0f - m_TitleHudProgress)) * scale;
				const float y = origin_y + 588.0f * scale;
				const DirectX::XMFLOAT4 color = ready ? DirectX::XMFLOAT4{ 1.0f, 0.8f, 0.2f, 1.0f } : DirectX::XMFLOAT4{ 0.2f, 0.75f, 1.0f, 1.0f };
				MyComPtr<ID3D12Resource> gauge_back = Dx12.GetTextureByPath("Data/Image/LegacyHUD/Display/GaugeBack.png");
				MyComPtr<ID3D12Resource> gauge_fill = Dx12.GetTextureByPath("Data/Image/LegacyHUD/Display/ULTGauge.png");
				if (gauge_back) {
					m_upSpriteRenderer->DrawSprite2D(gauge_back.Get(), x, y, 310.0f * scale, 30.0f * scale,
						{ 1.0f, 1.0f, 1.0f, 1.0f });
				}
				if (gauge_fill && ratio > 0.0f) {
					m_upSpriteRenderer->DrawSprite2D(gauge_fill.Get(), x, y, 310.0f * scale * ratio, 30.0f * scale,
						{ 1.0f, 1.0f, 1.0f, 1.0f });
				}
				MyComPtr<ID3D12Resource> texture = Dx12.GetTextureByPath("Data\\Image\\toon\\toon01.bmp");
				if (texture) {
					m_upSpriteRenderer->DrawSprite2D(texture.Get(), x + 324.0f * scale, y,
						180.0f * scale, 30.0f * scale, { 0.04f, 0.05f, 0.08f, 0.95f });
				}
				if (ready && m_IsUltReadySnapshotAvailable && m_IsUltReadyPreviousFrame && !m_IsGameOver && !Dx12.IsRewindActive()) {
					MyComPtr<ID3D12Resource> sparkle_texture = Dx12.GetTextureByPath(LEGACY_ULT_SPARKLE_TEXTURE_PATH);
					if (sparkle_texture) {
						if (m_IsUltBurstEnabled && m_UltReadyElapsed > 0.0 && m_UltReadyElapsed < 1.0) {
							const float t = static_cast<float>(m_UltReadyElapsed);
							float size_ratio = 1.0f;
							float alpha = 1.0f;
							if (t < 0.3f) {
								const float u = t / 0.3f;
								const float remaining = 1.0f - u;
								size_ratio = std::sqrt((std::max)(0.0f, 1.0f - remaining * remaining));
								alpha = 1.0f - std::pow(remaining, 5.0f);
							}
							else if (t >= 0.6f) {
								const float u = (t - 0.6f) / 0.4f;
								size_ratio = std::sqrt((std::max)(0.0f, 1.0f - u * u));
								alpha = u > 0.0f ? 1.0f - std::pow(2.0f, 10.0f * u - 10.0f) : 1.0f;
							}
							const float peak_size = 180.0f * scale;
							const float margin = peak_size / std::sqrt(2.0f) + 4.0f * scale;
							const float center_x = std::clamp(x + 155.0f * scale, margin, canvas_width - margin);
							const float center_y = std::clamp(y - 102.0f * scale, margin, canvas_height - margin);
							const float angle = 10.0f * (std::min)(t, 0.3f) +
								2.0f * std::clamp(t - 0.3f, 0.0f, 0.3f) + 7.0f * (std::max)(t - 0.6f, 0.0f);
							m_upSpriteRenderer->DrawSprite2DRotated(sparkle_texture.Get(), center_x, center_y,
								peak_size * size_ratio, peak_size * size_ratio, angle, { 1.0f, 0.387665629f, 0.027027011f, alpha });
						}
						// 5列の周期へ戻してから番号を求める.
						const double cycle_time = std::fmod(m_UltReadyElapsed, 2.0);
						const double birth_sequence = std::floor(cycle_time / 0.4);
						const double phase = std::fmod(cycle_time, 0.4);
						const float birth_x[] = { 0.15f, 0.5f, 0.85f, 0.3f, 0.7f };
						const float velocity_x[] = { -30.0f, 20.0f, -10.0f, 40.0f, -40.0f };
						for (int i = 0; i < 2; ++i) {
							if (m_UltReadyElapsed < 0.4 * static_cast<double>(i + 1)) { continue; }
							const double age = phase + 0.4 * static_cast<double>(i);
							if (age >= 0.7) { continue; }
							const int sequence = static_cast<int>(std::fmod(birth_sequence + 4.0 - i, 5.0));
							const float particle_age = static_cast<float>(age);
							const float size = 15.0f * scale;
							const float particle_x = x + 310.0f * scale * birth_x[sequence] + velocity_x[sequence] * scale * particle_age;
							const float particle_y = y + 15.0f * scale - 60.0f * scale * particle_age;
							m_upSpriteRenderer->DrawSprite2D(sparkle_texture.Get(), particle_x - size * 0.5f, particle_y - size * 0.5f,
								size, size, { 1.0f, 0.387665629f, 0.027027011f, 0.7f - particle_age });
						}
					}
				}
				m_upTextRenderer->DrawText2D(FontLoader::GetDefaultFont(), ready ? "ULT READY" : "ULT",
					x + 328.0f * scale, y + 2.0f * scale, 0.8f * scale, color);
			}
		}
	}
}

void MainScene::DrawComboHud(DirectX12& Dx12)
{
	const bool show_combat_combo = m_FinisherPhase == FinisherPhase::None && !m_IsGameOver;
	const bool show_builtin_combo = m_IsBuiltinFinisher &&
		(m_FinisherPhase == FinisherPhase::Playing || m_FinisherPhase == FinisherPhase::Completed);
	if (m_upPlayer && m_upSpriteRenderer && !Dx12.IsRewindActive() && (show_combat_combo || show_builtin_combo)) {
		const float canvas_width = static_cast<float>(Dx12.GetBackBufferWidth());
		const float canvas_height = static_cast<float>(Dx12.GetBackBufferHeight());
		const float scale = std::min(canvas_width / 1280.0f, canvas_height / 720.0f);
		if (scale > 0.0f) {
			const float origin_x = (canvas_width - 1280.0f * scale) * 0.5f;
			const float origin_y = (canvas_height - 720.0f * scale) * 0.5f;
			const int display_combo = m_LastDisplayCombo;
			DirectX::XMFLOAT4 combo_color = LegacyComboColor(display_combo);
			combo_color.w *= m_TitleComboAlpha;
			const DirectX::XMFLOAT4 number_color = m_IsComboChanged ? DirectX::XMFLOAT4{ 0.8f, 0.8f, 0.8f, m_TitleComboAlpha } : combo_color;
			float number_scale = scale;
			if (show_builtin_combo && m_FinisherPhase == FinisherPhase::Playing && m_NextFinisherEffectIndex > 0 && m_upCutScenePlayer) {
				const float since_cue = m_upCutScenePlayer->GetElapsedTime() - m_FinisherBurstTimes[m_NextFinisherEffectIndex - 1];
				if (since_cue >= 0.0f && since_cue < 0.12f) { number_scale *= 1.16f - since_cue * (0.16f / 0.12f); }
			}
			const float x = origin_x + 56.5985f * scale;
			const float y = origin_y + 125.5f * scale;
			MyComPtr<ID3D12Resource> combo_texture = Dx12.GetTextureByPath(LEGACY_COMBO_TEXTURE_PATHS[0]);
			if (combo_texture) {
				m_upSpriteRenderer->DrawSprite2D(combo_texture.Get(), x + 2.0f * scale, y + 2.0f * scale,
					166.803f * scale, 69.0f * scale, { 0.02f, 0.02f, 0.025f, 0.9f * m_TitleComboAlpha });
				m_upSpriteRenderer->DrawSprite2D(combo_texture.Get(), x, y, 166.803f * scale, 69.0f * scale, combo_color);
			}
			const int digits[3] = { display_combo / 100, (display_combo / 10) % 10, display_combo % 10 };
			for (int i = 0; i < 3; ++i) {
				MyComPtr<ID3D12Resource> number_texture = Dx12.GetTextureByPath(LEGACY_COMBO_TEXTURE_PATHS[digits[i] + 1]);
				if (number_texture) {
					const float center_x = origin_x + (263.0f + 44.0f * i) * scale;
					const float center_y = origin_y + 172.0f * scale;
					const float width = 52.0f * number_scale;
					const float height = 69.621f * number_scale;
					const float number_x = center_x - width * 0.5f;
					const float number_y = center_y - height * 0.5f;
					m_upSpriteRenderer->DrawSprite2D(number_texture.Get(), number_x + 2.0f * scale, number_y + 2.0f * scale,
						width, height, { 0.02f, 0.02f, 0.025f, 0.9f * m_TitleComboAlpha });
					m_upSpriteRenderer->DrawSprite2D(number_texture.Get(), number_x, number_y, width, height, number_color);
				}
			}
			if (!m_IsComboChanged) {
				MyComPtr<ID3D12Resource> gradation = Dx12.GetTextureByPath(LEGACY_COMBO_GRADATION_PATH);
				if (gradation) {
					m_upSpriteRenderer->DrawSprite2D(gradation.Get(), origin_x + 235.915f * scale,
						origin_y + 162.353f * scale, 130.4f * scale, 47.0f * scale,
						{ 0.0f, 0.0f, 0.0f, m_TitleComboAlpha });
				}
			}
		}
	}
}

void MainScene::DrawResultOverlay(DirectX12& Dx12)
{
	const bool show_defeat = m_IsGameOver && !m_IsPlayerWinner && m_FinisherPhase != FinisherPhase::Playing &&
		!m_IsRetryPending && !m_IsRetrySceneQueued;
	if (!m_upSpriteRenderer || (!show_defeat && !IsVictoryResultVisible())) { return; }

	const float canvas_width = static_cast<float>(Dx12.GetBackBufferWidth());
	const float canvas_height = static_cast<float>(Dx12.GetBackBufferHeight());
	const float fit = (std::min)(canvas_width / 1280.0f, canvas_height / 720.0f);
	if (!std::isfinite(fit) || fit <= 0.0f) { return; }

	const bool is_victory = m_IsPlayerWinner;
	const size_t label_index = is_victory ? 6 : 4;
	const float selection_y = is_victory ? 510.0f : 430.0f;
	const float origin_x = (canvas_width - 1280.0f * fit) * 0.5f;
	const float origin_y = (canvas_height - 720.0f * fit) * 0.5f;
	const float fade = static_cast<float>((std::min)(m_ResultElapsed * 1.5, 1.0));
	const double phase = std::fmod(m_ResultElapsed * 0.3, 0.8);
	const float selected_alpha = 0.6f + static_cast<float>(0.4 - std::abs(phase - 0.4));
	MyComPtr<ID3D12Resource> white = Dx12.GetTextureByPath(LEGACY_RESULT_TEXTURE_PATHS[0]);
	if (white) {
		const DirectX::XMFLOAT4 background_color = is_victory
			? DirectX::XMFLOAT4{ 1.0f, 1.0f, 1.0f, fade } : DirectX::XMFLOAT4{ 0.0f, 0.0f, 0.0f, fade };
		m_upSpriteRenderer->DrawSprite2D(white.Get(), 0.0f, 0.0f, canvas_width, canvas_height, background_color);
		if (!is_victory) {
			m_upSpriteRenderer->DrawSprite2D(white.Get(), origin_x + 413.0f * fit, origin_y + 89.0f * fit,
				454.0f * fit, 234.0f * fit, { 0.72f, 0.72f, 0.84f, fade });
		}
	}
	auto draw_result = [&](size_t Index, float CenterX, float CenterY, float Width, float Height, float Alpha) {
		MyComPtr<ID3D12Resource> texture = Dx12.GetTextureByPath(LEGACY_RESULT_TEXTURE_PATHS[Index]);
		if (texture) {
			const DirectX::XMFLOAT4 color = (Index == 3 || Index == label_index)
				? DirectX::XMFLOAT4{ 0.07f, 0.66f, 1.0f, Alpha } : DirectX::XMFLOAT4{ 1.0f, 1.0f, 1.0f, Alpha };
			m_upSpriteRenderer->DrawSprite2D(texture.Get(),
				origin_x + (CenterX - Width * 0.5f) * fit, origin_y + (CenterY - Height * 0.5f) * fit,
				Width * fit, Height * fit, color);
		}
	};
	draw_result(is_victory ? 5 : 1, 640.0f, is_victory ? 210.0f : 206.0f, 430.0f, 210.0f, fade);
	draw_result(2, 640.0f, selection_y, 320.0f, 80.0f, fade);
	draw_result(3, 640.0f, selection_y, 320.0f, 80.0f, fade * selected_alpha);
	draw_result(label_index, 640.0f, selection_y, is_victory ? 84.0f : 194.0f, 45.0f * 1.012f, fade * selected_alpha);
	if (m_upTextRenderer) {
		const int font_id = FontLoader::GetDefaultFont();
		const wchar_t* p_prompt = is_victory ? L"Space / A to return to title" : L"Space / A to continue";
		float text_width = 0.0f;
		for (size_t i = 0; p_prompt[i] != L'\0'; ++i) {
			if (const FontLoader::Glyph* p_glyph = FontLoader::GetGlyph(font_id, p_prompt[i])) {
				text_width += p_glyph->AdvanceX * fit;
			}
		}
		const float text_value = is_victory ? 0.0f : 1.0f;
		m_upTextRenderer->DrawText2D(font_id, is_victory ? "Space / A to return to title" : "Space / A to continue",
			canvas_width * 0.5f - text_width * 0.5f, origin_y + (is_victory ? 570.0f : 490.0f) * fit,
			fit, { text_value, text_value, text_value, fade });
	}
	DrawLegacyResultSelection(*m_upSpriteRenderer, white.Get(), origin_x, origin_y, fit, selection_y, m_ResultElapsed);
}
