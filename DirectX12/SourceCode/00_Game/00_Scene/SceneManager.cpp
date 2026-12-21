#include "SceneManager.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <stdexcept>
#include <string>

#include <Windows.h>
#if _DEBUG
#include <shellapi.h>
#endif

#include "00_Game/00_Scene/00_Base/SceneBase.h"
#include "00_Game/00_Scene/00_Title/TitleScene.h"
#include "00_Game/00_Scene/10_Main/MainScene.h"
#include "00_Game/00_Scene/Ex_Test/MotionCompare/GameplayReplayScene.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/20_Render/PostProcess/PostProcessPipeline.h"
#include "00_Game/50_Input/Input.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

#if _DEBUG
#include "00_Game/00_Scene/Ex_Test/AnimationTuning/AnimationTuningScene.h"
#include "00_Game/00_Scene/Ex_Test/DevelopMain/DevelopMain.h"
#include "00_Game/00_Scene/Ex_Test/Hrc/HrcDemoScene.h"
#include "00_Game/00_Scene/Ex_Test/MotionCompare/MotionCompareScene.h"
#include "00_Game/00_Scene/Ex_Test/MotionCompare/PlayerAnimationProbeScene.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#endif

// 初期化.
SceneManager::SceneManager() noexcept
	: m_upScene				{}
	, m_NextSceneID			{ eList::_MAX }
	, m_ContinueCount		{ 0 }
#if _DEBUG
	, m_CurrentSceneID		{ eList::_MAX }
	, m_IsScenePanelOpen	{ false }
#endif
{
}

// SceneBaseの完全型が必要なため、このファイルで破棄を定義.
SceneManager::~SceneManager() noexcept = default;

// 初期シーンを読み込み、検証設定を反映.
void SceneManager::LoadData(eList InitialScene)
{
	m_ContinueCount = 0;
#if _DEBUG
	if (GetEnvironmentVariableW(L"SENZAN_HRC_PREVIEW", nullptr, 0) > 1) {
		if (GetEnvironmentVariableW(L"SENZAN_GAMEPLAY_REPLAY", nullptr, 0) > 1 ||
			GetEnvironmentVariableW(L"SENZAN_PARRY_PREVIEW", nullptr, 0) > 1 ||
			GetEnvironmentVariableW(L"SENZAN_STATE_EDITOR_PROBE", nullptr, 0) > 1 ||
			GetEnvironmentVariableW(L"SENZAN_PLAYER_PROBE", nullptr, 0) > 1 ||
			GetEnvironmentVariableW(L"SENZAN_MOTION_PROBE", nullptr, 0) > 1) {
			throw std::runtime_error("HRC preview conflicts with another probe.");
		}
		InitialScene = eList::HrcDemo;
	}
	else if (GetEnvironmentVariableW(L"SENZAN_PARRY_PREVIEW", nullptr, 0) > 1 ||
		GetEnvironmentVariableW(L"SENZAN_STATE_EDITOR_PROBE", nullptr, 0) > 1) {
		if (GetEnvironmentVariableW(L"SENZAN_GAMEPLAY_REPLAY", nullptr, 0) > 1 ||
			GetEnvironmentVariableW(L"SENZAN_PLAYER_PROBE", nullptr, 0) > 1 ||
			GetEnvironmentVariableW(L"SENZAN_MOTION_PROBE", nullptr, 0) > 1) {
			throw std::runtime_error("AnimationTuning preview probe conflicts with another probe.");
		}
		InitialScene = eList::AnimationTuning;
	}
	else { InitialScene = SelectDebugInitialScene(InitialScene); }
#endif
	MakeScene(InitialScene);
#if _DEBUG
	LoadDebugPlayerProbe();
#endif
	char* p_replay_dir = nullptr;
	std::size_t replay_dir_size = 0;
	if (_dupenv_s(&p_replay_dir, &replay_dir_size, "SENZAN_GAMEPLAY_REPLAY") == 0) {
		std::unique_ptr<char, decltype(&std::free)> replay_directory{ p_replay_dir, &std::free };
		if (p_replay_dir && p_replay_dir[0] != '\0') {
			const bool simultaneous = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE", nullptr, 0) > 1 ||
				GetEnvironmentVariableA("SENZAN_MOTION_PROBE", nullptr, 0) > 1;
			if (simultaneous) {
				throw std::runtime_error("SENZAN_GAMEPLAY_REPLAY conflicts with probe environment");
			}
			bool capture = false;
			char capture_value[16]{};
			const DWORD capture_len = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_CAPTURE", capture_value, sizeof(capture_value));
			if (capture_len >= sizeof(capture_value)) {
				throw std::runtime_error("SENZAN_GAMEPLAY_REPLAY_CAPTURE value too long");
			}
			if (capture_len > 0) {
				if (std::strcmp(capture_value, "0") == 0) { capture = false; }
				else if (std::strcmp(capture_value, "1") == 0) { capture = true; }
				else {
					throw std::runtime_error(std::string("Unknown SENZAN_GAMEPLAY_REPLAY_CAPTURE: ") + capture_value);
				}
			}
			m_upScene = std::make_unique<GameplayReplayScene>(std::filesystem::path(p_replay_dir), capture);
		}
	}
	if (m_upScene) {
		m_upScene->Initialize();
		m_upScene->Create();
	}
}

// シーンの切り替えを予約.
void SceneManager::LoadScene(eList Scene) noexcept
{
	m_NextSceneID = Scene;
}

// コンテニュー回数を進めて再挑戦を予約.
void SceneManager::RetryMainScene() noexcept
{
	if (m_NextSceneID != eList::_MAX) { return; }
	m_ContinueCount = std::min(m_ContinueCount + 1, 4);
	LoadScene(eList::MainScene);
}

// 予約したシーンの切り替えと更新.
void SceneManager::Update()
{
	bool scene_loaded = false;
	// 予約中をUpdate()実行中にしない.
	if (m_NextSceneID != eList::_MAX) {
		eList next = m_NextSceneID;
		m_NextSceneID = eList::_MAX;

		// 遷移や再読込で前の画面演出を持ち越さない.
		if (PostProcessPipeline* p_post_process = ServiceLocator::Get<PostProcessPipeline>()) {
			p_post_process->ClearJustDodgeCircle();
			p_post_process->ClearFinisherImpact();
		}

		// GPUがまだ参照中かもしれない旧シーンのリソースを破棄する前に完了を待つ.
		if (DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>()) {
			p_dx12->WaitForGPU();
			p_dx12->ResetRewindHistory();
		}

		m_upScene.reset();
		if (DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>()) {
			p_dx12->ClearTextureCacheAfterGpuIdle();
		}
		MakeScene(next);
		if (m_upScene) {
			m_upScene->Initialize();
			m_upScene->Create();
			scene_loaded = true;
		}
	}

	if (m_upScene) {
		if (!GameplayReplayScene::ObserveRetryBeforeUpdate(m_upScene.get(), scene_loaded)) { return; }
		m_upScene->Update();
		m_upScene->LateUpdate();
	}

#if _DEBUG
	DrawDebugScenePanel();
#endif
}

// 現在のシーンを描画.
void SceneManager::Draw()
{
	if (m_upScene) {
		m_upScene->Draw();
		GameplayReplayScene::ObserveRetryAfterDraw(m_upScene.get());
	}
}

// タイトルの最前面UIを描画.
void SceneManager::DrawTitleOverlay()
{
	if (TitleScene* p_title = dynamic_cast<TitleScene*>(m_upScene.get())) { p_title->DrawOverlay(); }
}

// タイトル表示中か確認.
bool SceneManager::IsTitleActive() const noexcept
{
	const TitleScene* cp_title = dynamic_cast<const TitleScene*>(m_upScene.get());
	return cp_title && cp_title->IsTitleActive();
}

#if _DEBUG
// オフスクリーンGameViewを使う調整シーンが有効か確認.
bool SceneManager::IsAnimationTuningActive() const noexcept
{
	if (m_CurrentSceneID == eList::MotionCompare || m_CurrentSceneID == eList::AnimationSequence) { return true; }
	if (m_CurrentSceneID == eList::AnimationTuning)
	{
		const auto* cp_tuning = dynamic_cast<const AnimationTuningScene*>(m_upScene.get());
		return cp_tuning && cp_tuning->IsParryPreviewOpen();
	}
	return false;
}

// 全画面の専用ステートエディターが有効か確認.
bool SceneManager::IsStandaloneStateEditorActive() const noexcept
{
	if (m_CurrentSceneID != eList::AnimationTuning) { return false; }
	const auto* cp_tuning = dynamic_cast<const AnimationTuningScene*>(m_upScene.get());
	return cp_tuning && !cp_tuning->IsParryPreviewOpen();
}

// 固定リプレイを取得.
GameplayReplayScene* SceneManager::GetDebugFixedReplay() const noexcept
{
	GameplayReplayScene* p_replay = dynamic_cast<GameplayReplayScene*>(m_upScene.get());
	return p_replay && p_replay->IsFixedQaMode() ? p_replay : nullptr;
}

#endif

// 指定したシーンを生成.
void SceneManager::MakeScene(eList Scene)
{
#if _DEBUG
	m_CurrentSceneID = Scene;
#endif // _DEBUG.

	switch (Scene) {
		case eList::MainScene:
			m_upScene = std::make_unique<MainScene>();
			break;

#if _DEBUG
		case eList::DevelopMain:
			m_upScene = std::make_unique<DevelopMain>();
			break;
		case eList::AnimationTuning:
			m_upScene = std::make_unique<AnimationTuningScene>();
			break;
		case eList::MotionCompare:
			m_upScene = std::make_unique<MotionCompareScene>();
			break;
		case eList::AnimationSequence:
			m_upScene = std::make_unique<MotionCompareScene>(true);
			break;
		case eList::HrcDemo:
			m_upScene = std::make_unique<HrcDemoScene>();
			break;
#endif // _DEBUG.

		case eList::Title:
			m_ContinueCount = 0;
			m_upScene = std::make_unique<TitleScene>();
			break;

		case eList::_MAX:
		default:
			break;
	}
}

#if _DEBUG
// 起動引数に--devが含まれるか確認.
bool SceneManager::HasDevelopmentLaunchArg() noexcept
{
	int argc = 0;
	LPWSTR* p_argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	if (!p_argv) { return false; }

	bool has_dev = false;
	for (int i = 1; i < argc; ++i) {
		if (p_argv[i] && std::wcscmp(p_argv[i], L"--dev") == 0) {
			has_dev = true;
			break;
		}
	}
	LocalFree(p_argv);
	return has_dev;
}

// 検証設定から初期シーンを選択.
SceneManager::eList SceneManager::SelectDebugInitialScene(eList InitialScene)
{
	const bool has_dev_arg = HasDevelopmentLaunchArg();
	const bool has_motionbricks_env = GetEnvironmentVariableW(L"SENZAN_MB_MAP", nullptr, 0) > 1;
	const bool has_replay_env = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY", nullptr, 0) > 1;
	const bool has_player_probe_env = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE", nullptr, 0) > 1;
	const bool has_motion_probe_env = GetEnvironmentVariableA("SENZAN_MOTION_PROBE", nullptr, 0) > 1;
	const bool has_title_probe_env = GetEnvironmentVariableA("SENZAN_TITLE_PROBE", nullptr, 0) > 1;
	if (has_dev_arg && (has_replay_env || has_player_probe_env || has_motion_probe_env || has_title_probe_env || has_motionbricks_env)) {
		throw std::runtime_error("--dev conflicts with QA/probe environment");
	}
	if (has_dev_arg) {
		return eList::DevelopMain;
	}

	if (has_motionbricks_env) { return eList::MotionCompare; }
	char* p_probe_path = nullptr;
	std::size_t probe_path_size = 0;
	if (_dupenv_s(&p_probe_path, &probe_path_size, "SENZAN_MOTION_PROBE") == 0) {
		if (p_probe_path && p_probe_path[0] != '\0') {
			InitialScene = GetEnvironmentVariableA("SENZAN_ANIMATION_SEQUENCE", nullptr, 0) > 1
				? eList::AnimationSequence : eList::MotionCompare;
		}
		std::free(p_probe_path);
	}
	return InitialScene;
}

// Player検証用のシーンを読み込む.
void SceneManager::LoadDebugPlayerProbe()
{
	char* p_player_probe = nullptr;
	std::size_t player_probe_size = 0;
	if (_dupenv_s(&p_player_probe, &player_probe_size, "SENZAN_PLAYER_PROBE") == 0) {
		if (p_player_probe && p_player_probe[0] != '\0') {
			m_CurrentSceneID = eList::MainScene;
			const bool isolate_damage = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_ISOLATE", nullptr, 0) > 1;
			const bool movement_probe = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_MOVEMENT", nullptr, 0) > 1;
			m_upScene = std::make_unique<PlayerAnimationProbeScene>(std::filesystem::path(p_player_probe), isolate_damage, movement_probe);
		}
		std::free(p_player_probe);
	}
}

// シーン切り替えパネルを描画.
void SceneManager::DrawDebugScenePanel()
{
	if (m_CurrentSceneID == eList::Title && !IsTitleActive()) { m_CurrentSceneID = eList::MainScene; }
	if (!IsDevelopmentSceneActive() && m_CurrentSceneID != eList::HrcDemo) { return; }
	// タイムライン編集画面は専用レイアウト内で操作し、ImGuiの切替窓を重ねない.
	if (m_CurrentSceneID == eList::AnimationTuning) { return; }
	const char* scene_name = IMGUI_JP("不明");
	switch (m_CurrentSceneID) {
		case eList::DevelopMain:       scene_name = IMGUI_JP("開発シーン"); break;
		case eList::MainScene:         scene_name = IMGUI_JP("メインシーン"); break;
		case eList::AnimationTuning:   scene_name = IMGUI_JP("アニメーション調整"); break;
		case eList::MotionCompare:     scene_name = IMGUI_JP("モーション比較"); break;
		case eList::AnimationSequence: scene_name = IMGUI_JP("アニメーション連続再生"); break;
		case eList::HrcDemo:         scene_name = "HRC 2D"; break;
		default: break;
	}

	// DevelopMainのみWindowメニューで閉じられる(他の検証シーンは切替手段確保のため常時表示).
	const bool is_develop_main = (m_CurrentSceneID == eList::DevelopMain);
	if (!is_develop_main || m_IsScenePanelOpen) {
		// 初回は他のデバッグウィンドウを避けた位置に置く.
		ImGui::SetNextWindowPos(ImVec2(20.0f, 290.0f), ImGuiCond_FirstUseEver);
		if (m_CurrentSceneID == eList::AnimationSequence) {
			ImGui::SetNextWindowPos(ImVec2(20.0f, 390.0f), ImGuiCond_Always);
		}
		ImGui::SetNextWindowSize(ImVec2(240.0f, 258.0f), ImGuiCond_Once);
		if (ImGui::Begin(IMGUI_JP("シーン切り替え###Scene"), is_develop_main ? &m_IsScenePanelOpen : nullptr)) {
			ImGui::Text(IMGUI_JP("表示中: %s"), scene_name);
			ImGui::Separator();
			if (ImGui::Button(IMGUI_JP("開発シーン"))) { LoadScene(eList::DevelopMain); }
			if (ImGui::Button(IMGUI_JP("アニメーション調整"))) { LoadScene(eList::AnimationTuning); }
			if (ImGui::Button(IMGUI_JP("モーション比較"))) { LoadScene(eList::MotionCompare); }
			if (ImGui::Button(IMGUI_JP("アニメーション連続再生"))) { LoadScene(eList::AnimationSequence); }
			if (ImGui::Button(IMGUI_JP("タイトル(通常プレイ)"))) { LoadScene(eList::Title); }
			if (ImGui::Button("HRC 2D")) { LoadScene(eList::HrcDemo); }
		}
		ImGui::End();
	}
}
#endif
