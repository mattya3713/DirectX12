#include "MotionCompareScene.h"
#include "MotionBricksTrial.h"

#if _DEBUG

#include <algorithm>
#include <cmath>
#include <exception>
#include <filesystem>
#include <cstdlib>
#include <cstdio>
#include <fstream>
#include <iomanip>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <DirectXTex.h>

#include "00_Game/00_Scene/SceneManager.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/30_Debug/DebugCamera.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/50_Input/Input.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/20_Render/Debug/DebugGrid.h"
#include "10_Ggraphic/20_Render/Debug/DebugColliderRenderer.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MmdlRenderer.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/FileManager/FileManager.h"

namespace {
	/**********************************************************
	* @brief     : 検証結果の出力ファイルを開く.
	* @param[in] : Path 保存先.
	* @param[in] : Mode ファイルのオープンモード.
	* @return    : 出力ストリーム.
	**********************************************************/
	std::ofstream OpenProbeOutput(const std::filesystem::path& Path, std::ios::openmode Mode = std::ios::out)
	{
		std::ofstream output;
		output.exceptions(std::ios::failbit | std::ios::badbit);
		output.open(Path, Mode);
		return output;
	}
	// 出力を確定して閉じる.
	void CloseProbeOutput(std::ofstream& Output)
	{
		Output.flush();
		Output.close();
	}
	/**********************************************************
	* @brief     : 検証結果の文字列を保存する.
	* @param[in] : Path 保存先.
	* @param[in] : Text 保存する文字列.
	**********************************************************/
	void WriteProbeText(const std::filesystem::path& Path, const std::string& Text)
	{
		std::ofstream output = OpenProbeOutput(Path);
		output << Text;
		CloseProbeOutput(output);
	}
	// 検証設定を環境変数から取得する.
	std::string ReadProbeEnvironment(const char* Name)
	{
		char* p_value{};
		std::size_t value_size{};
		if (_dupenv_s(&p_value, &value_size, Name) != 0) { return {}; }
		const std::unique_ptr<char, decltype(&std::free)> value{ p_value, &std::free };
		return value ? std::string{ value.get() } : std::string{};
	}
}

// 初期化.
MotionCompareScene::MotionCompareScene(bool Sequence)
	: m_spMmdlRenderer                {}
	, m_upBaselineActor               {}
	, m_upCandidateActor              {}
	, m_upDebugGrid                   {}
	, m_upMotionBricks                {}
	, m_CompareOptions                {}
	, m_BaselineClip                  { "player_run" }
	, m_CandidateClip                 { "player_run_speed8_stride_v4" }
	, m_LoadError                     {}
	, m_PlaybackSpeed                 { 1.0f }
	, m_ScrubSeconds                  { 0.0f }
	, m_ViewYawDegrees                { 0.0f }
	, m_ActorScale                    { 1.0f }
	, m_Travel                        { 0.0f }
	, m_MoveSpeed                     { 8.0f }
	, m_GaitReferenceSpeed            { 8.0f }
	, m_IsLinkGaitSpeed               { true }
	, m_IsMotionMatching              { false }
	, m_IsFootIKEnabled               { false }
	, m_IsShowFootMarkers             { true }
	, m_IsPaused                      { false }
	, m_FootSamples                   { 0 }
	, m_LockedSamples                 {}
	, m_MaxAnchorError                {}
	, m_ProbeDirectory                {}
	, m_ProbeFrameIndex               { 0 }
	, m_ProbeFrameCount               { 60 }
	, m_ProbeCaptureStride            { 1 }
	, m_ProbeWarmupFrames             { 2 }
	, m_ProbeStepSeconds              { 1.0f / 30.0f }
	, m_IsProbeRequested              { false }
	, m_IsProbeEnabled                { false }
	, m_IsProbeFinished               { false }
	, m_IsProbeMatchingInitialized    { false }
	, m_IsProbeOneShot                { false }
	, m_IsProbeRendered               { false }
	, m_IsSequenceEnabled             { Sequence }
	, m_IsSequenceSamplePoses         { false }
	, m_IsSequencePaused              { false }
	, m_SequenceIndex                 { 0 }
	, m_SequenceSeconds               { 0.0f }
	, m_IsSequenceAtEnd               { false }
	, m_SequenceCycles                { 0 }
	, m_SequenceClips                 {}
	, m_ReviewClips                   {}
	, m_IsDeadBlendRightEnabled       { false }
	, m_IsDeadBlendProbe              { false }
	, m_IsDeadBlendBaseline           { false }
	, m_DeadBlendBaseSpeed            { 0.0f }
{
}

// 終了処理.
MotionCompareScene::~MotionCompareScene()
{
	// 描画キューがシーンのバッファを参照し終えるまで解放しない.
	if (DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>()) { p_dx12->WaitForGPU(); }
	if (m_IsProbeEnabled) { GameTime::SetDebugFixedDeltaTime(0.0f); }
}

// 初期化.
void MotionCompareScene::Initialize()
{
}

// 比較シーンの作成.
void MotionCompareScene::Create()
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12) { return; }

	if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>()) {
		auto up_camera = std::make_unique<DebugCamera>();
		up_camera->SetPosition({ 0.0f, 2.0f, -5.0f });
		up_camera->SetLook({ 0.0f, 1.0f, 0.0f });
		up_camera->SetPitch(std::atan2(1.0f, 5.0f));
		up_camera->UpdateViewProjection();
		p_camera_manager->Register("MotionCompare", std::move(up_camera));
		p_camera_manager->SetActive("MotionCompare");
	}

	m_spMmdlRenderer = std::make_shared<MmdlRenderer>(*p_dx12);
	m_upDebugGrid = std::make_unique<DebugGrid>(*p_dx12);
	try {
		if (!m_IsSequenceEnabled && GetEnvironmentVariableW(L"SENZAN_MB_MAP", nullptr, 0) > 1) {
			m_upMotionBricks = std::make_unique<MotionBricksTrial>();
			m_upCandidateActor = std::make_unique<MmdlActor>("Data/Model/mmdl/mskin/player.mskn", *m_spMmdlRenderer);
			m_upCandidateActor->SetPreviewPoseModifier(&MotionBricksTrial::Apply, m_upMotionBricks.get());
			m_upCandidateActor->SetPreviewTrailingMaterialCount(2);
			m_IsShowFootMarkers = false;
			std::array<wchar_t, 1024> capture_path{};
			const DWORD capture_length{ GetEnvironmentVariableW(L"SENZAN_MB_CAPTURE", capture_path.data(), static_cast<DWORD>(capture_path.size())) };
			if (capture_length > 0 && capture_length < capture_path.size()) {
				m_ProbeDirectory = std::filesystem::path(capture_path.data());
				m_ProbeCaptureStride = 6;
				m_ProbeWarmupFrames = 0;
			}
			return;
		}

		const std::string probe_path = ReadProbeEnvironment("SENZAN_MOTION_PROBE");
		if (!probe_path.empty()) {
			m_IsProbeRequested = true;
			m_ProbeDirectory = probe_path;
			std::filesystem::create_directories(m_ProbeDirectory);
			m_IsProbeEnabled = true;
			m_IsSequenceSamplePoses = m_IsSequenceEnabled && ReadProbeEnvironment("SENZAN_SEQUENCE_SAMPLE_POSES") == "1";
			m_MoveSpeed = 0.0f;
			m_IsFootIKEnabled = false;
			m_IsShowFootMarkers = false;
			m_IsPaused = true;
			GameTime::SetDebugFixedDeltaTime(m_ProbeStepSeconds);
			ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_ViewportsEnable;
			ImGui::GetIO().IniFilename = nullptr;
			const std::string baseline = ReadProbeEnvironment("SENZAN_MOTION_BASELINE");
			const std::string candidate = ReadProbeEnvironment("SENZAN_MOTION_CANDIDATE");
			const std::string frame_count = ReadProbeEnvironment("SENZAN_MOTION_FRAMES");
			const std::string capture_stride = ReadProbeEnvironment("SENZAN_MOTION_CAPTURE_STRIDE");
			const std::string view_yaw = ReadProbeEnvironment("SENZAN_MOTION_YAW");
			const std::string move_speed = ReadProbeEnvironment("SENZAN_MOTION_SPEED");
			const std::string foot_ik = ReadProbeEnvironment("SENZAN_MOTION_FOOT_IK");
			if (!baseline.empty()) { m_BaselineClip = baseline; }
			if (!candidate.empty()) { m_CandidateClip = candidate; }
			if (!frame_count.empty()) { m_ProbeFrameCount = std::clamp(std::stoul(frame_count), 1ul, m_IsSequenceEnabled ? 30000ul : 600ul); }
			if (m_IsSequenceEnabled && !capture_stride.empty()) { m_ProbeCaptureStride = std::clamp(std::stoul(capture_stride), 1ul, 300ul); }
			if (!view_yaw.empty()) {
				m_ViewYawDegrees = std::stof(view_yaw);
				if (!std::isfinite(m_ViewYawDegrees)) { throw std::runtime_error("Invalid probe view angle"); }
			}
			if (!move_speed.empty()) {
				m_MoveSpeed = std::stof(move_speed);
				if (!std::isfinite(m_MoveSpeed) || m_MoveSpeed < 0.0f) { throw std::runtime_error("Invalid probe move speed"); }
				const std::string gait_reference = ReadProbeEnvironment("SENZAN_MOTION_GAIT_REFERENCE");
				m_GaitReferenceSpeed = gait_reference.empty() ? 5.0f : std::stof(gait_reference);
				if (!std::isfinite(m_GaitReferenceSpeed) || m_GaitReferenceSpeed <= 0.0f) {
					throw std::runtime_error("Invalid probe gait reference");
				}
				m_IsLinkGaitSpeed = m_MoveSpeed > 0.0f;
			}
			m_IsFootIKEnabled = foot_ik == "1";
			m_IsProbeOneShot = ReadProbeEnvironment("SENZAN_MOTION_ONE_SHOT") == "1";
			m_IsPaused = m_MoveSpeed <= 0.0f && !m_IsProbeOneShot;
			m_IsMotionMatching = ReadProbeEnvironment("SENZAN_MOTION_MATCHING") == "1";
			m_IsDeadBlendProbe = ReadProbeEnvironment("SENZAN_DEAD_BLEND_PROBE") == "1";
			m_IsDeadBlendBaseline = ReadProbeEnvironment("SENZAN_DEAD_BLEND_BASELINE") == "1";
			if (m_IsDeadBlendProbe && m_IsDeadBlendBaseline) { throw std::runtime_error("Dead blend probe and baseline are exclusive"); }
			if ((m_IsDeadBlendProbe || m_IsDeadBlendBaseline) && (m_IsSequenceEnabled || m_IsMotionMatching)) {
				throw std::runtime_error("Dead blend probe requires non-sequence non-motion-matching");
			}
			if (m_IsDeadBlendProbe || m_IsDeadBlendBaseline) {
				// 比較用に両者を同じRunから始め、右だけ切替対象にする.
				m_BaselineClip = "player_run_speed8_stride_v4";
				m_CandidateClip = "player_run_speed8_stride_v4";
				m_IsFootIKEnabled = false;
				m_IsPaused = false;
				m_PlaybackSpeed = 1.0f;
				m_IsLinkGaitSpeed = false;
				m_DeadBlendBaseSpeed = m_MoveSpeed;
				m_IsDeadBlendRightEnabled = m_IsDeadBlendProbe;
				{
					std::ofstream output = OpenProbeOutput(m_ProbeDirectory / "dead_blend.csv");
					output
					<< "frame,baseline_clip,baseline_time,candidate_clip,candidate_time,right_mode,left_angle,right_angle,left_step,right_step,left_blend,right_blend,right_dead\n";
					CloseProbeOutput(output);
				}
			}
			{
				std::ofstream output = OpenProbeOutput(m_ProbeDirectory / "feet.csv");
				output
				<< "frame,time,clip_time,side,locked,anchor_error,baseline_x,baseline_y,baseline_z,candidate_x,candidate_y,candidate_z\n";
				CloseProbeOutput(output);
			}
		}
		const std::filesystem::path player_path{ "Data/Model/mmdl/mskin/player.mskn" };
		m_upBaselineActor = std::make_unique<MmdlActor>(player_path, *m_spMmdlRenderer);
		m_upCandidateActor = std::make_unique<MmdlActor>(player_path, *m_spMmdlRenderer);
		const float local_height = m_upBaselineActor->GetLocalHeight();
		const float scale = m_IsProbeEnabled ? 1.36f
			: (local_height > 0.0001f ? std::clamp(2.0f / local_height, 0.1f, 100.0f) : 1.0f);
		m_ActorScale = scale;
		const DirectX::XMMATRIX model_scale = DirectX::XMMatrixScaling(scale, scale, scale);
		m_upBaselineActor->SetWorldMatrix(model_scale * DirectX::XMMatrixTranslation(-1.35f, 0.0f, 0.0f));
		m_upCandidateActor->SetWorldMatrix(model_scale * DirectX::XMMatrixTranslation(1.35f, 0.0f, 0.0f));
		const std::filesystem::path playlist_path{ "Data/Json/Debug/PlayerMotionPlaylist.json" };
		if (std::filesystem::exists(playlist_path)) {
			const nlohmann::json playlist = FileManager::JsonLoad(playlist_path);
			for (const auto& entry : playlist.at("clips")) {
				const std::string name = entry.at("clip").get<std::string>();
				if (std::find(m_SequenceClips.begin(), m_SequenceClips.end(), name) != m_SequenceClips.end()) {
					throw std::runtime_error("Duplicate playlist clip: " + name);
				}
				m_SequenceClips.push_back(name);
				if (entry.value("head_sword_review", false)) { m_ReviewClips.push_back(name); }
			}
			if (m_SequenceClips.empty()) { throw std::runtime_error("Empty player motion playlist"); }
		}

		for (const XSkeleton::AnimationClip& clip : m_upBaselineActor->GetClips()) {
			const bool combat_clip = clip.Name.rfind("player_attack", 0) == 0 ||
				clip.Name == "player_perfect_dodge" || clip.Name == "player_parry" || clip.Name == "player_take_damage";
			const bool adopted_clip =
				clip.Name == "dual_sword_ue_idle_fk_v1" ||
				clip.Name == "dual_sword_ue_run_fk_v1" ||
				clip.Name == "dual_sword_ue_run_r_facingfw_sync_v1" ||
				clip.Name == "dual_sword_ue_run_bw_sync_v1" ||
				clip.Name == "dual_sword_ue_run_l_facingfw_sync_v1" ||
				clip.Name == "dual_sword_ue_attack_stage1_clearance_v1" ||
				clip.Name == "dual_sword_ue_attack_stage2_fk_v1" ||
				clip.Name == "dual_sword_ue_attack_stage3_clearance_v1" ||
				clip.Name == "dual_sword_ue_dash_fw_fk_v1" ||
				clip.Name == "dual_sword_ue_block_constant_fk_v1" ||
				clip.Name == "dual_sword_ue_block_fk_v1" ||
				clip.Name == "dual_sword_ue_block_once_fk_v1" ||
				clip.Name == "dual_sword_ue_attack_combo4_fk_v1" ||
				clip.Name == "dual_sword_ue_attack_combo6_clearance_v1" ||
				clip.Name == "dual_sword_ue_hit_fk_v1" ||
				clip.Name == "dual_sword_ue_special_combo5_fk_v1";
			// 自動比較で明示した試験クリップだけは読めるようにしておく.
			const bool probe_clip = m_IsProbeEnabled &&
				(clip.Name == m_BaselineClip || clip.Name == m_CandidateClip);
			const bool pack_clip = std::find(m_SequenceClips.begin(), m_SequenceClips.end(), clip.Name) != m_SequenceClips.end();
			if (clip.Name == "player_run" || clip.Name == "player_run_speed8_stride_v4" ||
				combat_clip || adopted_clip || pack_clip || probe_clip) {
				m_CompareOptions.push_back(clip.Name);
			}
		}
		if (m_CompareOptions.empty()) {
			throw std::runtime_error("比較用の移動クリップが見つかりません.");
		}
		if (std::find(m_CompareOptions.begin(), m_CompareOptions.end(), m_BaselineClip) == m_CompareOptions.end()) {
			if (m_IsProbeEnabled) { throw std::runtime_error("Unknown baseline clip: " + m_BaselineClip); }
			m_BaselineClip = m_CompareOptions.front();
		}
		if (std::find(m_CompareOptions.begin(), m_CompareOptions.end(), m_CandidateClip) == m_CompareOptions.end()) {
			if (m_IsProbeEnabled) { throw std::runtime_error("Unknown candidate clip: " + m_CandidateClip); }
			m_CandidateClip = m_CompareOptions.front();
		}
		RestartClips();
		if (m_upBaselineActor) { m_upBaselineActor->SetDeadBlendingEnabled(false); }
		if (m_upCandidateActor) { m_upCandidateActor->SetDeadBlendingEnabled(m_IsDeadBlendRightEnabled); }
		if (m_IsSequenceEnabled) {
			if (m_SequenceClips.empty()) { m_SequenceClips = {
				"dual_sword_ue_idle_fk_v1",
				"dual_sword_ue_run_fk_v1", "dual_sword_ue_run_bw_sync_v1",
				"dual_sword_ue_run_l_facingfw_sync_v1", "dual_sword_ue_run_r_facingfw_sync_v1",
				"dual_sword_ue_attack_stage1_clearance_v1", "dual_sword_ue_attack_stage2_fk_v1",
				"dual_sword_ue_attack_stage3_clearance_v1", "dual_sword_ue_attack_combo4_fk_v1",
				"dual_sword_ue_attack_combo6_clearance_v1", "dual_sword_ue_dash_fw_fk_v1",
				"dual_sword_ue_block_fk_v1", "dual_sword_ue_block_once_fk_v1",
				"dual_sword_ue_block_constant_fk_v1", "dual_sword_ue_hit_fk_v1",
				"dual_sword_ue_special_combo5_fk_v1"
			}; }
			for (const std::string& name : m_SequenceClips) {
				if (std::find(m_CompareOptions.begin(), m_CompareOptions.end(), name) == m_CompareOptions.end()) {
					throw std::runtime_error("Missing sequence clip: " + name);
				}
			}
			m_MoveSpeed = 0.0f;
			m_IsShowFootMarkers = false;
			m_IsFootIKEnabled = false;
			m_IsLinkGaitSpeed = false;
			m_PlaybackSpeed = 1.0f;
			if (m_IsProbeEnabled) {
				{
					std::ofstream output = OpenProbeOutput(m_ProbeDirectory / "sequence.csv");
					output << "frame,index,clip,time,duration,cycles\n";
					CloseProbeOutput(output);
				}
				{
					std::ofstream output = OpenProbeOutput(m_ProbeDirectory / "bone_pose.csv");
					output << "frame,index,clip,time,bone,x,y,z\n";
					CloseProbeOutput(output);
				}
			}
			StartSequenceClip(0);
		}
	}
	catch (const std::exception& error) {
		FailProbe(error.what());
	}
}

// 更新.
void MotionCompareScene::Update()
{
	try {
		if (m_IsProbeFinished) { return; }
		// 描画済みフレームを保存してから、次の姿勢へ進める.
		CaptureProbeFrame();
		if (m_IsProbeFinished) { return; }
		const bool hold_probe_start = m_IsProbeEnabled && m_ProbeFrameIndex == 0;
		if (!hold_probe_start) { UpdateDeadBlendProbeTransitions(); }
		if (!m_IsProbeEnabled && Input::IsKeyDown(VK_F1)) {
			if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) {
				p_scene_manager->LoadScene(SceneManager::eList::MainScene);
				return;
			}
		}
		DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
		if (!p_dx12) { return; }
		if (m_upMotionBricks && m_upCandidateActor) {
			m_upMotionBricks->Update(*m_upCandidateActor);
			UpdateCamera();
			if (auto* p_manager = ServiceLocator::Get<CameraManager>()) {
				if (const auto* cp_camera = p_manager->GetActive()) {
					p_dx12->SetCamera(cp_camera->GetViewMatrix(), cp_camera->GetProjMatrix(), cp_camera->GetPosition());
				}
			}
			p_dx12->Update();
			return;
		}
		if (!m_IsProbeEnabled) {
			if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>()) {
				p_camera_manager->Update();
			}
		}
		if ((!m_IsProbeEnabled && !m_IsSequenceEnabled) || (m_IsSequenceEnabled && !m_LoadError.empty())) { DrawControls(); }
		// 移動量に合わせてカメラを追従させる.
		if (m_IsProbeEnabled) {
			if (hold_probe_start) { m_Travel = 0.0f; }
			else if (m_IsDeadBlendProbe || m_IsDeadBlendBaseline) { m_Travel += m_MoveSpeed * m_ProbeStepSeconds; }
			else { m_Travel = m_MoveSpeed * static_cast<float>(m_ProbeFrameIndex) * m_ProbeStepSeconds; }
		}
		else { m_Travel += m_MoveSpeed * GameTime::GetDeltaTime(); }
		UpdateCamera();
		if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>()) {
			if (CameraBase* p_camera = p_camera_manager->GetActive()) {
				p_dx12->SetCamera(p_camera->GetViewMatrix(), p_camera->GetProjMatrix(), p_camera->GetPosition());
			}
		}
		p_dx12->Update();
		const float scale = m_ActorScale;
		const DirectX::XMMATRIX model_scale = DirectX::XMMatrixScaling(scale, scale, scale);
		if (m_IsSequenceEnabled && m_upCandidateActor && m_LoadError.empty()) {
			UpdateSequencePose(model_scale);
			return;
		}
		UpdateComparePoses(model_scale, hold_probe_start);
	}
	catch (const std::exception& error) { FailProbe(error.what()); }
}

// 後更新.
void MotionCompareScene::LateUpdate()
{
}

// 描画.
void MotionCompareScene::Draw()
{
	if (m_IsProbeFinished) { return; }
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12 || !m_spMmdlRenderer) { return; }
	if (m_upDebugGrid) {
		const float grid_z{ m_upMotionBricks ? m_upMotionBricks->GetPosition().z : -m_Travel };
		m_upDebugGrid->SetOffsetZ(std::round(grid_z));
		m_upDebugGrid->Draw();
	}
	m_spMmdlRenderer->BindMainPipeline();
	p_dx12->GetCommandList()->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	if (m_upBaselineActor && !m_IsSequenceEnabled) { m_upBaselineActor->Draw(); }
	if (m_upCandidateActor) { m_upCandidateActor->Draw(); }
	if (m_IsShowFootMarkers) {
		if (m_upBaselineActor) { m_upBaselineActor->DrawFootIKDebug(); }
		if (m_upCandidateActor) { m_upCandidateActor->DrawFootIKDebug(); }
		if (DebugColliderRenderer* p_debug_renderer = ServiceLocator::Get<DebugColliderRenderer>()) {
			p_debug_renderer->Draw();
		}
	}
	m_IsProbeRendered = true;
}

// 撮影の失敗を記録する.
void MotionCompareScene::FailProbe(const char* Message) noexcept
{
	try { m_LoadError = Message; }
	catch (...) {}
	if (!m_IsProbeRequested) { return; }
	m_IsProbeFinished = true;
	try { WriteProbeText(m_ProbeDirectory / "result.txt", std::string{ "failed: " } + Message + "\n"); }
	catch (...) { std::fprintf(stderr, "Motion probe failure result could not be saved\n"); }
	PostQuitMessage(1);
}

// 撮影結果を保存する.
void MotionCompareScene::CaptureProbeFrame()
{
	if ((!m_IsProbeEnabled && (!m_upMotionBricks || m_ProbeDirectory.empty())) || !m_IsProbeRendered || !m_LoadError.empty()) { return; }
	// Game Viewの描画先が初期サイズに揃うまで、先頭姿勢を保持する.
	if (m_ProbeWarmupFrames > 0) {
		--m_ProbeWarmupFrames;
		m_IsProbeRendered = false;
		return;
	}
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12) { return; }
	try {
		const bool save_image = m_ProbeFrameIndex % m_ProbeCaptureStride == 0 ||
			(m_IsSequenceEnabled && (m_IsSequenceAtEnd || m_SequenceSeconds <= m_ProbeStepSeconds || m_SequenceCycles > 0));
		if (save_image) {
			// 描画済みバックバッファを別キューで読む前に、描画キューを完了させる.
			p_dx12->WaitForGPU();
			D3D12_COMMAND_QUEUE_DESC queue_desc{};
			queue_desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
			MyComPtr<ID3D12CommandQueue> capture_queue;
			HRESULT result = p_dx12->GetDevice()->CreateCommandQueue(&queue_desc, IID_PPV_ARGS(capture_queue.ReleaseAndGetAddressOf()));
			if (FAILED(result)) { throw std::runtime_error("Capture queue creation failed"); }
			DirectX::ScratchImage image;
			result = DirectX::CaptureTexture(capture_queue.Get(), p_dx12->GetBackBuffer(p_dx12->GetFrameIndex()), false,
				image, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_PRESENT);
			if (FAILED(result)) { throw std::runtime_error("Backbuffer capture failed: " + std::to_string(result)); }
			if (image.GetImageCount() != 1) { throw std::runtime_error("Unexpected capture image count"); }
			std::ostringstream filename;
			filename << std::setfill('0') << std::setw(4) << m_ProbeFrameIndex << ".png";
			const std::filesystem::path output = m_ProbeDirectory / filename.str();
			if (std::filesystem::exists(output)) { throw std::runtime_error("Capture output already exists"); }
			result = DirectX::SaveToWICFile(*image.GetImages(), DirectX::WIC_FLAGS_NONE,
				DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG), output.c_str());
			if (FAILED(result)) { throw std::runtime_error("PNG save failed: " + std::to_string(result)); }
		}
		if (m_upMotionBricks) {
			++m_ProbeFrameIndex;
			m_IsProbeRendered = false;
			return;
		}
		std::ofstream feet = OpenProbeOutput(m_ProbeDirectory / "feet.csv", std::ios::app);
		for (int side = 0; side < 2 && !m_IsSequenceEnabled; ++side) {
			const std::string bone = side == 0 ? "player_Toe_L" : "player_Toe_R";
			DirectX::XMFLOAT3 baseline_toe{}, candidate_toe{};
			if (!m_upBaselineActor->TryGetBoneModelPosition(bone, baseline_toe) ||
				!m_upCandidateActor->TryGetBoneModelPosition(bone, candidate_toe)) {
				throw std::runtime_error("Probe toe bone not available");
			}
			baseline_toe = { baseline_toe.x * m_ActorScale - 1.35f,
				baseline_toe.y * m_ActorScale, baseline_toe.z * m_ActorScale - m_Travel };
			candidate_toe = { candidate_toe.x * m_ActorScale + (m_IsSequenceEnabled ? 0.0f : 1.35f),
				candidate_toe.y * m_ActorScale, candidate_toe.z * m_ActorScale - m_Travel };
			feet << m_ProbeFrameIndex << ',' << m_ProbeFrameIndex * m_ProbeStepSeconds << ','
				<< m_upCandidateActor->GetCurrentAnimationSeconds() << ',' << side << ','
				<< m_upCandidateActor->IsFootIKLocked(side) << ',' << m_upCandidateActor->GetFootIKAnchorError(side) << ','
				<< baseline_toe.x << ',' << baseline_toe.y << ',' << baseline_toe.z << ','
				<< candidate_toe.x << ',' << candidate_toe.y << ',' << candidate_toe.z << '\n';
		}
		CloseProbeOutput(feet);
		AppendDeadBlendProbeFrame();
		if (m_IsSequenceEnabled) {
			{
				std::ofstream output = OpenProbeOutput(m_ProbeDirectory / "sequence.csv", std::ios::app);
				output
				<< std::setprecision(9) << m_ProbeFrameIndex << ',' << m_SequenceIndex << ',' << m_CandidateClip << ','
				<< m_upCandidateActor->GetCurrentAnimationSeconds() << ','
				<< m_upCandidateActor->GetCurrentAnimationDurationSeconds() << ',' << m_SequenceCycles << '\n';
				CloseProbeOutput(output);
			}
			std::ofstream poses = OpenProbeOutput(m_ProbeDirectory / "bone_pose.csv", std::ios::app);
			poses << std::setprecision(9);
			for (const char* bone : { "player_Wast", "player_Head", "player_Hand_L", "player_Hand_R", "player_Toe_L", "player_Toe_R" }) {
				DirectX::XMFLOAT3 position{};
				if (!m_upCandidateActor->TryGetBoneModelPosition(bone, position)) { throw std::runtime_error("Missing probe bone"); }
				poses << m_ProbeFrameIndex << ',' << m_SequenceIndex << ',' << m_CandidateClip << ','
					<< m_upCandidateActor->GetCurrentAnimationSeconds() << ',' << bone << ','
					<< position.x << ',' << position.y << ',' << position.z << '\n';
			}
			CloseProbeOutput(poses);
		}
		++m_ProbeFrameIndex;
		m_IsProbeRendered = false;
		if (m_ProbeFrameIndex == m_ProbeFrameCount || (m_IsSequenceEnabled && m_SequenceCycles > 0)) {
			std::ofstream result = OpenProbeOutput(m_ProbeDirectory / "result.txt");
			result << "complete\nframes=" << m_ProbeFrameIndex
				<< "\nbaseline=" << m_BaselineClip << "\ncandidate=" << m_CandidateClip << "\nstep_seconds=" << m_ProbeStepSeconds;
			result
				<< "\nmove_speed=" << m_MoveSpeed << "\nactor_scale=" << m_ActorScale
				<< "\nfoot_ik=" << m_IsFootIKEnabled << "\nfoot_samples=" << m_FootSamples
				<< "\nlocked_left=" << m_LockedSamples[0] << "\nlocked_right=" << m_LockedSamples[1]
				<< "\nmax_anchor_error_left=" << m_MaxAnchorError[0] << "\nmax_anchor_error_right=" << m_MaxAnchorError[1]
				<< "\nsequence_cycles=" << m_SequenceCycles;
			result
				<< "\nsequence_sample_poses=" << m_IsSequenceSamplePoses << "\ncapture_stride=" << m_ProbeCaptureStride;
			if (m_IsDeadBlendProbe || m_IsDeadBlendBaseline) {
				result
					<< "\ndead_blend_probe=" << (m_IsDeadBlendProbe ? 1 : 0)
					<< "\ndead_blend_baseline=" << (m_IsDeadBlendBaseline ? 1 : 0)
					<< "\ndead_blend_right=" << (m_IsDeadBlendRightEnabled ? 1 : 0)
					<< "\ndead_blend_base_speed=" << m_DeadBlendBaseSpeed;
			}
			CloseProbeOutput(result);
			m_IsProbeFinished = true;
			PostQuitMessage(0);
		}
		m_ScrubSeconds = static_cast<float>(m_ProbeFrameIndex) * m_ProbeStepSeconds;
	}
	catch (const std::exception& error) {
		FailProbe(error.what());
	}
}

// クリップを先頭から再生する.
void MotionCompareScene::RestartClips()
{
	if (m_upBaselineActor && m_upCandidateActor && m_LoadError.empty()) {
		m_Travel = 0.0f;
		m_FootSamples = 0;
		m_LockedSamples[0] = m_LockedSamples[1] = 0;
		m_MaxAnchorError[0] = m_MaxAnchorError[1] = 0.0f;
		m_upBaselineActor->PlayAnimation(m_BaselineClip);
		m_upCandidateActor->PlayAnimation(m_CandidateClip);
		m_upBaselineActor->ClearAnimationCrossFade();
		m_upCandidateActor->ClearAnimationCrossFade();
		if (m_IsProbeOneShot) {
			m_upBaselineActor->SetAnimationLooping(false);
			m_upCandidateActor->SetAnimationLooping(false);
		}
	}
}

// 比較中のクリップを切り替える.
void MotionCompareScene::SwitchCompareClips(const std::string& Clip)
{
	if (!m_upBaselineActor || !m_upCandidateActor || !m_LoadError.empty()) { return; }
	if (m_IsSequenceEnabled || m_IsMotionMatching) { return; }
	m_IsPaused = false;
	m_BaselineClip = Clip;
	m_CandidateClip = Clip;
	if (Clip == "dual_sword_ue_idle_fk_v1") {
		if (m_MoveSpeed > 0.0f) { m_DeadBlendBaseSpeed = m_MoveSpeed; }
		m_MoveSpeed = 0.0f;
	}
	else if (Clip == "player_run_speed8_stride_v4") {
		m_MoveSpeed = m_DeadBlendBaseSpeed;
	}
	// ClearAnimationCrossFadeしない. 遷移自体を比べる.
	m_upBaselineActor->PlayAnimation(Clip);
	m_upCandidateActor->PlayAnimation(Clip);
}

// ブレンド比較の切り替えを進める.
void MotionCompareScene::UpdateDeadBlendProbeTransitions()
{
	if (!m_IsProbeEnabled || (!m_IsDeadBlendProbe && !m_IsDeadBlendBaseline)) { return; }
	const char* target = nullptr;
	if (m_ProbeFrameIndex == 30 || m_ProbeFrameIndex == 90) { target = "dual_sword_ue_idle_fk_v1"; }
	else if (m_ProbeFrameIndex == 60) { target = "player_run_speed8_stride_v4"; }
	if (target != nullptr)
	{
		m_BaselineClip = target;
		m_CandidateClip = target;
		if (m_upBaselineActor) { m_upBaselineActor->PlayAnimation(target); }
		if (m_upCandidateActor) { m_upCandidateActor->PlayAnimation(target); }
		m_MoveSpeed = (std::string_view{ target } == "dual_sword_ue_idle_fk_v1") ? 0.0f : m_DeadBlendBaseSpeed;
	}
}

// ブレンド比較の結果を記録する.
void MotionCompareScene::AppendDeadBlendProbeFrame()
{
	if (!m_IsProbeEnabled || (!m_IsDeadBlendProbe && !m_IsDeadBlendBaseline)) { return; }
	if (!m_upBaselineActor || !m_upCandidateActor || !m_LoadError.empty()) { return; }
	const auto clip_name = [](const MmdlActor& Actor) -> std::string {
		const int index = Actor.GetCurrentClipIndex();
		if (index < 0 || static_cast<size_t>(index) >= Actor.GetClips().size()) { return {}; }
		return Actor.GetClips()[index].Name;
	};
	const float baseline_time = m_upBaselineActor->GetCurrentAnimationSeconds();
	const float candidate_time = m_upCandidateActor->GetCurrentAnimationSeconds();
	const bool finite_ok = std::isfinite(baseline_time) && std::isfinite(candidate_time) &&
		std::isfinite(m_upBaselineActor->GetLastMaxLocalAngleChange()) &&
		std::isfinite(m_upBaselineActor->GetLastMaxLocalPositionChange()) &&
		std::isfinite(m_upCandidateActor->GetLastMaxLocalAngleChange()) &&
		std::isfinite(m_upCandidateActor->GetLastMaxLocalPositionChange());
	if (!finite_ok) { throw std::runtime_error("Non-finite dead blend sample"); }
	std::ofstream dead = OpenProbeOutput(m_ProbeDirectory / "dead_blend.csv", std::ios::app);
	dead << std::setprecision(9) << m_ProbeFrameIndex << ','
		<< clip_name(*m_upBaselineActor) << ',' << baseline_time << ','
		<< clip_name(*m_upCandidateActor) << ',' << candidate_time << ','
		<< (m_upCandidateActor->IsDeadBlendingEnabled() ? "dead" : "crossfade") << ','
		<< m_upBaselineActor->GetLastMaxLocalAngleChange() << ','
		<< m_upCandidateActor->GetLastMaxLocalAngleChange() << ','
		<< m_upBaselineActor->GetLastMaxLocalPositionChange() << ','
		<< m_upCandidateActor->GetLastMaxLocalPositionChange() << ','
		<< (m_upBaselineActor->IsAnimationBlending() ? 1 : 0) << ','
		<< (m_upCandidateActor->IsAnimationBlending() ? 1 : 0) << ','
		<< (m_upCandidateActor->IsDeadBlendingActive() ? 1 : 0) << '\n';
	CloseProbeOutput(dead);
}

// 比較用の操作画面を描画する.
void MotionCompareScene::DrawControls()
{
	if (m_IsSequenceEnabled) { DrawSequenceControls(); return; }
	ImGui::SetNextWindowPos(ImVec2(8.0f, 80.0f), ImGuiCond_Always);
	ImGui::SetNextWindowSize(ImVec2(360.0f, 510.0f), ImGuiCond_Always);
	ImGui::Begin(IMGUI_JP("モーション比較###Motion Compare"));
	if (!m_LoadError.empty()) {
		ImGui::TextWrapped(IMGUI_JP("読み込みに失敗しました: %s"), m_LoadError.c_str());
		ImGui::End();
		return;
	}
	ImGui::Text(IMGUI_JP("左: %s"), m_BaselineClip.c_str());
	ImGui::Text(IMGUI_JP("右: %s"), m_CandidateClip.c_str());
	if (std::find(m_ReviewClips.begin(), m_ReviewClips.end(), m_BaselineClip) != m_ReviewClips.end() ||
		std::find(m_ReviewClips.begin(), m_ReviewClips.end(), m_CandidateClip) != m_ReviewClips.end()) {
		ImGui::TextUnformatted(IMGUI_JP("頭と剣の重なりを検出しました。調整が必要です。"));
	}
	bool changed = false;
	if (ImGui::BeginCombo(IMGUI_JP("左クリップ"), m_BaselineClip.c_str())) {
		for (const std::string& name : m_CompareOptions) {
			if (ImGui::Selectable(name.c_str(), name == m_BaselineClip)) {
				m_BaselineClip = name;
				changed = true;
			}
		}
		ImGui::EndCombo();
	}
	if (ImGui::BeginCombo(IMGUI_JP("右クリップ"), m_CandidateClip.c_str())) {
		for (const std::string& name : m_CompareOptions) {
			if (ImGui::Selectable(name.c_str(), name == m_CandidateClip)) {
				m_CandidateClip = name;
				changed = true;
			}
		}
		ImGui::EndCombo();
	}
	if (ImGui::Button(IMGUI_JP("両方を最初から再生"))) { changed = true; }
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("計測値をリセット"))) {
		m_FootSamples = 0;
		m_LockedSamples[0] = m_LockedSamples[1] = 0;
		m_MaxAnchorError[0] = m_MaxAnchorError[1] = 0.0f;
	}
	changed |= ImGui::SliderFloat(IMGUI_JP("再生倍率"), &m_PlaybackSpeed, 0.25f, 3.0f, IMGUI_JP("%.2f倍"));
	if (ImGui::Checkbox(m_IsMotionMatching ? IMGUI_JP("一時停止・コマ送り（左）") : IMGUI_JP("一時停止・コマ送り"), &m_IsPaused)) {
		if (m_IsPaused) { m_ScrubSeconds = m_upBaselineActor->GetCurrentAnimationSeconds(); }
		else { changed = true; }
	}
	if (m_IsPaused) { ImGui::DragFloat(IMGUI_JP("時刻（秒）"), &m_ScrubSeconds, 0.01f, 0.0f, 10.0f, "%.2f"); }
	ImGui::SliderFloat(IMGUI_JP("視点の角度"), &m_ViewYawDegrees, -90.0f, 90.0f, IMGUI_JP("%.0f度"));
	changed |= ImGui::SliderFloat(IMGUI_JP("移動速度"), &m_MoveSpeed, 0.0f, 10.0f, IMGUI_JP("%.1f 単位/秒"));
	changed |= ImGui::SliderFloat(IMGUI_JP("基準速度"), &m_GaitReferenceSpeed, 0.5f, 12.0f, IMGUI_JP("%.1f 単位/秒"));
	changed |= ImGui::Checkbox(IMGUI_JP("移動速度に再生倍率を連動"), &m_IsLinkGaitSpeed);
	changed |= ImGui::Checkbox(IMGUI_JP("モーションマッチング（右）"), &m_IsMotionMatching);
	if (m_IsMotionMatching && m_upCandidateActor) {
		const int clip_index{ m_upCandidateActor->GetCurrentClipIndex() };
		const auto& clips{ m_upCandidateActor->GetClips() };
		if (clip_index >= 0 && static_cast<size_t>(clip_index) < clips.size()) {
			ImGui::TextWrapped(IMGUI_JP("選択されたクリップ: %s"), clips[static_cast<size_t>(clip_index)].Name.c_str());
		}
	}
	changed |= ImGui::Checkbox(IMGUI_JP("足IK"), &m_IsFootIKEnabled);
	ImGui::Checkbox(IMGUI_JP("足のマーカー"), &m_IsShowFootMarkers);
	if (m_IsMotionMatching) {
		ImGui::TextWrapped(IMGUI_JP("モーションマッチング中は手動の遷移比較を使えません。"));
	}
	else {
		if (ImGui::Checkbox(IMGUI_JP("デッドブレンディング（右）"), &m_IsDeadBlendRightEnabled)) {
			if (m_upCandidateActor) { m_upCandidateActor->SetDeadBlendingEnabled(m_IsDeadBlendRightEnabled); }
		}
		// 両者を同じフレームで切り替え、遷移だけを比べる. リセットはRestartへ.
		if (ImGui::Button(IMGUI_JP("走りから待機へ"))) { SwitchCompareClips("dual_sword_ue_idle_fk_v1"); }
		ImGui::SameLine();
		if (ImGui::Button(IMGUI_JP("待機から走りへ"))) { SwitchCompareClips("player_run_speed8_stride_v4"); }
	}
	if (changed) { RestartClips(); }
	if (m_MoveSpeed > 0.0f && m_IsLinkGaitSpeed) {
		ImGui::Text(IMGUI_JP("実効再生倍率: %.2f倍"), std::clamp(m_MoveSpeed / m_GaitReferenceSpeed, 0.4f, 3.0f));
	}
	if (m_upBaselineActor && m_upCandidateActor) {
		ImGui::Text(IMGUI_JP("再生時間（左/右）: %.2f秒 / %.2f秒"), m_upBaselineActor->GetCurrentAnimationSeconds(),
			m_upCandidateActor->GetCurrentAnimationSeconds());
	}
	if (m_FootSamples > 0) {
		ImGui::Text(IMGUI_JP("足の固定率（左/右）: %.1f%% / %.1f%%"),
			100.0f * m_LockedSamples[0] / m_FootSamples,
			100.0f * m_LockedSamples[1] / m_FootSamples);
		ImGui::Text(IMGUI_JP("足の最大ずれ: %.3f m / %.3f m"),
			m_MaxAnchorError[0], m_MaxAnchorError[1]);
	}
	ImGui::TextUnformatted(IMGUI_JP("F1でメインシーンへ"));
	ImGui::End();
}

// 指定した順番のクリップを再生する.
void MotionCompareScene::StartSequenceClip(int Index)
{
	if (m_SequenceClips.empty() || !m_upCandidateActor) { return; }
	const int count = static_cast<int>(m_SequenceClips.size());
	m_SequenceIndex = (Index % count + count) % count;
	m_CandidateClip = m_SequenceClips[m_SequenceIndex];
	m_SequenceSeconds = 0.0f;
	m_IsSequenceAtEnd = false;
	m_upCandidateActor->PlayAnimation(m_CandidateClip);
	m_upCandidateActor->ClearAnimationCrossFade();
	m_upCandidateActor->SetAnimationLooping(false);
	m_upCandidateActor->SetPlaybackSpeed(1.0f);
	m_upCandidateActor->SetFootIKEnabled(false);
}

// 連続再生用の操作画面を描画する.
void MotionCompareScene::DrawSequenceControls()
{
	ImGui::SetNextWindowPos(ImVec2(8.0f, 80.0f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(340.0f, 310.0f), ImGuiCond_Once);
	ImGui::Begin(IMGUI_JP("アニメーション連続再生###Animation Sequence"));
	if (!m_LoadError.empty()) {
		ImGui::TextWrapped(IMGUI_JP("読み込みに失敗しました: %s"), m_LoadError.c_str());
		ImGui::End();
		return;
	}
	ImGui::Text("%d / %d", m_SequenceIndex + 1, static_cast<int>(m_SequenceClips.size()));
	ImGui::TextWrapped("%s", m_CandidateClip.c_str());
	if (ImGui::BeginCombo(IMGUI_JP("クリップ"), m_CandidateClip.c_str())) {
		for (int index = 0; index < static_cast<int>(m_SequenceClips.size()); ++index) {
			if (ImGui::Selectable(m_SequenceClips[index].c_str(), index == m_SequenceIndex)) { StartSequenceClip(index); }
		}
		ImGui::EndCombo();
	}
	ImGui::TextWrapped(IMGUI_JP("ルートモーション付きクリップはその場で再生"));
	if (std::find(m_ReviewClips.begin(), m_ReviewClips.end(), m_CandidateClip) != m_ReviewClips.end()) {
		ImGui::TextUnformatted(IMGUI_JP("頭と剣が重なります。調整が必要です。"));
	}
	ImGui::Text(IMGUI_JP("%.2f / %.2f秒 | 1.00倍 | 足IK: 無効"), m_SequenceSeconds,
		m_upCandidateActor->GetCurrentAnimationDurationSeconds());
	if (m_IsSequenceSamplePoses) { ImGui::TextUnformatted(IMGUI_JP("計測: 最初・中間・最後の姿勢")); }
	ImGui::Checkbox(IMGUI_JP("一時停止"), &m_IsSequencePaused);
	if (ImGui::Button(IMGUI_JP("前のクリップ"))) { StartSequenceClip(m_SequenceIndex - 1); }
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("次のクリップ"))) { StartSequenceClip(m_SequenceIndex + 1); }
	if (ImGui::Button(IMGUI_JP("最初から再生"))) { StartSequenceClip(m_SequenceIndex); }
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("連続再生をやり直す"))) { StartSequenceClip(0); m_IsSequencePaused = false; }
	ImGui::SliderFloat(IMGUI_JP("視点の角度"), &m_ViewYawDegrees, -90.0f, 90.0f, IMGUI_JP("%.0f度"));
	ImGui::TextUnformatted(IMGUI_JP("F1でメインシーンへ"));
	ImGui::End();
}

// カメラを移動量と角度に合わせる.
void MotionCompareScene::UpdateCamera()
{
	CameraManager* p_camera_manager{ ServiceLocator::Get<CameraManager>() };
	if (!p_camera_manager) { return; }
	CameraBase* p_camera{ p_camera_manager->GetActive() };
	if (!p_camera) { return; }

	const float angle{ DirectX::XMConvertToRadians(m_ViewYawDegrees) };
	if (m_upMotionBricks) {
		const auto& position = m_upMotionBricks->GetPosition();
		const float orbit{ -m_upMotionBricks->GetYaw() };
		p_camera->SetPosition({ position.x + 4.5f * std::sin(orbit), 1.8f, position.z - 4.5f * std::cos(orbit) });
		p_camera->SetLook({ position.x, 0.95f, position.z });
		p_camera->UpdateViewProjection();
		return;
	}
	p_camera->SetPosition({ 5.0f * std::sin(angle), 2.0f, -m_Travel - 5.0f * std::cos(angle) });
	p_camera->SetLook({ 0.0f, 1.0f, -m_Travel });
	p_camera->UpdateViewProjection();
}

// 連続再生のクリップを進めて、選択中の姿勢を反映する.
void MotionCompareScene::UpdateSequencePose(const DirectX::XMMATRIX& ModelScale)
{
	if (m_IsSequenceSamplePoses) {
		if (m_ProbeFrameIndex > 0 && m_ProbeFrameIndex % 3 == 0 && !m_IsProbeRendered) {
			if (m_SequenceIndex + 1 == static_cast<int>(m_SequenceClips.size())) { ++m_SequenceCycles; }
			StartSequenceClip(m_SequenceIndex + 1);
		}
		m_SequenceSeconds = m_upCandidateActor->GetCurrentAnimationDurationSeconds()
			* static_cast<float>(m_ProbeFrameIndex % 3) * 0.5f;
	}
	else if (!m_IsSequencePaused && (!m_IsProbeEnabled || m_ProbeFrameIndex > 0)) {
		if (m_IsSequenceAtEnd) {
			if (m_SequenceIndex + 1 == static_cast<int>(m_SequenceClips.size())) { ++m_SequenceCycles; }
			StartSequenceClip(m_SequenceIndex + 1);
		}
		const float duration = m_upCandidateActor->GetCurrentAnimationDurationSeconds();
		m_SequenceSeconds = std::min(duration, m_SequenceSeconds + GameTime::GetDeltaTime());
		m_IsSequenceAtEnd = m_SequenceSeconds >= duration;
	}
	DrawControls();
	m_upCandidateActor->SetWorldMatrix(ModelScale);
	m_upCandidateActor->SetCurrentFrame(m_SequenceSeconds * 30.0f);
	m_upCandidateActor->Update();
}

// 比較中の左右の姿勢を更新し、右側の接地を記録する.
void MotionCompareScene::UpdateComparePoses(const DirectX::XMMATRIX& ModelScale, bool HoldProbeStart)
{
	const float playback_speed = m_MoveSpeed > 0.0f && m_IsLinkGaitSpeed
		? std::clamp(m_MoveSpeed / m_GaitReferenceSpeed, 0.4f, 3.0f) : m_PlaybackSpeed;
	if (m_upBaselineActor) {
		m_upBaselineActor->SetWorldMatrix(ModelScale * DirectX::XMMatrixTranslation(-1.35f, 0.0f, -m_Travel));
		m_upBaselineActor->SetFootIKEnabled(m_IsProbeEnabled ? false : m_IsFootIKEnabled);
		m_upBaselineActor->SetPlaybackSpeed(playback_speed);
		if (m_IsPaused) { m_upBaselineActor->SetCurrentFrame(m_ScrubSeconds * 30.0f * playback_speed); }
		if (HoldProbeStart) { m_upBaselineActor->SkipNextAnimationAdvance(); }
		m_upBaselineActor->Update();
	}
	if (m_upCandidateActor) {
		const bool initialize_matching_start = HoldProbeStart && m_IsMotionMatching && !m_IsProbeMatchingInitialized;
		m_upCandidateActor->SetWorldMatrix(ModelScale * DirectX::XMMatrixTranslation(1.35f, 0.0f, -m_Travel));
		m_upCandidateActor->SetFootIKEnabled(m_IsFootIKEnabled);
		if (!m_IsMotionMatching) { m_upCandidateActor->SetPlaybackSpeed(playback_speed); }
		if (m_IsMotionMatching && (!HoldProbeStart || initialize_matching_start)) {
			DirectX::XMFLOAT3 desired{0, 0, -m_MoveSpeed};
			if (m_IsProbeEnabled && m_MoveSpeed == 0) {
				const unsigned int stage = (m_ProbeFrameIndex / 30) % 6;
				if (stage == 0) { desired.z = -4; }
				if (stage == 2) { desired.x = 4; }
				if (stage == 3) { desired.x = -4; }
				if (stage == 4) { desired.z = -8; }
			}
			if (!m_upCandidateActor->SetMotionMatchingVelocity(desired)) { throw std::runtime_error("Motion database unavailable"); }
		}
		else {
			m_upCandidateActor->DisableMotionMatching();
			if (m_IsPaused) { m_upCandidateActor->SetCurrentFrame(m_ScrubSeconds * 30.0f * playback_speed); }
		}
		// 撮影準備中とframe0は初期姿勢のまま描画する.
		if (HoldProbeStart) { m_upCandidateActor->SkipNextAnimationAdvance(); }
		m_upCandidateActor->Update();
		if (initialize_matching_start) {
			// 初回検索のクリップを0秒へ戻し、準備中に姿勢も揃える.
			m_upCandidateActor->SetCurrentFrame(0.0f);
			m_upCandidateActor->ClearAnimationCrossFade();
			m_IsProbeMatchingInitialized = true;
		}
		if (m_IsProbeEnabled && m_IsMotionMatching && m_ProbeWarmupFrames == 0) {
			{
				const int clip_index{ m_upCandidateActor->GetCurrentClipIndex() };
				const auto& clips{ m_upCandidateActor->GetClips() };
				if (clip_index < 0 || static_cast<size_t>(clip_index) >= clips.size()) {
					throw std::runtime_error("Motion matching clip unavailable");
				}
				std::ofstream output = OpenProbeOutput(m_ProbeDirectory / "matching.csv", std::ios::app);
				output
				<< m_ProbeFrameIndex << ',' << clips[static_cast<size_t>(clip_index)].Name << ','
				<< m_upCandidateActor->GetCurrentAnimationSeconds() << ',' << m_upCandidateActor->GetPlaybackSpeed() << '\n';
				CloseProbeOutput(output);
			}
		}
		if (HoldProbeStart && m_ProbeWarmupFrames > 0) { return; }
		++m_FootSamples;
		for (int side = 0; side < 2; ++side) {
			if (m_upCandidateActor->IsFootIKLocked(side)) {
				++m_LockedSamples[side];
				m_MaxAnchorError[side] = std::max(m_MaxAnchorError[side],
					m_upCandidateActor->GetFootIKAnchorError(side));
			}
		}
	}
}

#endif
