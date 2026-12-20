#include "DevelopMain.h"

#if _DEBUG

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/20_Render/PostProcess/PostProcessPipeline.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/00_Scene/SceneManager.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/30_Debug/DebugCamera.h"
#include "00_Game/30_Camera/40_Third/ThirdPersonCamera.h"
#include "00_Game/30_Camera/60_LockOn/LockOnCamera.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/50_Input/Input.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "00_Game/80_CutScene/CutScenePlayer.h"
#include "99_Utility/Debug/Imgui/CombatDebugHud.h"
#include "99_Utility/Debug/Imgui/CombatTuningEditor.h"
#include "99_Utility/Debug/Imgui/CutSceneEditor.h"
#include "99_Utility/Debug/Imgui/DebugConsole.h"
#include "99_Utility/Debug/Imgui/EditorSceneView.h"
#include "99_Utility/Debug/Imgui/GameView.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/Debug/Imgui/LevelEditor.h"
#include "99_Utility/Debug/Imgui/ParticleSystemEditor.h"
#include "99_Utility/Debug/Imgui/SoundEventEditor.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/Debug/PlaytestRecorder.h"
#include "99_Utility/ECS/SampleComponents.h"
#include "99_Utility/ECS/World.h"
#include "99_Utility/Localization/LocalizationTable.h"
#include "99_Utility/Profiling/Profiler.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/Settings/SettingsManager.h"

// 初期化.
DevelopMain::DevelopMain()
	: m_upBattleRuntime           {}
	, m_upCutSceneEditor          {}
	, m_upSoundEventEditor        {}
	, m_upParticleEditor          {}
	, m_upLevelEditor             {}
	, m_upCombatTuningEditor      {}
	, m_IsPlaytesting             { false }
	, m_IsLocomotionOpen          { false }
	, m_IsColliderDebugVisible    { true }
	, m_IsRenderingDemosVisible   { false }
	, m_LayoutPreset              { LayoutPreset::Default }
	, m_HasWorkingLocomotion      { false }
	, m_WorkingRunMoveSpeed       { 8.0f }
	, m_WorkingRunAutoAnimSpeed   { true }
	, m_WorkingRunManualAnimSpeed { 1.0f }
	, m_WorkingFootIKDebugEnabled { true }
{
}

DevelopMain::~DevelopMain()
{
	if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
		p_pad->SetDebugMoveOverride(std::nullopt);
	}
	m_upBattleRuntime.reset();
	if (m_upSoundEventEditor && ServiceLocator::Get<SoundEventEditor>() == m_upSoundEventEditor.get()) {
		ServiceLocator::Provide<SoundEventEditor>(nullptr);
	}
}

void DevelopMain::Initialize()
{
	m_IsPlaytesting = false;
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
}

void DevelopMain::Create()
{
	// 開発用エディター群を生成する(試遊リセット時も破棄せず編集状態を維持する).
	m_upCutSceneEditor = std::make_unique<CutSceneEditor>();

	m_upLevelEditor = std::make_unique<LevelEditor>();
	m_upLevelEditor->SetOnLevelChanged([this](const std::filesystem::path&) {
		ApplyWorkingLevelToRuntime();
	});
	m_upLevelEditor->SetOnFocusRequested([this](const DirectX::XMFLOAT3& Target) {
		if (m_upBattleRuntime && m_upBattleRuntime->GetDebugCamera()) {
			m_upBattleRuntime->GetDebugCamera()->FocusOn(Target);
		}
	});

	m_upParticleEditor = std::make_unique<ParticleSystemEditor>();

	m_upSoundEventEditor = std::make_unique<SoundEventEditor>();
	ServiceLocator::Provide<SoundEventEditor>(m_upSoundEventEditor.get());

	m_upCombatTuningEditor = std::make_unique<CombatTuningEditor>();
	CombatTuning::Load("Data/Json/Combat/tuning.json");

	GameView::OpenRef() = true;
	RebuildBattleSession(false);
	CaptureWorkingLocomotion();
}

void DevelopMain::StartPlaytest()
{
	CaptureWorkingLocomotion();

	if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
		p_pad->SetDebugMoveOverride(std::nullopt);
		p_pad->ClearReplayInput();
	}
	GameTime::SetPaused(false);
	GameTime::SetTimeScale(1.0f, 0.0f);

	// 試遊開始時はゲーム用ロックオンカメラへ切り替え、戦闘を初期状態から再構築する.
	if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>()) {
		if (p_camera_manager->Find("LockOn")) {
			p_camera_manager->SetActive("LockOn");
		}
	}

	RebuildBattleSession(false);
	m_IsPlaytesting = true;
}

void DevelopMain::ReturnToEditMode()
{
	CaptureWorkingLocomotion();

	if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
		p_pad->SetDebugMoveOverride(std::nullopt);
		p_pad->ClearReplayInput();
	}
	if (PlaytestRecorder::Instance().IsRecording()) {
		PlaytestRecorder::Instance().Toggle();
	}
	GameTime::SetPaused(false);
	GameTime::SetTimeScale(1.0f, 0.0f);

	RebuildBattleSession(false);
	m_IsPlaytesting = false;
}

void DevelopMain::RebuildBattleSession(bool LoadCombatTuningFromDisk)
{
	if (PostProcessPipeline* p_post_process = ServiceLocator::Get<PostProcessPipeline>()) {
		p_post_process->ClearJustDodgeCircle();
		p_post_process->ClearFinisherImpact();
	}
	if (DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>()) {
		p_dx12->WaitForGPU();
		p_dx12->ResetRewindHistory();
	}

	m_upBattleRuntime.reset();
	ServiceLocator::Provide<SoundEventEditor>(m_upSoundEventEditor.get());

	m_upBattleRuntime = std::make_unique<BattleRuntime>();
	m_upBattleRuntime->Initialize();
	m_upBattleRuntime->SetColliderDebugVisible(m_IsColliderDebugVisible);
	m_upBattleRuntime->SetRenderingDemosVisible(m_IsRenderingDemosVisible);
	m_upBattleRuntime->Create(LoadCombatTuningFromDisk);

	ApplyWorkingLevelToRuntime();
	ApplyWorkingLocomotion();
}

void DevelopMain::ApplyWorkingLevelToRuntime()
{
	if (!m_upBattleRuntime || !m_upLevelEditor) { return; }
	m_upBattleRuntime->ApplyLevelDesc(m_upLevelEditor->BuildLevelDesc(), m_upLevelEditor->GetCurrentPath());
}

void DevelopMain::CaptureWorkingLocomotion()
{
	if (!m_upBattleRuntime) { return; }
	if (const Player* cp_player = m_upBattleRuntime->GetPlayer()) {
		m_WorkingRunMoveSpeed       = cp_player->GetRunMoveSpeed();
		m_WorkingRunAutoAnimSpeed   = cp_player->IsRunAutoAnimSpeed();
		m_WorkingRunManualAnimSpeed = cp_player->GetRunManualAnimSpeed();
		m_WorkingFootIKDebugEnabled = cp_player->IsFootIKDebugEnabled();
		m_HasWorkingLocomotion      = true;
	}
}

void DevelopMain::ApplyWorkingLocomotion()
{
	if (!m_HasWorkingLocomotion || !m_upBattleRuntime) { return; }
	if (Player* p_player = m_upBattleRuntime->GetPlayer()) {
		p_player->SetRunMoveSpeed(m_WorkingRunMoveSpeed);
		p_player->SetRunAutoAnimSpeed(m_WorkingRunAutoAnimSpeed);
		p_player->SetRunManualAnimSpeed(m_WorkingRunManualAnimSpeed);
		p_player->SetFootIKDebugEnabled(m_WorkingFootIKDebugEnabled);
	}
}

void DevelopMain::Update()
{
	UpdateDebugInput();

	if (!m_upBattleRuntime) { return; }

	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();

	UpdateDebugCameraToggle();
	m_upBattleRuntime->UpdateSceneCamera(p_dx12, true);
	m_upBattleRuntime->UpdateSceneLight(p_dx12, true);

	if (p_dx12) {
		Profiler::TraceScope trace_device{ Profiler::eTraceStage::DeviceUpdate };
		p_dx12->Update();
	}

	if (m_IsPlaytesting) {
		// 試遊中はPauseアクション(ESC/コントローラーStart)で一時停止をトグルできる.
		if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
			if (!m_upBattleRuntime->IsGameOver() && p_pad->IsActionDown(VirtualPad::eGameAction::Pause)) {
				GameTime::SetPaused(!GameTime::IsPaused());
			}
		}

		if (GameTime::IsPaused()) {
			ImGui::Begin("Pause", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
			ImGui::Text("PAUSED (Press ESC/Start to resume)");
			if (ImGui::Button(IMGUI_JP("編集へ戻る"))) {
				ImGui::End();
				ReturnToEditMode();
				UpdateDebugTools();
				return;
			}
			ImGui::End();
		}

		(void)m_upBattleRuntime->UpdateBattleResult(p_dx12, false);
		m_upBattleRuntime->UpdateCombatFrame(p_dx12, GameTime::IsPaused());
	}
	else {
		// 編集モード中は戦闘AIや攻撃判定を動かさず、配置プレビューとエディター再生だけを更新する.
		m_upBattleRuntime->UpdateEditPreviewFrame();
	}

	const bool is_paused = GameTime::IsPaused();
	UpdateDebugWorld(is_paused);
	UpdateDebugTools();
}

void DevelopMain::UpdateDebugInput()
{
	// F1でアニメーション調整シーンへ切り替える.
	if (Input::IsKeyDown(VK_F1)) {
		if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) {
			p_scene_manager->LoadScene(SceneManager::eList::AnimationTuning);
		}
	}

	// F7で撃破シーケンスを強制発動する(試遊中の演出確認用デバッグキー).
	if (m_IsPlaytesting && Input::IsKeyDown(VK_F7) && m_upBattleRuntime) {
		m_upBattleRuntime->DebugStartFinisherSequence();
	}

	// 試遊中のみai_command.txtの移動軸上書きを反映する.
	if (m_IsPlaytesting) {
		static int s_AiCommandPollFrame = 0;
		if (++s_AiCommandPollFrame % 10 == 0)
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

	// Game View・Scene Viewのパネル(カメラ更新より先に描画し、サイズ・ホバー状態を今フレーム分に更新する).
	GameView::Draw();
	EditorSceneView::Draw();
}

void DevelopMain::UpdateDebugCameraToggle()
{
	if (!m_upBattleRuntime) { return; }
	if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>()) {
		// F2でDebug⇔通常カメラを切り替える.
		if (Input::IsKeyDown(VK_F2)) {
			const bool is_debug_active = (p_camera_manager->GetActive() == static_cast<CameraBase*>(m_upBattleRuntime->GetDebugCamera()));
			p_camera_manager->SetActive(is_debug_active ? "LockOn" : "Debug");
		}

		// F3でThird⇔LockOnカメラをトグルする.
		if (Input::IsKeyDown(VK_F3)) {
			const bool is_lock_on_active = (p_camera_manager->GetActive() == static_cast<CameraBase*>(m_upBattleRuntime->GetLockOnCamera()));
			p_camera_manager->SetActive(is_lock_on_active ? "Third" : "LockOn");
		}
	}
}

void DevelopMain::UpdateDebugWorld(bool IsPaused)
{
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

		if (m_upBattleRuntime && m_upBattleRuntime->GetPlayer()) {
			m_upBattleRuntime->GetPlayer()->SetEntityHandle(s_EcsSampleWorld.CreateEntity());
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

	if (m_IsPlaytesting && !IsPaused && m_upBattleRuntime && !m_upBattleRuntime->IsGameOver()) {
		s_EcsSampleWorld.RunSystems(GameTime::GetDeltaTime());
		s_EcsSampleWorld.FlushDestroyed();
	}
}

void DevelopMain::UpdateDebugTools()
{
	if (!ImGui::GetIO().WantTextInput && (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0) {
		if (Input::IsKeyDown('1')) { ApplyLayoutPreset(LayoutPreset::Default); }
		if (Input::IsKeyDown('2')) { ApplyLayoutPreset(LayoutPreset::Game); }
	}

	bool request_start_playtest = false;
	bool request_return_to_edit = false;
	bool request_apply_level    = false;

	if (ImGui::BeginMainMenuBar()) {
		if (ImGui::BeginMenu(IMGUI_JP("ウィンドウ"))) {
			ImGui::SeparatorText(IMGUI_JP("システム"));
			ImGui::MenuItem(IMGUI_JP("プロファイラー"), nullptr, &Profiler::Instance().OpenRef());
			ImGui::MenuItem(IMGUI_JP("コンソール"),  nullptr, &DebugConsole::OpenRef());
			ImGui::MenuItem(IMGUI_JP("プレイテスト記録"), nullptr, &PlaytestRecorder::Instance().OpenRef());

			ImGui::SeparatorText(IMGUI_JP("表示"));
			ImGui::MenuItem(IMGUI_JP("ゲームビュー"),   nullptr, &GameView::OpenRef());
			ImGui::MenuItem(IMGUI_JP("シーンビュー"),  nullptr, &EditorSceneView::OpenRef());
			if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) {
				ImGui::MenuItem(IMGUI_JP("シーン切り替え"), nullptr, &p_scene_manager->ScenePanelOpenRef());
			}
			if (ImGui::MenuItem(IMGUI_JP("描画デモ"), nullptr, &m_IsRenderingDemosVisible)) {
				if (m_upBattleRuntime) { m_upBattleRuntime->SetRenderingDemosVisible(m_IsRenderingDemosVisible); }
			}

			ImGui::SeparatorText(IMGUI_JP("戦闘"));
			if (m_upCombatTuningEditor) { ImGui::MenuItem(IMGUI_JP("戦闘調整エディター"), nullptr, &m_upCombatTuningEditor->OpenRef()); }
			ImGui::MenuItem(IMGUI_JP("戦闘デバッグHUD"), nullptr, &CombatDebugHud::OpenRef());
			ImGui::MenuItem(IMGUI_JP("プレイヤーの移動設定"), nullptr, &m_IsLocomotionOpen);
			if (ImGui::MenuItem(IMGUI_JP("当たり判定の表示"), nullptr, &m_IsColliderDebugVisible)) {
				if (m_upBattleRuntime) { m_upBattleRuntime->SetColliderDebugVisible(m_IsColliderDebugVisible); }
			}

			ImGui::SeparatorText(IMGUI_JP("ステージ"));
			if (m_upLevelEditor) { ImGui::MenuItem(IMGUI_JP("レベルエディター"), nullptr, &m_upLevelEditor->OpenRef()); }

			ImGui::SeparatorText(IMGUI_JP("音声・エフェクト"));
			if (m_upSoundEventEditor) { ImGui::MenuItem(IMGUI_JP("効果音エディター"), nullptr, &m_upSoundEventEditor->OpenRef()); }
			if (m_upParticleEditor)   { ImGui::MenuItem(IMGUI_JP("パーティクルエディター"), nullptr, &m_upParticleEditor->OpenRef()); }

			ImGui::SeparatorText(IMGUI_JP("演出"));
			if (m_upCutSceneEditor) { ImGui::MenuItem(IMGUI_JP("カットシーンエディター"), nullptr, &m_upCutSceneEditor->OpenRef()); }

			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu(IMGUI_JP("レイアウト"))) {
			if (ImGui::MenuItem(IMGUI_JP("既定"), "Ctrl+1", m_LayoutPreset == LayoutPreset::Default)) { ApplyLayoutPreset(LayoutPreset::Default); }
			if (ImGui::MenuItem(IMGUI_JP("プレイ用"), "Ctrl+2", m_LayoutPreset == LayoutPreset::Game)) { ApplyLayoutPreset(LayoutPreset::Game); }
			ImGui::EndMenu();
		}
		if (ImGui::BeginMenu(IMGUI_JP("アニメーション確認"))) {
			if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) {
				if (ImGui::MenuItem(IMGUI_JP("アニメーション調整"), "F1")) { p_scene_manager->LoadScene(SceneManager::eList::AnimationTuning); }
				if (ImGui::MenuItem(IMGUI_JP("モーション比較"))) { p_scene_manager->LoadScene(SceneManager::eList::MotionCompare); }
				if (ImGui::MenuItem(IMGUI_JP("アニメーション連続再生"))) { p_scene_manager->LoadScene(SceneManager::eList::AnimationSequence); }
			}
			ImGui::EndMenu();
		}

		ImGui::Separator();
		if (!m_IsPlaytesting) {
			if (ImGui::Button(IMGUI_JP("試す"))) {
				request_start_playtest = true;
			}
			if (ImGui::Button(IMGUI_JP("配置を反映"))) {
				request_apply_level = true;
			}
			ImGui::TextDisabled(IMGUI_JP("[編集モード]"));
		}
		else {
			if (ImGui::Button(IMGUI_JP("編集へ戻る"))) {
				request_return_to_edit = true;
			}
			if (ImGui::Button(IMGUI_JP("最初から試す"))) {
				request_start_playtest = true;
			}
			ImGui::TextColored(ImVec4(0.35f, 0.9f, 0.45f, 1.0f), IMGUI_JP("[試遊中]"));
		}
		ImGui::EndMainMenuBar();
	}

	if (m_upCutSceneEditor) {
		m_upCutSceneEditor->Draw();

		CutScenePlayer* p_cut_scene_player = m_upBattleRuntime ? m_upBattleRuntime->GetCutScenePlayer() : nullptr;
		if (p_cut_scene_player && p_cut_scene_player->IsPlaying()) {
			ImGui::Begin(IMGUI_JP("カットシーン再生###Cut Scene Player"), nullptr, ImGuiWindowFlags_AlwaysAutoResize);
			ImGui::Text(IMGUI_JP("再生中: %.2f秒"), p_cut_scene_player->GetElapsedTime());
			if (ImGui::Button(IMGUI_JP("強制停止"))) {
				p_cut_scene_player->Stop();
				if (auto* p_post_process = ServiceLocator::Get<PostProcessPipeline>()) {
					p_post_process->ClearFinisherImpact();
				}
			}
			ImGui::End();
		}
	}

	if (m_upLevelEditor) {
		m_upLevelEditor->Draw();
	}

	if (m_upCombatTuningEditor) {
		m_upCombatTuningEditor->Draw();
	}

	static bool s_CustomCommandsRegistered = false;
	if (!s_CustomCommandsRegistered) {
		if (DebugConsole* p_console = ServiceLocator::Get<DebugConsole>()) {
			s_CustomCommandsRegistered = true;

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
			p_console->RegisterCommand("lang", [](const DebugConsole::CommandArgs& Args) {
				if (Args.size() < 2) { return; }
				LocalizationTable::Instance().SetLanguage(Args[1]);
			});
			p_console->RegisterCommand("ai_move", [](const DebugConsole::CommandArgs& Args) {
				if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
					if (Args.size() < 3) { return; }
					const float x = static_cast<float>(std::atof(Args[1].c_str()));
					const float y = static_cast<float>(std::atof(Args[2].c_str()));
					p_pad->SetDebugMoveOverride(DirectX::XMFLOAT2{ x, y });
				}
			});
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
			p_console->RegisterCommand("cursor_track", [](const DebugConsole::CommandArgs& Args) {
				if (Args.size() < 2) { return; }
				ThirdPersonCamera::SetCursorTrackingEnabled(std::atoi(Args[1].c_str()) != 0);
			});
		}
	}

	if (m_upParticleEditor) {
		m_upParticleEditor->Draw();
	}

	if (m_upSoundEventEditor) {
		m_upSoundEventEditor->Draw();
	}

	if (Input::IsKeyDown(VK_F9)) {
		PlaytestRecorder::Instance().Toggle();
		PlaytestRecorder::Instance().OpenRef() = true;
	}
	if (m_IsPlaytesting) {
		PlaytestRecorder::Instance().Tick();
	}
	PlaytestRecorder::Instance().DrawImGui();

	if (m_IsPlaytesting && m_upBattleRuntime) {
		DirectX12* p_dx12_for_result = ServiceLocator::Get<DirectX12>();
		const bool is_rewind_playing = p_dx12_for_result && p_dx12_for_result->IsRewindActive();
		if (m_upBattleRuntime->IsGameOver() && !is_rewind_playing && !m_upBattleRuntime->IsFinisherPlaying()) {
			ImGui::Begin("Game Result", nullptr, ImGuiWindowFlags_AlwaysAutoResize);
			ImGui::TextUnformatted(m_upBattleRuntime->IsPlayerWinner() ? "WIN" : "LOSE");
			if (ImGui::Button(IMGUI_JP("もう一度試す"))) {
				request_start_playtest = true;
			}
			ImGui::SameLine();
			if (ImGui::Button(IMGUI_JP("編集へ戻る"))) {
				request_return_to_edit = true;
			}
			ImGui::End();
		}
	}

	Player* p_player = m_upBattleRuntime ? m_upBattleRuntime->GetPlayer() : nullptr;
	Boss* p_boss = m_upBattleRuntime ? m_upBattleRuntime->GetBoss() : nullptr;
	CombatDebugHud::Draw(p_player, p_boss);

	if (m_IsLocomotionOpen) {
		if (Player* p_locomotion_player = ServiceLocator::Get<Player>()) {
			if (ImGui::Begin("Player Locomotion", &m_IsLocomotionOpen, ImGuiWindowFlags_AlwaysAutoResize)) {
				float run_speed = p_locomotion_player->GetRunMoveSpeed();
				if (ImGui::SliderFloat("Move Speed", &run_speed, 0.0f, 16.0f)) {
					p_locomotion_player->SetRunMoveSpeed(run_speed);
					CaptureWorkingLocomotion();
				}
				bool auto_anim = p_locomotion_player->IsRunAutoAnimSpeed();
				if (ImGui::Checkbox("Auto animation speed", &auto_anim)) {
					p_locomotion_player->SetRunAutoAnimSpeed(auto_anim);
					CaptureWorkingLocomotion();
				}
				float manual_speed = p_locomotion_player->GetRunManualAnimSpeed();
				ImGui::BeginDisabled(auto_anim);
				if (ImGui::SliderFloat("Manual speed", &manual_speed, 0.1f, 3.0f)) {
					p_locomotion_player->SetRunManualAnimSpeed(manual_speed);
					CaptureWorkingLocomotion();
				}
				ImGui::EndDisabled();
				ImGui::Text("Run playback: %.2fx", static_cast<double>(p_locomotion_player->GetDebugRunAnimSpeed()));
			}
			ImGui::End();
		}
	}

	if (request_return_to_edit) {
		ReturnToEditMode();
	}
	else if (request_start_playtest) {
		StartPlaytest();
	}
	else if (request_apply_level) {
		ApplyWorkingLevelToRuntime();
	}
}

void DevelopMain::ApplyLayoutPreset(LayoutPreset Preset)
{
	const bool is_default = (Preset == LayoutPreset::Default);
	Profiler::Instance().OpenRef() = is_default;
	DebugConsole::OpenRef() = is_default;
	GameView::OpenRef() = true;
	EditorSceneView::OpenRef() = is_default;
	if (m_upCombatTuningEditor) { m_upCombatTuningEditor->OpenRef() = is_default; }
	CombatDebugHud::OpenRef() = false;
	if (m_upLevelEditor) { m_upLevelEditor->OpenRef() = is_default; }
	if (m_upSoundEventEditor) { m_upSoundEventEditor->OpenRef() = is_default; }
	if (m_upParticleEditor) { m_upParticleEditor->OpenRef() = is_default; }
	if (m_upCutSceneEditor) { m_upCutSceneEditor->OpenRef() = is_default; }
	m_IsLocomotionOpen = is_default;
	m_IsColliderDebugVisible = is_default;
	if (m_upBattleRuntime) { m_upBattleRuntime->SetColliderDebugVisible(m_IsColliderDebugVisible); }
	PlaytestRecorder::Instance().OpenRef() = is_default;
	if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) {
		p_scene_manager->ScenePanelOpenRef() = is_default;
	}
	m_LayoutPreset = Preset;
}

void DevelopMain::LateUpdate()
{
	if (m_upBattleRuntime) {
		m_upBattleRuntime->LateUpdate();
	}
}

void DevelopMain::Draw()
{
	if (m_upBattleRuntime) {
		m_upBattleRuntime->Draw(m_IsPlaytesting);
	}
}

#endif
