#include "AnimationTuningScene.h"

#include <array>
#include <cmath>
#include <fstream>
#include <sstream>
#include <stdexcept>

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MmdlRenderer.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"
#include "10_Ggraphic/20_Render/Sprite/SpriteRenderer.h"
#include "10_Ggraphic/20_Render/Sprite/TextRenderer.h"
#if _DEBUG
#include <DirectXTex.h>
#include "10_Ggraphic/20_Render/Debug/DebugGrid.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "ParryContactPreview.h"
#endif
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/30_Camera/30_Debug/DebugCamera.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/50_Input/Input.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/Debug/Imgui/ActionTimelineEditor.h"
#include "99_Utility/Debug/Imgui/ModelPreviewPanel.h"
#include "99_Utility/Debug/Imgui/PlayerClipAuthoring.h"
#include "00_Game/00_Scene/SceneManager.h"

#if _DEBUG
namespace {
	// ファイルをバイナリ文字列として丸ごと読み込む.
	std::string ReadWholeTextFile(const std::filesystem::path& Path)
	{
		std::ifstream stream(Path, std::ios::binary);
		if (!stream) { return {}; }
		std::ostringstream buffer{};
		buffer << stream.rdbuf();
		return buffer.str();
	}

	/**********************************************************
	* @brief     : バイナリ文字列をファイルへ上書き保存する.
	* @param[in] : Path    保存先パス.
	* @param[in] : Content 書き出す内容.
	* @return    : bool    書き込みに成功した場合true.
	**********************************************************/
	bool WriteWholeTextFile(const std::filesystem::path& Path, const std::string& Content)
	{
		std::ofstream stream(Path, std::ios::binary | std::ios::trunc);
		if (!stream) { return false; }
		stream.write(Content.data(), static_cast<std::streamsize>(Content.size()));
		return static_cast<bool>(stream);
	}

	/**********************************************************
	* @brief        : 現在のバックバッファをPNG画像として保存する.
	* @param[in,out]: Device   描画デバイス.
	* @param[in]    : FilePath 保存先PNGパス.
	**********************************************************/
	void SaveBackBufferPng(DirectX12& Device, const std::filesystem::path& FilePath)
	{
		Device.WaitForGPU();
		D3D12_COMMAND_QUEUE_DESC desc{};
		desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
		MyComPtr<ID3D12CommandQueue> queue{};
		if (FAILED(Device.GetDevice()->CreateCommandQueue(&desc, IID_PPV_ARGS(queue.ReleaseAndGetAddressOf()))))
		{
			throw std::runtime_error("Cannot create state editor probe capture queue.");
		}
		DirectX::ScratchImage image{};
		if (FAILED(DirectX::CaptureTexture(queue.Get(), Device.GetBackBuffer(Device.GetFrameIndex()), false, image,
			D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_PRESENT)) || image.GetImageCount() != 1)
		{
			throw std::runtime_error("Cannot capture state editor back buffer.");
		}
		if (FAILED(DirectX::SaveToWICFile(*image.GetImages(), DirectX::WIC_FLAGS_NONE,
			DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG), FilePath.c_str())))
		{
			throw std::runtime_error("Cannot save state editor screenshot.");
		}
	}
}
#endif

// 初期化.
AnimationTuningScene::AnimationTuningScene()
	: m_pMmdlRenderer       {}
	, m_upSpriteRenderer    {}
	, m_upTextRenderer      {}
	, m_upModelPreviewPanel {}
#if _DEBUG
	, m_upDebugGrid              {}
	, m_upParryPreview           {}
	, m_IsParryPreviewOpen       { false }
	, m_ProbeOutputDir           {}
	, m_Attack1Backup            {}
	, m_Attack2Backup            {}
	, m_ProbeWarmupFrames        { 8 }
	, m_ProbeStage               { 0 }
	, m_ProbeFrameRendered       { false }
	, m_ProbeFinished            { false }
	, m_ProbeDodgeExistedBefore  { false }
#endif
{
}

// 終了.
AnimationTuningScene::~AnimationTuningScene()
{
}

// 初期化.
void AnimationTuningScene::Initialize()
{
}

// シーンの生成.
void AnimationTuningScene::Create()
{
	DirectX12* p_dx12{ ServiceLocator::Get<DirectX12>() };

	// 攻撃の踏み込みと剣判定を確認する基準カメラを登録する.
	if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>()) {
		auto up_camera = std::make_unique<DebugCamera>();
		up_camera->SetPosition({ 2.1f, 1.95f, -6.8f });
		up_camera->SetLook({ 2.1f, 1.25f, 0.0f });
		up_camera->SetPitch(std::atan2(0.70f, 6.8f));
		up_camera->UpdateViewProjection();
		p_camera_manager->Register("Debug", std::move(up_camera));
		p_camera_manager->SetActive("Debug");
	}

	m_pMmdlRenderer = std::make_shared<MmdlRenderer>(*p_dx12);
	m_upSpriteRenderer = std::make_unique<SpriteRenderer>(*p_dx12);
	m_upTextRenderer = std::make_unique<TextRenderer>(*m_upSpriteRenderer);
#if _DEBUG
	m_upDebugGrid = std::make_unique<DebugGrid>(*p_dx12);
	m_IsParryPreviewOpen = GetEnvironmentVariableW(L"SENZAN_PARRY_PREVIEW", nullptr, 0) > 1;
	std::array<wchar_t, 1024> probe_dir{};
	const DWORD probe_len = GetEnvironmentVariableW(L"SENZAN_STATE_EDITOR_PROBE",
		probe_dir.data(), static_cast<DWORD>(probe_dir.size()));
	if (probe_len >= probe_dir.size()) {
		throw std::runtime_error("SENZAN_STATE_EDITOR_PROBE path is too long.");
	}
	if (probe_len > 0) {
		m_ProbeOutputDir = probe_dir.data();
		std::filesystem::create_directories(m_ProbeOutputDir);
		m_Attack1Backup = ReadWholeTextFile(ActionTimelineSettings::ATTACK_1_PATH);
		m_Attack2Backup = ReadWholeTextFile(ActionTimelineSettings::ATTACK_2_PATH);
		m_ProbeDodgeExistedBefore = std::filesystem::exists(ActionTimelineSettings::DODGE_FILE);
	}
#endif
	m_upModelPreviewPanel = std::make_unique<ModelPreviewPanel>(
		*m_pMmdlRenderer, *m_upSpriteRenderer, *m_upTextRenderer);
	Input::SetCenterMouseCursor(false);
	Input::SetMouseGrab(false);
	Input::SetShowCursor(true);
}

// 更新.
void AnimationTuningScene::Update()
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
#if _DEBUG
	// パリィプレビューから開発シーンへ戻る.
	if (m_IsParryPreviewOpen && m_ProbeOutputDir.empty() && Input::IsKeyDown(VK_F1)) {
		if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) {
			p_scene_manager->LoadScene(SceneManager::eList::DevelopMain);
			return;
		}
	}

	if (!m_ProbeOutputDir.empty() && p_dx12)
	{
		AdvanceEditorProbe(*p_dx12);
		if (m_ProbeFinished) { return; }
	}

	// F4で刀の接触プレビューとステートエディターを切り替える(接触プレビュー中はImGuiボタンも出す).
	if (m_ProbeOutputDir.empty() && GetEnvironmentVariableW(L"SENZAN_PARRY_PREVIEW", nullptr, 0) <= 1)
	{
		if (Input::IsKeyDown(VK_F4)) { m_IsParryPreviewOpen = !m_IsParryPreviewOpen; }
		if (m_IsParryPreviewOpen)
		{
			if (ImGui::Begin(IMGUI_JP("アニメーション調整メニュー")))
			{
				if (ImGui::Button(IMGUI_JP("ステートエディターへ戻る (F4)")))
				{
					m_IsParryPreviewOpen = false;
				}
			}
			ImGui::End();
		}
	}
	if (m_IsParryPreviewOpen && p_dx12)
	{
		if (!m_upParryPreview) { m_upParryPreview = std::make_unique<ParryContactPreview>(*m_pMmdlRenderer); }
		m_upParryPreview->Update(*p_dx12);
		p_dx12->Update();
		return;
	}
#endif
	// プレビューカメラはエディターへ入った入力だけで操作する.
	if (m_upModelPreviewPanel) {
		m_upModelPreviewPanel->Update();
		const auto* cp_editor = m_upModelPreviewPanel->GetEditor();
		if (auto* p_manager = ServiceLocator::Get<CameraManager>()) {
			const auto* cp_camera = p_manager->GetActive();
			if (p_dx12 && cp_editor && cp_camera) { cp_editor->ApplyPreviewCamera(*p_dx12, *cp_camera); }
		}
	}

	if (p_dx12) {
		p_dx12->Update();
	}
}

#if _DEBUG
// 非表示プローブ実行時の段階検証と画面保存を進める.
void AnimationTuningScene::AdvanceEditorProbe(DirectX12& Device)
{
	if (!m_ProbeFrameRendered || m_ProbeFinished || !m_upModelPreviewPanel) { return; }
	m_ProbeFrameRendered = false;

	ActionTimelineEditor* p_editor = m_upModelPreviewPanel->GetEditor();
	MmdlActor* p_actor = m_upModelPreviewPanel->GetActor();
	if (!p_editor || !p_actor) { return; }

	// 制作モードでは戦闘設定を使わず、書き出して読み戻した斬撃を撮影する.
	if (GetEnvironmentVariableW(L"SENZAN_PLAYER_CLIP_PROBE", nullptr, 0) > 1)
	{
		if (m_ProbeWarmupFrames > 0) { --m_ProbeWarmupFrames; return; }
		auto* p_authoring{ m_upModelPreviewPanel->GetClipAuthoring() };
		constexpr const char* IMAGES[]{ "01_ready.png", "02_swing.png", "03_end.png" };
		if (m_ProbeStage == 0)
		{
			p_editor->SetClipAuthoring(true);
			try
			{
				p_authoring->RunProbe(*p_actor, m_ProbeOutputDir);
			}
			catch (const std::exception& error)
			{
				std::ofstream(m_ProbeOutputDir / "authoring_error.txt") << error.what() << '\n';
				m_ProbeFinished = true;
				PostQuitMessage(1);
				return;
			}
		}
		else
		{
			SaveBackBufferPng(Device, m_ProbeOutputDir / IMAGES[m_ProbeStage - 1]);
		}
		if (m_ProbeStage == static_cast<int>(std::size(IMAGES)))
		{
			m_ProbeFinished = true;
			PostQuitMessage(0);
			return;
		}
		p_authoring->ShowProbeFrame(*p_actor, m_ProbeStage * 30);
		++m_ProbeStage;
		return;
	}

	if (m_ProbeWarmupFrames > 0)
	{
		--m_ProbeWarmupFrames;
		if (m_ProbeWarmupFrames == 0)
		{
			// ステージ0の準備: 通常攻撃1段目の有効窓時刻(0.30s)へスクラブ.
			p_editor->SetScrubSeconds(0.30f, *p_actor);
		}
		return;
	}

	static nlohmann::json s_report = nlohmann::json::object();

	if (m_ProbeStage == 0)
	{
		SaveBackBufferPng(Device, m_ProbeOutputDir / "01_attack1_active_window.png");
		const auto attack0_speed = p_editor->GetSettings().Tracks.Speed;
		s_report["stage1_selected_attack0"] = (p_editor->GetSelectedState() == PlayerState::eID::AttackCombo_0);
		s_report["stage1_attack0_speed"] = attack0_speed;

		// ステージ1の準備: 通常攻撃2段目を選択し、倍率・踏み込み・左右の剣判定を編集して未保存状態にする.
		const bool switched = p_editor->RequestSelectState(PlayerState::eID::AttackCombo_1, *p_actor);
		s_report["stage2_switched_to_attack1"] = switched && (p_editor->GetSelectedState() == PlayerState::eID::AttackCombo_1);
		auto edited = p_editor->GetSettings();
		edited.Tracks.Speed = 6.2f;
		edited.OverrideMotion = true;
		edited.Tracks.Distance = 2.8f;
		edited.Tracks.RushPhase = 0.60f;
		edited.Sword.RightRadiusScale = 1.75f;
		edited.Sword.LeftShift = 0.30f;
		p_editor->ApplySettings(edited);
		p_editor->SetInspectorScrollRows(7);
		p_editor->SetScrubSeconds(0.24f, *p_actor);
		s_report["stage2_is_dirty_after_edit"] = p_editor->IsDirty();
		m_ProbeStage = 1;
		return;
	}

	if (m_ProbeStage == 1)
	{
		SaveBackBufferPng(Device, m_ProbeOutputDir / "02_attack2_edited_dirty.png");

		// ステージ2の準備: 未保存状態で3段目への切替を要求し、確認ダイアログが開くことを検証.
		const bool immediate = p_editor->RequestSelectState(PlayerState::eID::AttackCombo_2, *p_actor);
		s_report["stage3_blocked_by_unsaved_dialog"] = (!immediate && p_editor->HasPendingConfirmation() &&
			p_editor->GetSelectedState() == PlayerState::eID::AttackCombo_1);
		m_ProbeStage = 2;
		return;
	}

	if (m_ProbeStage == 2)
	{
		SaveBackBufferPng(Device, m_ProbeOutputDir / "03_unsaved_confirm_dialog.png");

		// ダイアログをキャンセルして2段目を保存・再読込し、1段目が無変化であることも検証後、原本へ戻す.
		p_editor->CancelPendingConfirmation();
		const bool saved2 = p_editor->SaveCurrent();
		const bool clean_after_save = !p_editor->IsDirty();
		const bool reloaded2 = p_editor->ReloadCurrent(p_actor);
		const auto& after_reload2 = p_editor->GetSettings();
		s_report["stage3_save_and_reload_attack1"] = (saved2 && clean_after_save && reloaded2 &&
			std::abs(after_reload2.Tracks.Speed - 6.2f) < 1e-4f &&
			after_reload2.OverrideMotion &&
			std::abs(after_reload2.Tracks.Distance - 2.8f) < 1e-4f &&
			std::abs(after_reload2.Sword.RightRadiusScale - 1.75f) < 1e-4f &&
			std::abs(after_reload2.Sword.LeftShift - 0.30f) < 1e-4f);
		WriteWholeTextFile(ActionTimelineSettings::ATTACK_1_PATH, m_Attack1Backup);

		// 1段目に戻して無変化を確認してから、3段目へ切り替える.
		p_editor->ReloadCurrent(p_actor);
		p_editor->RequestSelectState(PlayerState::eID::AttackCombo_0, *p_actor);
		s_report["stage3_attack0_unchanged"] = (std::abs(p_editor->GetSettings().Tracks.Speed - 5.0f) < 1e-4f &&
			!p_editor->GetSettings().OverrideMotion);

		p_editor->RequestSelectState(PlayerState::eID::AttackCombo_2, *p_actor);
		const auto& attack3 = p_editor->GetSettings();
		bool all_1ms = (attack3.Windows.size() == 5);
		for (const auto& w : attack3.Windows) {
			if (std::abs(w.Duration - 0.001f) > 1e-6f) { all_1ms = false; }
		}
		s_report["stage4_attack2_loaded_five_1ms_windows"] = all_1ms;

		// 3段目の速度だけを変えて保存・再読込しても0.001秒窓が伸びないことを検証し、原本へ戻す.
		auto speed_only = attack3;
		speed_only.Tracks.Speed = 4.8f;
		p_editor->ApplySettings(speed_only);
		const bool saved3 = p_editor->SaveCurrent();
		const bool reloaded3 = p_editor->ReloadCurrent(p_actor);
		bool preserved_1ms = (saved3 && reloaded3 && p_editor->GetSettings().Windows.size() == 5);
		for (const auto& w : p_editor->GetSettings().Windows) {
			if (std::abs(w.Duration - 0.001f) > 1e-6f) { preserved_1ms = false; }
		}
		s_report["stage4_speed_save_preserved_1ms_windows"] = preserved_1ms;
		WriteWholeTextFile(ActionTimelineSettings::ATTACK_2_PATH, m_Attack2Backup);
		p_editor->ReloadCurrent(p_actor);
		p_editor->SetScrubSeconds(0.300f, *p_actor);
		m_ProbeStage = 3;
		return;
	}

	if (m_ProbeStage == 3)
	{
		SaveBackBufferPng(Device, m_ProbeOutputDir / "04_attack3_1ms_window.png");

		// ステージ4の準備: 通常回避へ切替(未保存時はDodgeTimeline.jsonが作られないことを確認).
		p_editor->RequestSelectState(PlayerState::eID::DodgeExecute, *p_actor);
		const bool no_file_on_load = m_ProbeDodgeExistedBefore ||
			!std::filesystem::exists(ActionTimelineSettings::DODGE_FILE);
		s_report["stage5_dodge_not_created_before_explicit_save"] = no_file_on_load;

		// 調整前の回避曲線で、モデルが見切れていた時刻と終了姿勢を確認する.
		p_editor->SetScrubSeconds(0.245f, *p_actor);
		m_ProbeStage = 4;
		return;
	}

	if (m_ProbeStage == 4)
	{
		SaveBackBufferPng(Device, m_ProbeOutputDir / "06_dodge_midpoint.png");
		p_editor->SetScrubSeconds(p_editor->GetSettings().Tracks.Duration, *p_actor);
		m_ProbeStage = 5;
		return;
	}

	if (m_ProbeStage == 5)
	{
		SaveBackBufferPng(Device, m_ProbeOutputDir / "07_dodge_end.png");

		auto dodge_edit = p_editor->GetSettings();
		dodge_edit.Tracks.InvincibleStart = 0.08f;
		dodge_edit.Tracks.InvincibleEnd = 0.30f;
		dodge_edit.Tracks.UseDodgeCurve = false;
		p_editor->ApplySettings(dodge_edit);
		p_editor->SetScrubSeconds(0.18f, *p_actor);
		m_ProbeStage = 6;
		return;
	}

	if (m_ProbeStage == 6)
	{
		SaveBackBufferPng(Device, m_ProbeOutputDir / "05_dodge_invincibility.png");

		// 明示保存したときだけDodgeTimeline.jsonが作られ、再読込で一致することを確認して片付ける.
		const bool saved_dodge = p_editor->SaveCurrent();
		const bool file_created = std::filesystem::exists(ActionTimelineSettings::DODGE_FILE);
		const bool reloaded_dodge = p_editor->ReloadCurrent(p_actor);
		const auto& d = p_editor->GetSettings().Tracks;
		s_report["stage5_dodge_explicit_save_and_reload"] = (saved_dodge && file_created && reloaded_dodge &&
			std::abs(d.InvincibleStart - 0.08f) < 1e-4f &&
			std::abs(d.InvincibleEnd - 0.30f) < 1e-4f &&
			!d.UseDodgeCurve);
		if (!m_ProbeDodgeExistedBefore)
		{
			std::error_code ec{};
			std::filesystem::remove(ActionTimelineSettings::DODGE_FILE, ec);
		}

		std::ofstream report_file(m_ProbeOutputDir / "probe_report.json", std::ios::binary | std::ios::trunc);
		report_file << s_report.dump(2) << '\n';
		m_ProbeFinished = true;
		PostQuitMessage(0);
	}
}
#endif

// 更新後処理.
void AnimationTuningScene::LateUpdate()
{
}

// 描画.
void AnimationTuningScene::Draw()
{
	DirectX12* p_dx12{ ServiceLocator::Get<DirectX12>() };
	if (!p_dx12) { return; }

#if _DEBUG
	if (m_upDebugGrid) {
		m_upDebugGrid->Draw();
	}
#endif

	m_pMmdlRenderer->BindMainPipeline();
	p_dx12->GetCommandList()->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

#if _DEBUG
	if (m_IsParryPreviewOpen && m_upParryPreview)
	{
		m_upParryPreview->Draw(*p_dx12);
		return;
	}
#endif
	if (m_upModelPreviewPanel) {
		m_upModelPreviewPanel->Draw();
	}
#if _DEBUG
	if (!m_ProbeOutputDir.empty()) {
		m_ProbeFrameRendered = true;
	}
#endif
}
