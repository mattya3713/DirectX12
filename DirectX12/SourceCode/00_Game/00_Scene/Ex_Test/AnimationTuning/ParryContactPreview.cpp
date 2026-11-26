#include "ParryContactPreview.h"

#if _DEBUG
#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iterator>
#include <limits>
#include <sstream>
#include <stdexcept>

#include "DirectXTex.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/Character.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/ActionTimelineSettings.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/20_Render/Debug/DebugColliderRenderer.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"
#include "10_Ggraphic/30_Asset/RuntimeFormat/RuntimeFormatIO.h"
#include "99_Utility/Debug/Imgui/GameView.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	using DirectX::operator+;
	using DirectX::operator-;
	using DirectX::operator*;
	using DirectX::operator/;
	using DirectX::XMFLOAT3;
	using DirectX::XMMATRIX;
	using DirectX::XMVECTOR;
	using DirectX::XMLoadFloat3;
	using DirectX::XMVector3TransformCoord;
	using DirectX::XMVectorLerp;

	constexpr float PLAYER_SCALE{ 1.36f };
	constexpr float BOSS_SCALE{ 2.625f };
	constexpr float BOSS_OFFSET{ 2.0191f };
	constexpr float PLAYER_OFFSET{ 0.1284f };
	constexpr float DURATION{ 0.80f };
	constexpr float STEP{ 1.0f / 60.0f };
	constexpr float SURFACE_CLEARANCE{ 0.002f }; // 三角形の計算誤差を除く分離幅.
	constexpr float CONTACT_TOLERANCE{ 0.012f }; // 刀身表面の接点どうしの許容差.
	constexpr float EPSILON{ 1.0e-5f };
	constexpr int COMPARISON_FRAMES{ 30 };
	constexpr int MOVIE_FRAMES{ 49 };
	constexpr int REPEAT_FRAMES{ 3 };
	constexpr int CAPTURE_COUNT{ COMPARISON_FRAMES + MOVIE_FRAMES + REPEAT_FRAMES };
	const std::string PLAYER_CLIP{ "player_parry" };
	const std::string BOSS_CLIP{ "boss_attack1" };
	const std::string PLAYER_HAND{ "player_Hand_R" };
	const std::string BOSS_HAND{ "boss_Hand_R" };
	const std::string OTHER_HAND{ "player_Hand_L" };
	const std::filesystem::path PLAYER_MODEL{ "Data/Model/mmdl/mskin/player.mskn" };
	const std::filesystem::path BOSS_MODEL{ "Data/Model/mmdl/mskin/boss.mskn" };
	constexpr std::array<const char*, 5> CASE_NAMES{ "near", "standard", "far", "unreachable", "offset" };
	constexpr std::array<XMFLOAT3, 5> BOSS_POSITIONS{{
		{ -0.96f, 0.0f, 4.44f }, { -0.96f, 0.0f, 4.58f }, { -0.96f, 0.0f, 4.82f },
		{ -0.96f, 0.0f, 9.25f }, { -0.82f, 0.0f, 4.58f }
	}};

	XMFLOAT3 Store(DirectX::FXMVECTOR Vector) noexcept
	{
		XMFLOAT3 result{};
		DirectX::XMStoreFloat3(&result, Vector);
		return result;
	}

	float Length(DirectX::FXMVECTOR Vector) noexcept
	{
		return DirectX::XMVectorGetX(DirectX::XMVector3Length(Vector));
	}

	float Dot(DirectX::FXMVECTOR A, DirectX::FXMVECTOR B) noexcept
	{
		return DirectX::XMVectorGetX(DirectX::XMVector3Dot(A, B));
	}

	float Ease(float Value) noexcept
	{
		const float t{ std::clamp(Value, 0.0f, 1.0f) };
		return t * t * (3.0f - 2.0f * t);
	}

	// 両線分上の最短点を求める. 交差時もフレーム固有の点を返す.
	template<typename Blade>
	float BladeGap(const Blade& Player, const Blade& Boss, XMFLOAT3& Out) noexcept
	{
		const auto p{ XMLoadFloat3(&Player.Start) }, q{ XMLoadFloat3(&Boss.Start) };
		const auto u{ XMLoadFloat3(&Player.End) - p }, v{ XMLoadFloat3(&Boss.End) - q }, w{ p - q };
		const float a{ Dot(u, u) }, b{ Dot(u, v) }, c{ Dot(v, v) };
		const float d{ Dot(u, w) }, e{ Dot(v, w) };
		if (a < EPSILON || c < EPSILON) { return -1.0f; }
		const float denominator{ a * c - b * b };
		float s{ denominator > EPSILON ? std::clamp((b * e - c * d) / denominator, 0.0f, 1.0f) : 0.0f };
		const float t{ std::clamp((b * s + e) / c, 0.0f, 1.0f) };
		s = std::clamp((b * t - d) / a, 0.0f, 1.0f);
		const auto player{ p + s * u }, boss{ q + t * v };
		Out = Store(XMVectorLerp(player, boss, 0.5f));
		return Length(player - boss);
	}

	struct Pose final
	{
		const XSkeleton::SkeletalData& Skeleton;
		std::vector<XMMATRIX>& Locals;
		std::vector<XMMATRIX>& Worlds;

		int Parent(int Joint) const noexcept { return Skeleton.Bones[Joint].ParentIndex; }

		void SetWorld(int Joint, const XMMATRIX& World) const noexcept
		{
			const int parent{ Parent(Joint) };
			Locals[Joint] = parent < 0 ? World : World * DirectX::XMMatrixInverse(nullptr, Worlds[parent]);
			for (int i{ Joint }; i < static_cast<int>(Worlds.size()); ++i)
			{
				const int ancestor{ Parent(i) };
				Worlds[i] = ancestor < 0 ? Locals[i] : Locals[i] * Worlds[ancestor];
			}
		}

		void Aim(int Joint, DirectX::FXMVECTOR From, DirectX::FXMVECTOR To) const noexcept
		{
			if (Length(From) < EPSILON || Length(To) < EPSILON) { return; }
			const auto from{ DirectX::XMVector3Normalize(From) };
			const auto to{ DirectX::XMVector3Normalize(To) };
			const float cosine{ std::clamp(Dot(from, to), -1.0f, 1.0f) };
			auto axis{ DirectX::XMVector3Cross(from, to) };
			if (Length(axis) < EPSILON)
			{
				if (cosine > 0.0f) { return; }
				const auto basis{ std::abs(DirectX::XMVectorGetY(from)) < 0.8f
					? DirectX::XMVectorSet(0, 1, 0, 0) : DirectX::XMVectorSet(1, 0, 0, 0) };
				axis = DirectX::XMVector3Cross(from, basis);
			}
			auto world{ Worlds[Joint] * DirectX::XMMatrixRotationAxis(axis, std::acos(cosine)) };
			world.r[3] = Worlds[Joint].r[3];
			SetWorld(Joint, world);
		}
	};

	struct Arm final
	{
		int Wrist;
		int Elbow;
		int Upper;

		bool IsValid() const noexcept { return Upper >= 0; }
	};

	Arm FindArm(const Pose& PoseState, const std::string& Hand) noexcept
	{
		const int wrist{ PoseState.Skeleton.FindBoneIndex(Hand) };
		const int elbow{ wrist >= 0 ? PoseState.Parent(wrist) : -1 };
		return { wrist, elbow, elbow >= 0 ? PoseState.Parent(elbow) : -1 };
	}

	float RotationChange(const XMMATRIX& A, const XMMATRIX& B) noexcept
	{
		XMVECTOR scale{}, qa{}, qb{}, position{};
		if (!DirectX::XMMatrixDecompose(&scale, &qa, &position, A) ||
			!DirectX::XMMatrixDecompose(&scale, &qb, &position, B)) { return 0.0f; }
		const float cosine{ std::abs(DirectX::XMVectorGetX(DirectX::XMQuaternionDot(qa, qb))) };
		return DirectX::XMConvertToDegrees(2.0f * std::acos(std::clamp(cosine, 0.0f, 1.0f)));
	}

	struct SolveResult final
	{
		XMFLOAT3 Elbow;
		std::array<float, 3> JointDegrees;
		float LengthError;
		bool Reached;
	};

	// 元ポーズの肘を曲げる向きを使い、回転だけで両方の腕の長さを保つ.
	SolveResult SolveArm(const Pose& PoseState, const Arm& Chain, const XMMATRIX& TargetWrist) noexcept
	{
		const auto upper{ PoseState.Worlds[Chain.Upper].r[3] };
		const auto elbow{ PoseState.Worlds[Chain.Elbow].r[3] };
		const auto wrist{ PoseState.Worlds[Chain.Wrist].r[3] };
		const float upper_length{ Length(elbow - upper) }, lower_length{ Length(wrist - elbow) };
		const auto offset{ TargetWrist.r[3] - upper };
		const float distance{ Length(offset) };
		if (upper_length < EPSILON || lower_length < EPSILON || distance < EPSILON) { return {}; }

		const XMVECTOR direction{ offset / distance };
		const float shortest{ std::abs(upper_length - lower_length) + EPSILON };
		const float longest{ upper_length + lower_length - EPSILON };
		const float clamped{ std::clamp(distance, shortest, longest) };
		auto pole{ elbow - upper - direction * Dot(elbow - upper, direction) };
		if (Length(pole) < EPSILON)
		{
			const auto basis{ std::abs(DirectX::XMVectorGetY(direction)) < 0.8f
				? DirectX::XMVectorSet(0, 1, 0, 0) : DirectX::XMVectorSet(1, 0, 0, 0) };
			pole = DirectX::XMVector3Cross(direction, basis);
		}
		const float along{ (upper_length * upper_length - lower_length * lower_length + clamped * clamped) / (2.0f * clamped) };
		const float bend{ std::sqrt((std::max)(0.0f, upper_length * upper_length - along * along)) };
		const auto goal_elbow{ upper + along * direction + bend * DirectX::XMVector3Normalize(pole) };
		const auto goal_wrist{ upper + clamped * direction };
		const std::array<XMMATRIX, 3> original{ PoseState.Locals[Chain.Upper], PoseState.Locals[Chain.Elbow], PoseState.Locals[Chain.Wrist] };

		PoseState.Aim(Chain.Upper, elbow - upper, goal_elbow - upper);
		const auto solved_elbow{ PoseState.Worlds[Chain.Elbow].r[3] };
		PoseState.Aim(Chain.Elbow, PoseState.Worlds[Chain.Wrist].r[3] - solved_elbow, goal_wrist - solved_elbow);
		auto hand{ TargetWrist };
		hand.r[3] = PoseState.Worlds[Chain.Wrist].r[3];
		PoseState.SetWorld(Chain.Wrist, hand);
		const float length_error{ (std::max)(std::abs(Length(solved_elbow - upper) - upper_length),
			std::abs(Length(hand.r[3] - solved_elbow) - lower_length)) };
		return { Store(goal_elbow), { RotationChange(original[0], PoseState.Locals[Chain.Upper]),
			RotationChange(original[1], PoseState.Locals[Chain.Elbow]), RotationChange(original[2], PoseState.Locals[Chain.Wrist]) },
			length_error, distance >= shortest && distance <= longest && Length(hand.r[3] - goal_wrist) < 0.002f };
	}


	using HandSurface = std::vector<std::array<XMFLOAT3, 3>>;

	// 右手が主に動かす三角形を、スキンオフセットで手首の座標に戻す.
	HandSurface ReadHandSurface(const std::filesystem::path& Path, const std::string& Hand,
		const XMFLOAT3& BladeStart, const XMFLOAT3& BladeEnd)
	{
		RuntimeFormat::MsknData mesh{};
		if (!RuntimeFormatIO::ReadMskn(Path, mesh)) { throw std::runtime_error("Cannot read the parry preview blade mesh."); }
		const auto hand{ std::find_if(mesh.Bones.begin(), mesh.Bones.end(), [&](const auto& bone) { return Hand == bone.Name; }) };
		if (hand == mesh.Bones.end()) { throw std::runtime_error("Cannot find the parry preview hand."); }
		const auto hand_index{ static_cast<int>(hand - mesh.Bones.begin()) };
		HandSurface surface;
		const auto blade_start{ XMLoadFloat3(&BladeStart) };
		const auto blade_axis{ XMLoadFloat3(&BladeEnd) - blade_start };
		const float blade_length_sq{ Dot(blade_axis, blade_axis) };
		for (std::size_t i{}; i + 2 < mesh.Indices.size(); i += 3)
		{
			std::array<XMFLOAT3, 3> triangle{};
			bool attached{ true };
			for (std::size_t j{}; j < triangle.size(); ++j)
			{
				const auto& vertex{ mesh.Vertices[mesh.Indices[i + j]] };
				const auto weight{ std::max_element(std::begin(vertex.BoneWeights), std::end(vertex.BoneWeights)) };
				const auto& slot{ mesh.SkinSlots[vertex.BoneIndices[weight - std::begin(vertex.BoneWeights)]] };
				if (slot.BoneIndex != hand_index) { attached = false; break; }
				triangle[j] = Store(XMVector3TransformCoord(XMLoadFloat3(&vertex.Position),
					DirectX::XMLoadFloat4x4(&slot.OffsetMatrix)));
			}
			if (attached && std::all_of(triangle.begin(), triangle.end(), [&](const XMFLOAT3& point) {
				const float u{ Dot(XMLoadFloat3(&point) - blade_start, blade_axis) / blade_length_sq };
				return u > 0.10f && u < 1.13f;
			})) { surface.push_back(triangle); }
		}
		if (surface.empty()) { throw std::runtime_error("Cannot find the parry preview blade surface."); }
		return surface;
	}

	// 刀身の指定断面とメッシュの交線から、相手を向く表面の一点を選ぶ.
	XMFLOAT3 BladeSurfacePoint(const HandSurface& Surface, const XMFLOAT3& Start, const XMFLOAT3& End,
		float Fraction, const XMMATRIX& HandWorld, DirectX::FXMVECTOR Direction) noexcept
	{
		const auto start{ XMLoadFloat3(&Start) }, end{ XMLoadFloat3(&End) };
		const auto origin{ XMVectorLerp(start, end, Fraction) };
		const auto axis{ DirectX::XMVector3Normalize(end - start) };
		float best{ -(std::numeric_limits<float>::max)() };
		XMVECTOR result{ origin };
		for (const auto& triangle : Surface)
		{
			for (std::size_t i{}; i < triangle.size(); ++i)
			{
				const auto a{ XMLoadFloat3(&triangle[i]) }, b{ XMLoadFloat3(&triangle[(i + 1) % triangle.size()]) };
				const float da{ Dot(a - origin, axis) }, db{ Dot(b - origin, axis) };
				if ((da > 0.0f) == (db > 0.0f) || std::abs(da - db) < EPSILON) { continue; }
				const auto sample{ XMVectorLerp(a, b, da / (da - db)) };
				const float projection{ Dot(DirectX::XMVector3TransformNormal(sample - origin, HandWorld), Direction) };
				if (projection > best) { best = projection; result = sample; }
			}
		}
		return Store(result);
	}


	struct WorldTriangle final
	{
		std::array<XMVECTOR, 3> Points;
		XMVECTOR Minimum;
		XMVECTOR Maximum;
	};

	std::vector<WorldTriangle> TransformSurface(const HandSurface& Surface, const XMMATRIX& World)
	{
		std::vector<WorldTriangle> triangles;
		triangles.reserve(Surface.size());
		for (const auto& local : Surface)
		{
			const std::array<XMVECTOR, 3> points{
				XMVector3TransformCoord(XMLoadFloat3(&local[0]), World),
				XMVector3TransformCoord(XMLoadFloat3(&local[1]), World),
				XMVector3TransformCoord(XMLoadFloat3(&local[2]), World) };
			triangles.push_back({ points,
				DirectX::XMVectorMin(points[0], DirectX::XMVectorMin(points[1], points[2])),
				DirectX::XMVectorMax(points[0], DirectX::XMVectorMax(points[1], points[2])) });
		}
		return triangles;
	}

	// 一本の辺が相手の三角形内を通過する位置を返す.
	bool IntersectEdge(DirectX::FXMVECTOR Start, DirectX::FXMVECTOR End,
		const std::array<XMVECTOR, 3>& Face, XMVECTOR& Out) noexcept
	{
		const auto ray{ End - Start }, edge1{ Face[1] - Face[0] }, edge2{ Face[2] - Face[0] };
		const auto cross{ DirectX::XMVector3Cross(ray, edge2) };
		const float determinant{ Dot(edge1, cross) };
		if (std::abs(determinant) < 1.0e-10f) { return false; }
		const auto offset{ Start - Face[0] };
		const float u{ Dot(offset, cross) / determinant };
		if (u < 0.0f || u > 1.0f) { return false; }
		const auto side{ DirectX::XMVector3Cross(offset, edge1) };
		const float v{ Dot(ray, side) / determinant };
		if (v < 0.0f || u + v > 1.0f) { return false; }
		const float t{ Dot(edge2, side) / determinant };
		if (t < 0.0f || t > 1.0f) { return false; }
		Out = XMVectorLerp(Start, End, t);
		return true;
	}

	bool FindBladeIntersection(const std::vector<WorldTriangle>& Player, const std::vector<WorldTriangle>& Boss,
		DirectX::FXMVECTOR Shift, XMVECTOR& Out) noexcept
	{
		for (const auto& player : Player)
		{
			const auto low{ player.Minimum + Shift }, high{ player.Maximum + Shift };
			for (const auto& boss : Boss)
			{
				const auto bound{ DirectX::XMVectorMax(low - boss.Maximum, boss.Minimum - high) };
				if ((DirectX::XMVectorGetX(bound) > 0.0f) || (DirectX::XMVectorGetY(bound) > 0.0f) ||
					(DirectX::XMVectorGetZ(bound) > 0.0f)) { continue; }
				const std::array<XMVECTOR, 3> moved{
					player.Points[0] + Shift, player.Points[1] + Shift, player.Points[2] + Shift };
				for (int edge{}; edge < 3; ++edge)
				{
					const int next{ (edge + 1) % 3 };
					if (IntersectEdge(moved[edge], moved[next], boss.Points, Out) ||
						IntersectEdge(boss.Points[edge], boss.Points[next], moved, Out)) { return true; }
				}
			}
		}
		return false;
	}

	// 選んだ断面だけで重なりを決めず、刃全体が離れる直前の接点を選び直す.
	bool FindContactSurfacePair(const HandSurface& Player, const HandSurface& Boss, const XMMATRIX& PlayerWorld,
		const XMMATRIX& BossWorld, DirectX::FXMVECTOR Normal, XMFLOAT3& OutPlayer, XMFLOAT3& OutBoss)
	{
		const auto player{ TransformSurface(Player, PlayerWorld) };
		const auto boss{ TransformSurface(Boss, BossWorld) };
		XMVECTOR witness{};
		if (!FindBladeIntersection(player, boss, DirectX::XMVectorZero(), witness)) { return true; }
		float low{ 0.0f }, high{ 0.80f };
		XMVECTOR sample{};
		if (FindBladeIntersection(player, boss, Normal * high, sample)) { return false; }
		for (int i{}; i < 12; ++i)
		{
			const float shift{ (low + high) * 0.5f };
			if (FindBladeIntersection(player, boss, Normal * shift, sample)) { low = shift; witness = sample; }
			else { high = shift; }
		}
		OutPlayer = Store(XMVector3TransformCoord(witness - Normal * low, DirectX::XMMatrixInverse(nullptr, PlayerWorld)));
		OutBoss = Store(XMVector3TransformCoord(witness, DirectX::XMMatrixInverse(nullptr, BossWorld)));
		return true;
	}

	template<typename Blade>
	Blade ReadBlade(const XMMATRIX& Hand, const XMFLOAT3& Start, const XMFLOAT3& End) noexcept
	{
		return { Store(XMVector3TransformCoord(XMLoadFloat3(&Start), Hand)),
			Store(XMVector3TransformCoord(XMLoadFloat3(&End), Hand)) };
	}
}

ParryContactPreview::Settings::Settings() noexcept
	: Start{ 0.10f }, Contact{ 0.35f }, Release{ 0.59f },
	PlayerBladePoint{ 0.58f }, BossBladePoint{ 0.40f }, WristPitch{ 0.0f }, WristYaw{ 0.0f }, BladeRoll{ 0.0f },
	MaxWristTravel{ 0.48f }, DeflectAngle{ 26.0f }, DeflectTime{ 0.24f }, DeflectDirection{ 0 }
{
}

// 二体を同じ床面に配置できるよう、ゲームと同じモデルと倍率を使う.
ParryContactPreview::ParryContactPreview(MmdlRenderer& Renderer)
	: m_upPlayer{ std::make_unique<MmdlActor>(PLAYER_MODEL, Renderer) }
	, m_upBoss{ std::make_unique<MmdlActor>(BOSS_MODEL, Renderer) }
	, m_Settings{}
	, m_Frame{}
	, m_Contact{}
	, m_PlayerWorld{ DirectX::XMMatrixScaling(PLAYER_SCALE, PLAYER_SCALE, PLAYER_SCALE) *
		DirectX::XMMatrixRotationY(DirectX::XM_PI) }
	, m_BossWorld{ DirectX::XMMatrixIdentity() }
	, m_BossHandOriginal{ DirectX::XMMatrixIdentity() }
	, m_PlayerHandSurface{ ReadHandSurface(PLAYER_MODEL, PLAYER_HAND,
		ActionTimelineSettings::PLAYER_RIGHT_START, ActionTimelineSettings::PLAYER_RIGHT_END) }
	, m_BossHandSurface{ ReadHandSurface(BOSS_MODEL, BOSS_HAND, Character::BOSS_SWORD_START, Character::BOSS_SWORD_END) }
	, m_PlayerSurfacePoint{}
	, m_BossSurfacePoint{}
	, m_ContactNormal{}
	, m_IsContactSurfaceValid{ false }
	, m_CapturePath{}
	, m_Time{ m_Settings.Contact }
	, m_Weight{ 0.0f }
	, m_Case{ 1 }
	, m_CaptureIndex{ 0 }
	, m_WarmupFrames{ 12 }
	, m_IsCorrectionEnabled{ true }
	, m_IsPlaying{ false }
	, m_IsContactDirty{ true }
	, m_IsEvaluatingAnchor{ false }
	, m_IsRendered{ false }
	, m_IsFinished{ false }
{
	m_upPlayer->SetWorldMatrix(m_PlayerWorld);
	m_upPlayer->PlayAnimation(PLAYER_CLIP);
	m_upBoss->PlayAnimation(BOSS_CLIP);
	if (m_upPlayer->GetCurrentAnimationDurationSeconds() < PLAYER_OFFSET + DURATION ||
		m_upBoss->GetCurrentAnimationDurationSeconds() < BOSS_OFFSET + DURATION)
	{
		throw std::runtime_error("Parry preview clips are missing or shorter than expected.");
	}
	m_upPlayer->ClearAnimationCrossFade();
	m_upBoss->ClearAnimationCrossFade();
	m_upPlayer->SetPreviewPoseModifier(&CorrectPlayer, this);
	m_upBoss->SetPreviewPoseModifier(&CorrectBoss, this);
	GameView::OpenRef() = true;

	std::array<wchar_t, 1024> directory{};
	const DWORD length{ GetEnvironmentVariableW(L"SENZAN_PARRY_PREVIEW", directory.data(), static_cast<DWORD>(directory.size())) };
	if (length >= directory.size()) { throw std::runtime_error("Parry preview output path is too long."); }
	if (length > 0)
	{
		m_CapturePath = directory.data();
		if (!m_CapturePath.is_absolute() || !std::filesystem::is_empty(m_CapturePath))
		{
			throw std::runtime_error("Parry preview capture requires an existing, empty absolute output directory.");
		}
		CaptureNextPose();
		WriteHeader();
	}
}

ParryContactPreview::~ParryContactPreview() = default;

void ParryContactPreview::Update(DirectX12& Device)
{
	if (!m_CapturePath.empty())
	{
		CapturePrevious(Device);
		if (m_IsFinished) { return; }
	}
	if (m_IsPlaying) { m_Time = std::fmod(m_Time + GameTime::GetDeltaTime(), DURATION); }
	DrawControls();
	if (m_IsContactDirty) { RefreshContact(); }
	Evaluate(m_Time);
	DrawReadout();

	const XMFLOAT3 eye{ 8.9f, 4.35f, 4.35f };
	const XMFLOAT3 target{ 0.0f, 1.8f, 3.45f };
	const auto view{ DirectX::XMMatrixLookAtLH(XMLoadFloat3(&eye), XMLoadFloat3(&target), DirectX::XMVectorSet(0, 1, 0, 0)) };
	const auto projection{ DirectX::XMMatrixPerspectiveFovLH(0.88f, 16.0f / 9.0f, 0.05f, 100.0f) };
	Device.SetCamera(view, projection, eye);
}

void ParryContactPreview::DrawControls()
{
	if (!m_CapturePath.empty())
	{
		const auto* p_viewport{ ImGui::GetMainViewport() };
		ImGui::SetNextWindowDockID(0, ImGuiCond_Always);
		ImGui::SetNextWindowPos({ p_viewport->Pos.x + p_viewport->Size.x * 0.72f, p_viewport->Pos.y + 32.0f });
		ImGui::SetNextWindowSize({ p_viewport->Size.x * 0.27f, 308.0f });
	}
	if (!ImGui::Begin(IMGUI_JP("刀の接触プレビュー")))
	{
		ImGui::End();
		return;
	}
	const bool interactive{ m_CapturePath.empty() };
	ImGui::BeginDisabled(!interactive);
	if (ImGui::Button(m_IsPlaying ? IMGUI_JP("停止") : IMGUI_JP("再生"))) { m_IsPlaying = !m_IsPlaying; }
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("前コマ"))) { m_Time = (std::max)(0.0f, m_Time - STEP); m_IsPlaying = false; }
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("次コマ"))) { m_Time = (std::min)(DURATION, m_Time + STEP); m_IsPlaying = false; }
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("接触予定"))) { m_Time = m_Settings.Contact; m_IsPlaying = false; }
	if (ImGui::SliderFloat(IMGUI_JP("共通時刻 (秒)"), &m_Time, 0.0f, DURATION, "%.3f")) { m_IsPlaying = false; }
	bool changed{ ImGui::Checkbox(IMGUI_JP("補正"), &m_IsCorrectionEnabled) };
	const char* cases[]{ IMGUI_JP("近め"), IMGUI_JP("標準"), IMGUI_JP("遠め"), IMGUI_JP("届かない"), IMGUI_JP("横ずれ") };
	changed |= ImGui::Combo(IMGUI_JP("間合い"), &m_Case, cases, IM_ARRAYSIZE(cases));
	if (ImGui::CollapsingHeader(IMGUI_JP("補正設定")))
	{
		changed |= ImGui::SliderFloat(IMGUI_JP("補正開始"), &m_Settings.Start, 0.0f, m_Settings.Contact - STEP, "%.3f");
		changed |= ImGui::SliderFloat(IMGUI_JP("接触予定時刻"), &m_Settings.Contact, m_Settings.Start + STEP, m_Settings.Release - STEP, "%.3f");
		changed |= ImGui::SliderFloat(IMGUI_JP("補正解除"), &m_Settings.Release, m_Settings.Contact + STEP, DURATION - STEP, "%.3f");
		changed |= ImGui::SliderFloat(IMGUI_JP("プレイヤー刀身上の受け位置"), &m_Settings.PlayerBladePoint, 0.10f, 0.90f);
		changed |= ImGui::SliderFloat(IMGUI_JP("ボス刀身上の予定位置"), &m_Settings.BossBladePoint, 0.10f, 0.90f);
		changed |= ImGui::SliderFloat(IMGUI_JP("手首ピッチ"), &m_Settings.WristPitch, -45.0f, 45.0f);
		changed |= ImGui::SliderFloat(IMGUI_JP("手首ヨー"), &m_Settings.WristYaw, -45.0f, 45.0f);
		changed |= ImGui::SliderFloat(IMGUI_JP("刃の軸回り"), &m_Settings.BladeRoll, -90.0f, 90.0f);
		changed |= ImGui::SliderFloat(IMGUI_JP("手首補正距離の上限"), &m_Settings.MaxWristTravel, 0.0f, 0.85f);
		const char* directions[]{ IMGUI_JP("横へ A"), IMGUI_JP("横へ B") };
		changed |= ImGui::Combo(IMGUI_JP("刀を逸らす方向"), &m_Settings.DeflectDirection, directions, IM_ARRAYSIZE(directions));
		changed |= ImGui::SliderFloat(IMGUI_JP("刀を逸らす角度"), &m_Settings.DeflectAngle, 0.0f, 45.0f);
		changed |= ImGui::SliderFloat(IMGUI_JP("刀を逸らす時間"), &m_Settings.DeflectTime, STEP * 2.0f, 0.40f);
	}
	ImGui::EndDisabled();
	if (changed) { m_IsContactDirty = true; }
	ImGui::End();
}

void ParryContactPreview::DrawReadout() const
{
	if (!ImGui::Begin(IMGUI_JP("刀の接触プレビュー"))) { ImGui::End(); return; }
	ImGui::Text(IMGUI_JP("ボス %.3f 秒  プレイヤー %.3f 秒"), m_Frame.BossClipTime, PLAYER_OFFSET + m_Time);
	ImGui::Text(IMGUI_JP("刃間距離 %.4f / %.4f  手首誤差 %.4f"), m_Frame.OriginalGap, m_Frame.SolvedGap, m_Frame.WristError);
	ImGui::TextUnformatted(m_Contact.Contact ? IMGUI_JP("予定時刻で接触") : IMGUI_JP("予定時刻で未接触"));
	ImGui::TextUnformatted(IMGUI_JP("橙 ボス刀身 / 灰 補正前 / 水色 補正後"));
	ImGui::TextUnformatted(IMGUI_JP("黄 予定点 / 緑 実測接点 / 紫 手首目標 / 桃 手首実位置"));
	ImGui::End();
}

void ParryContactPreview::RefreshContact()
{
	// 設定を変えるたび同じ予定時刻を評価し、再生順に依存しない接点を得る.
	const float requested_time{ m_Time };
	m_IsEvaluatingAnchor = true;
	Evaluate(m_Settings.Contact);
	m_Time = requested_time;
	m_Contact = m_Frame;
	m_IsEvaluatingAnchor = false;
	m_IsContactDirty = false;
}

void ParryContactPreview::Evaluate(float Time)
{
	if (std::abs(Time - m_Settings.Contact) < EPSILON) { Time = m_Settings.Contact; }
	m_Time = Time;
	m_Frame = {};
	const XMFLOAT3& position{ BOSS_POSITIONS[m_Case] };
	m_BossWorld = DirectX::XMMatrixScaling(BOSS_SCALE, BOSS_SCALE, BOSS_SCALE) *
		DirectX::XMMatrixTranslation(position.x, position.y, position.z);
	m_upBoss->SetWorldMatrix(m_BossWorld);

	// ゲームの刀身トレースと同じボーン・端点・未補間サンプルで予定点を取る.
	XMFLOAT3 start{}, end{};
	if (!m_upBoss->TrySampleUnblendedBoneSegment(BOSS_CLIP, BOSS_HAND, BOSS_OFFSET + Time,
		Character::BOSS_SWORD_START, Character::BOSS_SWORD_END, start, end))
	{
		throw std::runtime_error("Cannot sample boss attack blade.");
	}
	const auto world_start{ XMVector3TransformCoord(XMLoadFloat3(&start), m_BossWorld) };
	const auto world_end{ XMVector3TransformCoord(XMLoadFloat3(&end), m_BossWorld) };
	m_Frame.BossOriginal = { Store(world_start), Store(world_end) };
	m_Frame.Boss = m_Frame.BossOriginal;
	m_Frame.Plan = m_IsEvaluatingAnchor ? Store(XMVectorLerp(world_start, world_end, m_Settings.BossBladePoint)) : m_Contact.Plan;

	const float in{ (Time - m_Settings.Start) / (m_Settings.Contact - m_Settings.Start) };
	const float out{ (m_Settings.Release - Time) / (m_Settings.Release - m_Settings.Contact) };
	const bool can_correct{ m_IsCorrectionEnabled && (m_IsEvaluatingAnchor || m_Contact.Reachable) };
	m_Weight = can_correct ? Ease((std::min)(in, out)) : 0.0f;
	m_Frame.BossClipTime = BOSS_OFFSET + Time;
	const float since_contact{ Time - m_Settings.Contact };
	if (!m_IsEvaluatingAnchor && m_Contact.Contact && m_Settings.DeflectAngle > 0.0f && since_contact > 0.0f)
	{
		// 衝突直後の振り下ろしを緩め、逸れた刃を元の時間軸に戻す.
		const float hold{ m_Settings.DeflectTime * 0.40f };
		m_Frame.BossClipTime = BOSS_OFFSET + m_Settings.Contact + since_contact *
			Ease((since_contact - hold) / (m_Settings.DeflectTime - hold));
	}
	m_upBoss->SetCurrentFrame(m_Frame.BossClipTime * 30.0f);
	m_upBoss->Update();
	m_upPlayer->SetCurrentFrame((PLAYER_OFFSET + Time) * 30.0f);
	m_upPlayer->Update();

	XMFLOAT3 unused{};
	m_Frame.OriginalAxisGap = BladeGap(m_Frame.PlayerOriginal, m_Frame.BossOriginal, unused);
	m_Frame.SolvedAxisGap = BladeGap(m_Frame.PlayerSolved, m_Frame.Boss, unused);
	const auto boss_surface{ XMLoadFloat3(&m_Frame.BossSurface) };
	const auto player_surface{ XMLoadFloat3(&m_Frame.SolvedSurface) };
	XMFLOAT3 original_surface{}, unused_endpoint{};
	if (!m_upBoss->TrySampleUnblendedBoneSegment(BOSS_CLIP, BOSS_HAND, BOSS_OFFSET + Time,
		m_BossSurfacePoint, m_BossSurfacePoint, original_surface, unused_endpoint))
	{
		throw std::runtime_error("Cannot sample the original boss blade surface.");
	}
	m_Frame.OriginalGap = Length(XMLoadFloat3(&m_Frame.OriginalSurface) -
		XMVector3TransformCoord(XMLoadFloat3(&original_surface), m_BossWorld));
	m_Frame.SolvedGap = Length(player_surface - boss_surface);
	m_Frame.Actual = Store(XMVectorLerp(player_surface, boss_surface, 0.5f));
	m_Frame.Contact = m_IsCorrectionEnabled && m_Frame.Reachable && m_Frame.SolvedGap >= 0.0f &&
		m_Frame.SolvedGap <= CONTACT_TOLERANCE && std::abs(Time - m_Settings.Contact) < EPSILON;
	if (!m_IsEvaluatingAnchor && m_Contact.Contact && Time > m_Settings.Contact)
	{
		const auto pivot{ XMLoadFloat3(&m_Contact.Actual) };
		m_Frame.BossSeparation = Store(boss_surface - pivot);
	}
}


// 右手の刀で指定した点を受ける. 左腕のローカル姿勢には触れない.
void ParryContactPreview::CorrectPlayer(void* pContext, const XSkeleton::SkeletalData& Skeleton,
	std::vector<XMMATRIX>& Locals, std::vector<XMMATRIX>& Worlds)
{
	auto& self{ *static_cast<ParryContactPreview*>(pContext) };
	auto& frame{ self.m_Frame };
	const auto& settings{ self.m_Settings };
	const Pose pose{ Skeleton, Locals, Worlds };
	const Arm arm{ FindArm(pose, PLAYER_HAND) };
	if (!arm.IsValid()) { return; }
	using ActionTimelineSettings::PLAYER_RIGHT_START;
	using ActionTimelineSettings::PLAYER_RIGHT_END;
	const auto original{ Worlds[arm.Wrist] };
	const auto original_world{ original * self.m_PlayerWorld };
	frame.PlayerOriginal = ReadBlade<Blade>(original_world, PLAYER_RIGHT_START, PLAYER_RIGHT_END);
	frame.PlayerSolved = frame.PlayerOriginal;
	DirectX::XMStoreFloat4x4(&frame.PlayerHand, original_world);
	frame.ActualWrist = Store(original_world.r[3]);
	frame.ActualElbow = Store(XMVector3TransformCoord(Worlds[arm.Elbow].r[3], self.m_PlayerWorld));
	frame.TargetElbow = frame.ActualElbow;

	XMVECTOR scale{}, rotation{}, translation{};
	if (!DirectX::XMMatrixDecompose(&scale, &rotation, &translation, original)) { return; }
	const auto blade_axis{ XMLoadFloat3(&PLAYER_RIGHT_END) - XMLoadFloat3(&PLAYER_RIGHT_START) };
	const auto local_roll{ DirectX::XMMatrixRotationAxis(blade_axis, DirectX::XMConvertToRadians(settings.BladeRoll)) };
	const auto aim{ DirectX::XMMatrixRotationRollPitchYaw(DirectX::XMConvertToRadians(settings.WristPitch),
		DirectX::XMConvertToRadians(settings.WristYaw), 0.0f) };
	const auto aimed{ local_roll * DirectX::XMMatrixRotationQuaternion(rotation) * aim };
	const auto contact_rot{ DirectX::XMQuaternionRotationMatrix(aimed) };
	const auto scaled{ DirectX::XMMatrixScalingFromVector(scale) };
	if (self.m_IsEvaluatingAnchor)
	{
		const auto blade_world{ DirectX::XMVector3TransformNormal(blade_axis, scaled * aimed * self.m_PlayerWorld) };
		const auto boss_axis{ XMLoadFloat3(&frame.BossOriginal.End) - XMLoadFloat3(&frame.BossOriginal.Start) };
		auto normal{ DirectX::XMVector3Cross(blade_world, boss_axis) };
		if (Length(normal) < EPSILON) { normal = DirectX::XMVectorSet(1, 0, 0, 0); }
		if (DirectX::XMVectorGetX(normal) < 0.0f) { normal = -normal; }
		normal = DirectX::XMVector3Normalize(normal);
		self.m_ContactNormal = Store(normal);
		self.m_PlayerSurfacePoint = BladeSurfacePoint(self.m_PlayerHandSurface, PLAYER_RIGHT_START, PLAYER_RIGHT_END,
			settings.PlayerBladePoint, scaled * aimed * self.m_PlayerWorld, -normal);
		self.m_BossSurfacePoint = BladeSurfacePoint(self.m_BossHandSurface, Character::BOSS_SWORD_START, Character::BOSS_SWORD_END,
			settings.BossBladePoint, self.m_BossHandOriginal, normal);
		const auto boss_point{ XMVector3TransformCoord(XMLoadFloat3(&self.m_BossSurfacePoint), self.m_BossHandOriginal) };
		auto player_hand{ scaled * aimed * self.m_PlayerWorld };
		player_hand.r[3] = DirectX::XMVectorSetW(boss_point -
			DirectX::XMVector3TransformNormal(XMLoadFloat3(&self.m_PlayerSurfacePoint), player_hand), 1.0f);
		self.m_IsContactSurfaceValid = FindContactSurfacePair(self.m_PlayerHandSurface, self.m_BossHandSurface,
			player_hand, self.m_BossHandOriginal, normal, self.m_PlayerSurfacePoint, self.m_BossSurfacePoint);
		frame.BossSurface = Store(XMVector3TransformCoord(XMLoadFloat3(&self.m_BossSurfacePoint), self.m_BossHandOriginal));
		frame.Plan = frame.BossSurface;
	}
	const auto weapon_point{ XMLoadFloat3(&self.m_PlayerSurfacePoint) };
	frame.OriginalSurface = Store(XMVector3TransformCoord(weapon_point, original_world));
	frame.SolvedSurface = frame.OriginalSurface;
	const auto surfaced_plan{ XMLoadFloat3(&frame.Plan) + SURFACE_CLEARANCE * XMLoadFloat3(&self.m_ContactNormal) };
	const auto plan{ XMVector3TransformCoord(surfaced_plan, DirectX::XMMatrixInverse(nullptr, self.m_PlayerWorld)) };

	// 刀身上の点を基準に、元のスケールを保った手首の位置を逆算する.
	const auto full_hand{ scaled * aimed };
	const auto full_target{ plan - DirectX::XMVector3TransformNormal(weapon_point, full_hand) };
	frame.TargetWrist = Store(XMVector3TransformCoord(full_target, self.m_PlayerWorld));
	const float upper_length{ Length(Worlds[arm.Elbow].r[3] - Worlds[arm.Upper].r[3]) };
	const float lower_length{ Length(original.r[3] - Worlds[arm.Elbow].r[3]) };
	const float extension{ Length(full_target - Worlds[arm.Upper].r[3]) };
	const float travel_limit{ settings.MaxWristTravel / PLAYER_SCALE };
	const float travel{ Length(full_target - original.r[3]) };
	frame.Reachable = self.m_IsContactSurfaceValid && extension > std::abs(upper_length - lower_length) + EPSILON &&
		extension < upper_length + lower_length - EPSILON && travel <= travel_limit;
	frame.WristError = Length(full_target - original.r[3]) * PLAYER_SCALE;
	if (self.m_Weight <= 0.0f || (self.m_IsEvaluatingAnchor && !frame.Reachable)) { return; }

	const auto rotation_blend{ DirectX::XMQuaternionSlerp(rotation, contact_rot, self.m_Weight) };
	auto hand{ scaled * DirectX::XMMatrixRotationQuaternion(rotation_blend) };
	const float travel_fraction{ travel > EPSILON ? (std::min)(1.0f, travel_limit / travel) : 1.0f };
	const auto target_position{ XMVectorLerp(original.r[3], full_target, travel_fraction * self.m_Weight) };
	hand.r[3] = DirectX::XMVectorSetW(target_position, 1.0f);
	const int other_hand{ Skeleton.FindBoneIndex(OTHER_HAND) };
	const auto other_before{ other_hand >= 0 ? Worlds[other_hand] : DirectX::XMMatrixIdentity() };
	const SolveResult result{ SolveArm(pose, arm, hand) };
	if (other_hand >= 0) {
		const auto before{ ReadBlade<Blade>(other_before, ActionTimelineSettings::PLAYER_LEFT_START, ActionTimelineSettings::PLAYER_LEFT_END) };
		const auto after{ ReadBlade<Blade>(Worlds[other_hand], ActionTimelineSettings::PLAYER_LEFT_START, ActionTimelineSettings::PLAYER_LEFT_END) };
		frame.OtherSwordMotion = (std::max)(Length(XMLoadFloat3(&before.Start) - XMLoadFloat3(&after.Start)),
			Length(XMLoadFloat3(&before.End) - XMLoadFloat3(&after.End))) * PLAYER_SCALE;
	}
	const auto solved_world{ Worlds[arm.Wrist] * self.m_PlayerWorld };
	frame.PlayerSolved = ReadBlade<Blade>(solved_world, PLAYER_RIGHT_START, PLAYER_RIGHT_END);
	DirectX::XMStoreFloat4x4(&frame.PlayerHand, solved_world);
	frame.SolvedSurface = Store(XMVector3TransformCoord(weapon_point, solved_world));
	frame.ActualWrist = Store(solved_world.r[3]);
	frame.ActualElbow = Store(XMVector3TransformCoord(Worlds[arm.Elbow].r[3], self.m_PlayerWorld));
	frame.TargetElbow = Store(XMVector3TransformCoord(XMLoadFloat3(&result.Elbow), self.m_PlayerWorld));
	frame.WristError = Length(full_target - Worlds[arm.Wrist].r[3]) * PLAYER_SCALE;
	frame.ArmLengthError = result.LengthError * PLAYER_SCALE;
	frame.JointDegrees = result.JointDegrees;
	if (self.m_Weight >= 1.0f - EPSILON) { frame.Reachable = frame.Reachable && result.Reached; }
}

// 実測接点を中心に刃を横へ逸らす. 柄を動かすのは右手の骨格だけ.
void ParryContactPreview::CorrectBoss(void* pContext, const XSkeleton::SkeletalData& Skeleton,
	std::vector<XMMATRIX>& Locals, std::vector<XMMATRIX>& Worlds) noexcept
{
	auto& self{ *static_cast<ParryContactPreview*>(pContext) };
	const Pose pose{ Skeleton, Locals, Worlds };
	const Arm arm{ FindArm(pose, BOSS_HAND) };
	if (!arm.IsValid()) { return; }
	const auto& settings{ self.m_Settings };
	const float elapsed{ self.m_Time - settings.Contact };
	self.m_BossHandOriginal = Worlds[arm.Wrist] * self.m_BossWorld;
	if (!self.m_IsEvaluatingAnchor && self.m_IsCorrectionEnabled && self.m_Contact.Contact &&
		elapsed > 0.0f && elapsed < settings.DeflectTime)
	{
		const float peak_time{ settings.DeflectTime * 0.24f };
		const float fade_start{ settings.DeflectTime * 0.48f };
		const float weight{ Ease((std::min)(elapsed / peak_time,
			(settings.DeflectTime - elapsed) / (settings.DeflectTime - fade_start))) };
		const float sign{ settings.DeflectDirection == 0 ? -1.0f : 1.0f };
		const float angle{ DirectX::XMConvertToRadians(settings.DeflectAngle * weight * sign) };
		const auto pivot{ XMLoadFloat3(&self.m_Contact.Actual) };
		const auto orbit{ DirectX::XMMatrixTranslationFromVector(-pivot) * DirectX::XMMatrixRotationY(angle) *
			DirectX::XMMatrixTranslationFromVector(pivot) *
			DirectX::XMMatrixTranslationFromVector(XMLoadFloat3(&self.m_ContactNormal) *
				(sign * 0.60f * weight * (settings.DeflectAngle / 26.0f))) };
		const auto target{ Worlds[arm.Wrist] * self.m_BossWorld * orbit *
			DirectX::XMMatrixInverse(nullptr, self.m_BossWorld) };
		SolveArm(pose, arm, target);
	}
	const auto final_hand{ Worlds[arm.Wrist] * self.m_BossWorld };
	DirectX::XMStoreFloat4x4(&self.m_Frame.BossHand, final_hand);
	self.m_Frame.Boss = ReadBlade<Blade>(final_hand,
		Character::BOSS_SWORD_START, Character::BOSS_SWORD_END);
	self.m_Frame.BossSurface = Store(XMVector3TransformCoord(XMLoadFloat3(&self.m_BossSurfacePoint),
		final_hand));
}

void ParryContactPreview::Draw(DirectX12& Device)
{
	if (m_IsFinished) { return; }
	m_upPlayer->Draw();
	m_upBoss->Draw();
	if (auto* p_lines = ServiceLocator::Get<DebugColliderRenderer>())
	{
		const auto blade = [&](const Blade& Value, const XMFLOAT3& Color) {
			p_lines->RegisterLine(Value.Start, Value.End, Color);
		};
		const auto cross = [&](const XMFLOAT3& Position, const XMFLOAT3& Color, float Size) {
			p_lines->RegisterLine({ Position.x - Size, Position.y, Position.z }, { Position.x + Size, Position.y, Position.z }, Color);
			p_lines->RegisterLine({ Position.x, Position.y - Size, Position.z }, { Position.x, Position.y + Size, Position.z }, Color);
			p_lines->RegisterLine({ Position.x, Position.y, Position.z - Size }, { Position.x, Position.y, Position.z + Size }, Color);
		};
		blade(m_Frame.Boss, { 1.0f, 0.42f, 0.06f });
		if (m_IsCorrectionEnabled) { blade(m_Frame.PlayerSolved, { 0.10f, 0.95f, 1.0f }); }
		if (!m_IsCorrectionEnabled || m_Frame.WristError > 0.0001f || m_Frame.JointDegrees[0] > 0.1f)
		{
			blade(m_Frame.PlayerOriginal, { 0.75f, 0.75f, 0.75f });
		}
		cross(m_Frame.Plan, { 1.0f, 0.86f, 0.04f }, 0.07f);
		cross(m_Frame.TargetWrist, { 0.65f, 0.18f, 1.0f }, 0.06f);
		cross(m_Frame.ActualWrist, { 1.0f, 0.25f, 0.72f }, 0.06f);
		if (m_Contact.Contact && m_Time >= m_Settings.Contact && m_Time <= m_Settings.Contact + 0.15f)
		{
			cross(m_Contact.Actual, { 0.12f, 1.0f, 0.18f }, 0.14f);
		}
		Device.RestoreMainRenderTargets();
		p_lines->Draw();
	}
	m_IsRendered = true;
}

void ParryContactPreview::CaptureNextPose()
{
	const int previous_case{ m_Case };
	const bool previous_enabled{ m_IsCorrectionEnabled };
	if (m_CaptureIndex < COMPARISON_FRAMES)
	{
		m_Case = m_CaptureIndex / 6;
		m_IsCorrectionEnabled = m_CaptureIndex % 6 >= 3;
		m_Time = m_Settings.Contact + (m_CaptureIndex % 3 - 1) * STEP;
	}
	else if (m_CaptureIndex < COMPARISON_FRAMES + MOVIE_FRAMES)
	{
		m_Case = 1;
		m_IsCorrectionEnabled = true;
		m_Time = (m_CaptureIndex - COMPARISON_FRAMES) * STEP;
	}
	else
	{
		m_Case = 1;
		m_IsCorrectionEnabled = true;
		constexpr std::array<int, REPEAT_FRAMES> REVERSE_OFFSETS{ 1, -1, 0 };
		m_Time = m_Settings.Contact + REVERSE_OFFSETS[m_CaptureIndex - COMPARISON_FRAMES - MOVIE_FRAMES] * STEP;
	}
	m_IsContactDirty = m_IsContactDirty || previous_case != m_Case || previous_enabled != m_IsCorrectionEnabled;
}

void ParryContactPreview::CapturePrevious(DirectX12& Device)
{
	if (!m_IsRendered || m_IsFinished) { return; }
	m_IsRendered = false;
	if (m_WarmupFrames > 0) { --m_WarmupFrames; return; }

	// 前回描画したバッファだけを読み戻す. 撮影指定があるときに限って同期する.
	Device.WaitForGPU();
	D3D12_COMMAND_QUEUE_DESC desc{};
	desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
	MyComPtr<ID3D12CommandQueue> queue{};
	if (FAILED(Device.GetDevice()->CreateCommandQueue(&desc, IID_PPV_ARGS(queue.ReleaseAndGetAddressOf()))))
	{
		throw std::runtime_error("Cannot create the parry preview capture queue.");
	}
	DirectX::ScratchImage image{};
	if (FAILED(DirectX::CaptureTexture(queue.Get(), Device.GetBackBuffer(Device.GetFrameIndex()), false, image,
		D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_PRESENT)) || image.GetImageCount() != 1)
	{
		throw std::runtime_error("Cannot capture the parry preview back buffer.");
	}
	std::ostringstream name;
	name << "frame_" << std::setfill('0') << std::setw(4) << m_CaptureIndex << ".png";
	const auto path{ m_CapturePath / name.str() };
	if (FAILED(DirectX::SaveToWICFile(*image.GetImages(), DirectX::WIC_FLAGS_NONE,
		DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG), path.c_str())))
	{
		throw std::runtime_error("Cannot save the parry preview image.");
	}
	std::ofstream csv{ m_CapturePath / "frames.csv", std::ios::app };
	WriteFrame(csv);
	csv.close();
	if (!csv) { throw std::runtime_error("Cannot save the parry preview frame log."); }
	++m_CaptureIndex;
	if (m_CaptureIndex == CAPTURE_COUNT)
	{
		m_IsFinished = true;
		PostQuitMessage(0);
		return;
	}
	CaptureNextPose();
}

void ParryContactPreview::WriteHeader() const
{
	std::ofstream csv{ m_CapturePath / "frames.csv" };
	csv << "frame,case,enabled,time,boss_clip,player_clip,reachable,frame_contact,anchor_contact,original_gap,solved_gap,wrist_error,arm_length_error,shoulder_deg,elbow_deg,wrist_deg,original_axis_gap,solved_axis_gap,other_sword_movement";
	const char* vectors[]{ "plan", "closest", "anchor", "wrist_goal", "wrist_actual", "elbow_goal", "elbow_actual",
		"boss_departure", "boss_root", "boss_tip", "boss_original_root", "boss_original_tip",
		"player_original_root", "player_original_tip", "player_root", "player_tip" };
	for (const auto* name : vectors) { csv << ',' << name << "_x," << name << "_y," << name << "_z"; }
	csv << ",boss_clip_original";
	for (const auto* name : { "player_hand", "boss_hand" }) {
		for (int row{}; row < 4; ++row) { for (int col{}; col < 4; ++col) { csv << ',' << name << row << col; } }
	}
	csv << '\n';
	if (!csv) { throw std::runtime_error("Cannot start the parry preview frame log."); }
}

void ParryContactPreview::WriteFrame(std::ostream& Output) const
{
	const auto& f{ m_Frame };
	Output << std::setprecision(9) << m_CaptureIndex << ',' << CASE_NAMES[m_Case] << ',' << m_IsCorrectionEnabled
		<< ',' << m_Time << ',' << f.BossClipTime << ',' << PLAYER_OFFSET + m_Time << ',' << f.Reachable
		<< ',' << f.Contact << ',' << m_Contact.Contact << ',' << f.OriginalGap << ',' << f.SolvedGap << ',' << f.WristError
		<< ',' << f.ArmLengthError << ',' << f.JointDegrees[0] << ',' << f.JointDegrees[1] << ',' << f.JointDegrees[2]
		<< ',' << f.OriginalAxisGap << ',' << f.SolvedAxisGap << ',' << f.OtherSwordMotion;
	const XMFLOAT3 values[]{ f.Plan, f.Actual, m_Contact.Contact ? m_Contact.Actual : XMFLOAT3{}, f.TargetWrist, f.ActualWrist,
		f.TargetElbow, f.ActualElbow, f.BossSeparation, f.Boss.Start, f.Boss.End, f.BossOriginal.Start, f.BossOriginal.End,
		f.PlayerOriginal.Start, f.PlayerOriginal.End, f.PlayerSolved.Start, f.PlayerSolved.End };
	for (const auto& value : values) { Output << ',' << value.x << ',' << value.y << ',' << value.z; }
	Output << ',' << BOSS_OFFSET + m_Time;
	for (const auto* p_hand : { &f.PlayerHand, &f.BossHand }) {
		for (const auto& row : p_hand->m) { for (float value : row) { Output << ',' << value; } }
	}
	Output << '\n';
}
#endif
