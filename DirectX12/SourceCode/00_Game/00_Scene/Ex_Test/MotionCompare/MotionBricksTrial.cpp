#include "stdafx.h"
#include "MotionBricksTrial.h"

#if _DEBUG
#include <algorithm>
#include <cmath>
#include <cstring>
#include <filesystem>

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/00_Scene/SceneManager.h"
#include "00_Game/50_Input/Input.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	constexpr float WALK_SPEED = 1.25f;
	constexpr float RUN_SPEED = 3.0f;
	constexpr float CLIP_REFERENCE_SPEED = 8.0f; // Runと同じ既存クリップの接地速度.
	constexpr float MODEL_SCALE = 1.36f;
	constexpr auto POSE_TIMEOUT = std::chrono::milliseconds{ 450 };

	// ゲームの物理入力から単軸の方向を求める.
	float Axis(int Positive, int Negative)
	{
		return static_cast<float>(Input::IsKeyPress(Positive)) - static_cast<float>(Input::IsKeyPress(Negative));
	}
}

// 推論プロセスが作った共有メモリへ接続する.
MotionBricksTrial::MotionBricksTrial()
	: m_Mapping{ nullptr }
	, m_pShared{ nullptr }
	, m_Pose{}
	, m_PoseAt{}
	, m_Position{}
	, m_PreviousLeft{}
	, m_PreviousRight{}
	, m_Log{}
	, m_Sequence{ 0 }
	, m_Frame{ 0 }
	, m_PreviousContacts{ 0 }
	, m_Yaw{ DirectX::XMConvertToRadians(35.0f) }
	, m_IsEnabled{ GetEnvironmentVariableW(L"SENZAN_MB_BASELINE", nullptr, 0) <= 1 }
	, m_IsCombat{ false }
	, m_IsFresh{ false }
	, m_IsFixedInput{ GetEnvironmentVariableW(L"SENZAN_MB_FIXED", nullptr, 0) > 1 }
	, m_ClipSlot{ -1 }
{
	std::array<wchar_t, 1024> path{};
	const DWORD path_length{ GetEnvironmentVariableW(L"SENZAN_MB_LOG", path.data(), static_cast<DWORD>(path.size())) };
	if (path_length > 0 && path_length < path.size()) {
		if (GetEnvironmentVariableW(L"SENZAN_MB_REENTER", nullptr, 0) > 1) {
			m_Log.open(std::filesystem::path(path.data()), std::ios::app | std::ios::ate);
		}
		else { m_Log.open(std::filesystem::path(path.data())); }
		if (m_Log && m_Log.tellp() == 0) { m_Log << "frame,sequence,source,style,forward,right,request_m_s,actual_m_s,model_m_s,inference_ms,frame_ms,left_slip_m,right_slip_m,left_x,left_y,left_z,right_x,right_y,right_z,contact_mask\n"; }
	}
	std::array<wchar_t, 128> name{};
	const DWORD length{ GetEnvironmentVariableW(L"SENZAN_MB_MAP", name.data(), static_cast<DWORD>(name.size())) };
	if (length == 0 || length >= name.size()) { return; }
	m_Mapping = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, name.data());
	if (!m_Mapping) { return; }
	auto* p_shared = static_cast<Shared*>(MapViewOfFile(m_Mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, 8192));
	if (!p_shared) { return; }
	if (std::memcmp(p_shared->Magic, "SMB2", 4) != 0) { UnmapViewOfFile(p_shared); return; }
	m_pShared = p_shared;
	m_Sequence = m_pShared->PoseSequence;
}

// シーンを離れたら推論を休止する.
MotionBricksTrial::~MotionBricksTrial()
{
	if (m_pShared) {
		InterlockedExchange(&m_pShared->Active, 0);
		UnmapViewOfFile(m_pShared);
	}
	if (m_Mapping) { CloseHandle(m_Mapping); }
}

// 入力と移動はゲーム側で確定し、生成した水平位置は使わない.
void MotionBricksTrial::Update(MmdlActor& Actor)
{
	if (Input::IsKeyDown(VK_F6)) { m_IsEnabled = !m_IsEnabled; }
	if (Input::IsKeyDown(VK_TAB)) { m_IsCombat = !m_IsCombat; }

	float forward{};
	float right{};
	float speed{ WALK_SPEED };
	if (m_IsFixedInput) {
		const auto stage{ m_Frame / 90 };
		forward = stage == 1 || stage == 2 ? 1.0f : (stage == 4 ? -1.0f : 0.0f);
		right = stage == 3 ? 1.0f : (stage == 4 || stage == 6 ? -1.0f : 0.0f);
		speed = stage == 2 || stage == 4 ? RUN_SPEED : WALK_SPEED;
		m_IsCombat = stage >= 6;
	}
	else if (const HWND active{ GetActiveWindow() }; active && active == GetForegroundWindow() && !ImGui::GetIO().WantTextInput) {
		forward = Axis('W', 'S');
		right = Axis('D', 'A');
		speed = Input::IsKeyPress(VK_SHIFT) ? RUN_SPEED : WALK_SPEED;
		m_Yaw += Axis(VK_RIGHT, VK_LEFT) * GameTime::GetDeltaTime();
	}
	const float length{ std::hypot(forward, right) };
	if (length > 0.0f) {
		forward /= length;
		right /= length;
	}
	else { speed = 0.0f; }

	const float frame_dt{ GameTime::GetDeltaTime() };
	const float step{ m_IsFixedInput ? 1.0f / 60.0f : std::clamp(frame_dt, 0.0f, 0.05f) };
	const auto basis{ DirectX::XMMatrixRotationY(m_Yaw) };
	const auto velocity{ DirectX::XMVector3TransformNormal(DirectX::XMVectorSet(right * speed, 0.0f, forward * speed, 0.0f), basis) };
	const auto previous{ m_Position };
	DirectX::XMStoreFloat3(&m_Position, DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&m_Position), DirectX::XMVectorScale(velocity, step)));

	Send(forward, right, speed, m_Yaw);
	Read();
	m_IsFresh = m_IsEnabled && m_Sequence &&
		std::chrono::steady_clock::now() - m_PoseAt < POSE_TIMEOUT;

	const bool moving{ speed > 0.0f };
	const int clip_slot{ !moving ? 0 : std::abs(right) > std::abs(forward) ? (right > 0.0f ? 3 : 4) : (forward > 0.0f ? 1 : 2) };
	if (clip_slot != m_ClipSlot) {
		constexpr const char* CLIPS[]{
			"dual_sword_ue_idle_fk_v1", "player_run_speed8_stride_v4", "dual_sword_ue_run_bw_sync_v1",
			"dual_sword_ue_run_r_facingfw_sync_v1", "dual_sword_ue_run_l_facingfw_sync_v1"
		};
		Actor.PlayAnimation(CLIPS[clip_slot]);
		m_ClipSlot = clip_slot;
	}
	Actor.SetPlaybackSpeed(moving ? speed / CLIP_REFERENCE_SPEED : 1.0f);
	Actor.SetFootIKEnabled(false);
	// Playerのローカル前方は-Z. 速度とカメラは同じ+Z基準で扱う.
	const auto model_rotation{ DirectX::XMMatrixRotationY(m_Yaw + DirectX::XM_PI) };
	const auto model_world{ DirectX::XMMatrixScaling(MODEL_SCALE, MODEL_SCALE, MODEL_SCALE) *
		model_rotation * DirectX::XMMatrixTranslation(m_Position.x, m_Position.y, m_Position.z) };
	Actor.SetWorldMatrix(model_world);
	Actor.Update();

	if (m_Log) {
		DirectX::XMFLOAT3 left{}, right_foot{};
		const bool feet_found{ Actor.TryGetBoneModelPosition("player_Toe_L", left) &&
			Actor.TryGetBoneModelPosition("player_Toe_R", right_foot) };
		const DWORD contact{ m_IsFresh && feet_found ? m_Pose.ContactMask : 0 };
		DirectX::XMStoreFloat3(&left, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&left), model_world));
		DirectX::XMStoreFloat3(&right_foot, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&right_foot), model_world));
		const DWORD held_contacts{ contact & m_PreviousContacts };
		m_Log << m_Frame << ',' << m_Sequence << ',' << (m_IsFresh ? "motionbricks" : "clip") << ','
			<< m_IsCombat << ',' << forward << ',' << right << ',' << speed << ','
			<< (step > 0.0f ? std::hypot(m_Position.x - previous.x, m_Position.z - previous.z) / step : 0.0f) << ',';
		if (m_IsFresh) { m_Log << m_Pose.GeneratedSpeed << ',' << m_Pose.InferenceMs; }
		else { m_Log << ','; }
		m_Log << ',' << frame_dt * 1000.0f << ',';
		if (held_contacts & 1) { m_Log << std::hypot(left.x - m_PreviousLeft.x, left.z - m_PreviousLeft.z); }
		m_Log << ',';
		if (held_contacts & 2) { m_Log << std::hypot(right_foot.x - m_PreviousRight.x, right_foot.z - m_PreviousRight.z); }
		m_Log << ',' << left.x << ',' << left.y << ',' << left.z << ',' << right_foot.x << ',' << right_foot.y
			<< ',' << right_foot.z << ',' << contact << '\n';
		m_PreviousContacts = contact;
		m_PreviousLeft = left;
		m_PreviousRight = right_foot;
	}

	ImGui::Begin("MotionBricks");
	ImGui::Checkbox(IMGUI_JP("生成モーション  F6"), &m_IsEnabled);
	ImGui::Checkbox(IMGUI_JP("戦闘歩行  Tab"), &m_IsCombat);
	ImGui::TextUnformatted(IMGUI_JP("WASD 移動 / Shift 走る / 左右キー 視点 / F1 戻る"));
	ImGui::Text("%s  |  %.2f m/s", m_IsFresh ? "MotionBricks" : "Clip", static_cast<double>(speed));
	if (m_IsFresh) { ImGui::Text("Inference %.2f ms", static_cast<double>(m_Pose.InferenceMs)); }
	ImGui::End();
	++m_Frame;
	if (m_IsFixedInput) {
		static bool s_IsReloaded{ false };
		if (m_Frame == 300 && !s_IsReloaded && GetEnvironmentVariableW(L"SENZAN_MB_REENTER", nullptr, 0) > 1) {
			if (auto* p_manager = ServiceLocator::Get<SceneManager>()) {
				s_IsReloaded = true;
				p_manager->LoadScene(SceneManager::eList::MotionCompare);
			}
		}
		if (m_Frame == 720) { PostQuitMessage(0); }
	}
}

// 新しい指示と連番を共有する.
void MotionBricksTrial::Send(float Forward, float Right, float Speed, float Facing) noexcept
{
	if (!m_pShared) { return; }
	if (!m_IsEnabled) {
		InterlockedExchange(&m_pShared->Active, 0);
		m_Sequence = m_pShared->PoseSequence;
		m_PoseAt = {};
		return;
	}
	InterlockedIncrement(&m_pShared->CommandSequence);
	m_pShared->Forward = Forward;
	m_pShared->Right = Right;
	m_pShared->Speed = Speed;
	m_pShared->Facing = Facing;
	m_pShared->Style = m_IsCombat ? 1 : 0;
	InterlockedIncrement(&m_pShared->CommandSequence);
	InterlockedExchange(&m_pShared->Active, 1);
}

// 連番で書き込みの完了を確認する.
void MotionBricksTrial::Read() noexcept
{
	if (!m_pShared || !m_IsEnabled) { return; }
	const LONG before{ m_pShared->PoseSequence };
	if (!before || (before & 1) || before == m_Sequence) { return; }
	MemoryBarrier();
	Pose pose{};
	std::memcpy(&pose, &m_pShared->Sample, sizeof(pose));
	MemoryBarrier();
	if (m_pShared->PoseSequence != before || !std::isfinite(pose.GeneratedSpeed) || !std::isfinite(pose.InferenceMs)) { return; }
	for (const auto& bone : pose.Bones) {
		const auto q{ DirectX::XMLoadFloat4(&bone.Rotation) };
		const float length{ DirectX::XMVectorGetX(DirectX::XMVector4LengthSq(q)) };
		if (!std::isfinite(length) || length < 0.001f || !std::isfinite(bone.Translation.x) ||
			!std::isfinite(bone.Translation.y) || !std::isfinite(bone.Translation.z)) { return; }
	}
	m_Sequence = before;
	m_Pose = pose;
	m_PoseAt = std::chrono::steady_clock::now();
}

// リターゲット済みのローカル姿勢から階層を更新する.
void MotionBricksTrial::Apply(void* pContext, const XSkeleton::SkeletalData& Skeleton,
	std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds)
{
	const auto& trial{ *static_cast<const MotionBricksTrial*>(pContext) };
	if (!trial.m_IsFresh || Skeleton.Bones.size() != BONE_COUNT || Locals.size() != BONE_COUNT || Worlds.size() != BONE_COUNT) { return; }
	for (size_t i = 0; i < BONE_COUNT; ++i) {
		if (Skeleton.Bones[i].ParentIndex < -1 || Skeleton.Bones[i].ParentIndex >= static_cast<int>(i)) { return; }
	}
	for (size_t i = 0; i < BONE_COUNT; ++i) {
		const auto& bone{ trial.m_Pose.Bones[i] };
		Locals[i] = DirectX::XMMatrixRotationQuaternion(DirectX::XMQuaternionNormalize(DirectX::XMLoadFloat4(&bone.Rotation))) *
			DirectX::XMMatrixTranslationFromVector(DirectX::XMLoadFloat3(&bone.Translation));
		const int parent{ Skeleton.Bones[i].ParentIndex };
		Worlds[i] = parent >= 0 ? Locals[i] * Worlds[parent] : Locals[i];
	}
}
#endif