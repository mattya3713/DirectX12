#include "MmdlActor.h"

#include <algorithm>
#include <cmath>
#include <cfloat>

#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MmdlRenderer.h"
#include "10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/30_Asset/RuntimeFormat/RuntimeFormatIO.h"
#include "00_Game/00_GameLoop/Time/Time.h"
#include "99_Utility/Asset/AssetManager.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "..\\..\\..\\Data\\Library\\DirectXTex\\Common\\d3dx12.h"
#if _DEBUG
#include "10_Ggraphic/20_Render/Debug/DebugColliderRenderer.h"
#endif

namespace {

	// 指定時刻の前後のキーを探し、区間内を線形補間する(範囲外は端のキーを使う).
	DirectX::XMVECTOR InterpolateVector3Keys(
		const std::vector<XSkeleton::TimedKey<DirectX::XMFLOAT3>>& Keys, float Time, DirectX::XMVECTOR DefaultValue)
	{
		if (Keys.empty()) { return DefaultValue; }
		if (Time <= static_cast<float>(Keys.front().Time)) { return DirectX::XMLoadFloat3(&Keys.front().Value); }
		if (Time >= static_cast<float>(Keys.back().Time))  { return DirectX::XMLoadFloat3(&Keys.back().Value); }

		for (size_t i = 0; i + 1 < Keys.size(); ++i)
		{
			const float t0 = static_cast<float>(Keys[i].Time);
			const float t1 = static_cast<float>(Keys[i + 1].Time);
			if (Time < t0 || Time > t1) { continue; }

			const float t = (t1 > t0) ? (Time - t0) / (t1 - t0) : 0.0f;
			return DirectX::XMVectorLerp(DirectX::XMLoadFloat3(&Keys[i].Value), DirectX::XMLoadFloat3(&Keys[i + 1].Value), t);
		}
		return DefaultValue;
	}

	// 指定時刻の前後のキーを探し、区間内をSlerpする(範囲外は端のキーを使う).
	DirectX::XMVECTOR InterpolateQuaternionKeys(
		const std::vector<XSkeleton::TimedKey<DirectX::XMFLOAT4>>& Keys, float Time, DirectX::XMVECTOR DefaultValue)
	{
		if (Keys.empty()) { return DefaultValue; }
		if (Time <= static_cast<float>(Keys.front().Time)) { return DirectX::XMLoadFloat4(&Keys.front().Value); }
		if (Time >= static_cast<float>(Keys.back().Time))  { return DirectX::XMLoadFloat4(&Keys.back().Value); }

		for (size_t i = 0; i + 1 < Keys.size(); ++i)
		{
			const float t0 = static_cast<float>(Keys[i].Time);
			const float t1 = static_cast<float>(Keys[i + 1].Time);
			if (Time < t0 || Time > t1) { continue; }

			const float t = (t1 > t0) ? (Time - t0) / (t1 - t0) : 0.0f;
			return DirectX::XMQuaternionSlerp(DirectX::XMLoadFloat4(&Keys[i].Value), DirectX::XMLoadFloat4(&Keys[i + 1].Value), t);
		}
		return DefaultValue;
	}

} // namespace

namespace {
	void RebuildLegWorlds(const XSkeleton::SkeletalData& Skeleton,
		const std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds, int Start)
	{
		for (size_t i = static_cast<size_t>(Start); i < Worlds.size(); ++i)
		{
			const int parent = Skeleton.Bones[i].ParentIndex;
			Worlds[i] = parent >= 0 ? DirectX::XMMatrixMultiply(Locals[i], Worlds[parent]) : Locals[i];
		}
	}

	void RotateLegJoint(const XSkeleton::SkeletalData& Skeleton, std::vector<DirectX::XMMATRIX>& Locals,
		std::vector<DirectX::XMMATRIX>& Worlds, int Joint, DirectX::XMVECTOR From, DirectX::XMVECTOR To)
	{
		const float from_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(From));
		const float to_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(To));
		if (from_length < 0.0001f || to_length < 0.0001f) { return; }
		From = DirectX::XMVectorScale(From, 1.0f / from_length);
		To = DirectX::XMVectorScale(To, 1.0f / to_length);
		const float dot = std::clamp(DirectX::XMVectorGetX(DirectX::XMVector3Dot(From, To)), -1.0f, 1.0f);
		DirectX::XMVECTOR axis = DirectX::XMVector3Cross(From, To);
		const float axis_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(axis));
		if (axis_length < 0.0001f) { return; }
		axis = DirectX::XMVectorScale(axis, 1.0f / axis_length);
		const DirectX::XMVECTOR position = Worlds[Joint].r[3];
		DirectX::XMMATRIX rotated = DirectX::XMMatrixMultiply(Worlds[Joint], DirectX::XMMatrixRotationAxis(axis, std::acos(dot)));
		rotated.r[3] = position;
		const int parent = Skeleton.Bones[Joint].ParentIndex;
		Locals[Joint] = parent >= 0
			? DirectX::XMMatrixMultiply(rotated, DirectX::XMMatrixInverse(nullptr, Worlds[parent])) : rotated;
		RebuildLegWorlds(Skeleton, Locals, Worlds, Joint);
	}

	void SolveLeg(const XSkeleton::SkeletalData& Skeleton, std::vector<DirectX::XMMATRIX>& Locals,
		std::vector<DirectX::XMMATRIX>& Worlds, int Upper, int Lower, int Ankle, DirectX::XMVECTOR Target)
	{
		const DirectX::XMVECTOR hip = Worlds[Upper].r[3];
		const DirectX::XMVECTOR knee = Worlds[Lower].r[3];
		const DirectX::XMVECTOR foot = Worlds[Ankle].r[3];
		const float upper_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(knee, hip)));
		const float lower_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(DirectX::XMVectorSubtract(foot, knee)));
		if (upper_length < 0.0001f || lower_length < 0.0001f) { return; }
		const DirectX::XMVECTOR offset = DirectX::XMVectorSubtract(Target, hip);
		const float raw_distance = DirectX::XMVectorGetX(DirectX::XMVector3Length(offset));
		if (raw_distance < 0.0001f) { return; }
		const DirectX::XMVECTOR direction = DirectX::XMVectorScale(offset, 1.0f / raw_distance);
		const float distance = std::clamp(raw_distance,
			std::fabs(upper_length - lower_length) + 0.001f, upper_length + lower_length - 0.001f);
		const DirectX::XMVECTOR reachable = DirectX::XMVectorAdd(hip, DirectX::XMVectorScale(direction, distance));
		DirectX::XMVECTOR pole = DirectX::XMVectorSubtract(knee, hip);
		pole = DirectX::XMVectorSubtract(pole, DirectX::XMVectorScale(direction,
			DirectX::XMVectorGetX(DirectX::XMVector3Dot(pole, direction))));
		if (DirectX::XMVectorGetX(DirectX::XMVector3Length(pole)) < 0.0001f)
		{
			pole = DirectX::XMVector3Cross(direction, DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
			if (DirectX::XMVectorGetX(DirectX::XMVector3Length(pole)) < 0.0001f)
			{
				pole = DirectX::XMVector3Cross(direction, DirectX::XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f));
			}
		}
		pole = DirectX::XMVector3Normalize(pole);
		const float along = (upper_length * upper_length - lower_length * lower_length + distance * distance) / (2.0f * distance);
		const float bend = std::sqrt(std::max(0.0f, upper_length * upper_length - along * along));
		const DirectX::XMVECTOR desired_knee = DirectX::XMVectorAdd(
			DirectX::XMVectorAdd(hip, DirectX::XMVectorScale(direction, along)), DirectX::XMVectorScale(pole, bend));
		const DirectX::XMMATRIX original_ankle = Worlds[Ankle];
		RotateLegJoint(Skeleton, Locals, Worlds, Upper,
			DirectX::XMVectorSubtract(knee, hip), DirectX::XMVectorSubtract(desired_knee, hip));
		RotateLegJoint(Skeleton, Locals, Worlds, Lower,
			DirectX::XMVectorSubtract(Worlds[Ankle].r[3], Worlds[Lower].r[3]),
			DirectX::XMVectorSubtract(reachable, Worlds[Lower].r[3]));
		DirectX::XMMATRIX corrected_ankle = original_ankle;
		corrected_ankle.r[3] = Worlds[Ankle].r[3];
		Locals[Ankle] = DirectX::XMMatrixMultiply(corrected_ankle, DirectX::XMMatrixInverse(nullptr, Worlds[Lower]));
		RebuildLegWorlds(Skeleton, Locals, Worlds, Ankle);
	}

	// MmdlResourceのプロセス共通キャッシュ(同じmsknパスの二重ロード防止用).
	AssetManager<MmdlResource>& GetResourceCache() noexcept
	{
		static AssetManager<MmdlResource> s_Cache;
		return s_Cache;
	}

	// キャッシュにあれば再利用し、無ければ空リソースを新規生成する(ロード自体は呼び出し側).
	std::shared_ptr<MmdlResource> AcquireResource(const std::filesystem::path& FilePath)
	{
		if (std::shared_ptr<MmdlResource> cached = GetResourceCache().Find(FilePath))
		{
			if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
				p_debug_log->LogInfo("MmdlResource reusing cache: " + FilePath.generic_string());
			}
			return cached;
		}

		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogInfo("MmdlResource loaded: " + FilePath.generic_string());
		}
		return std::make_shared<MmdlResource>(FilePath);
	}

}

MmdlActor::MmdlActor(const char* FilePath, MmdlRenderer& Renderer)
	: MmdlActor(std::filesystem::path{ FilePath }, Renderer)
{
}

MmdlActor::MmdlActor(const std::filesystem::path& FilePath, MmdlRenderer& Renderer)
	: m_Renderer { Renderer }
	, m_Dx12     { Renderer.m_pDx12 }
	, m_spResource { AcquireResource(FilePath) }
{
	if (!m_spResource->HasCpuData())
	{
		m_spResource->LoadFromFiles();

		// ロードが完了したリソースをキャッシュへ登録する(参照切れで自然解放される).
		GetResourceCache().Register(FilePath, m_spResource);
	}
	CreateResources();
}

MmdlActor::MmdlActor(std::shared_ptr<MmdlResource> Resource, MmdlRenderer& Renderer)
	: m_Renderer { Renderer }
	, m_Dx12     { Renderer.m_pDx12 }
	, m_spResource { std::move(Resource) }
{
	if (!m_spResource) { throw std::invalid_argument("MmdlResourceがnullです"); }
	if (m_spResource->HasCpuData())
	{
		m_ModelData = m_spResource->GetModelData();
		m_Skeleton = m_spResource->GetSkeleton();
		m_LocalHeight = m_spResource->GetLocalHeight();
		m_SkinSubmeshRoles = m_spResource->GetSubmeshRoles();
		m_FrontCompositeOpacity = m_spResource->GetFrontCompositeOpacity();
		m_FrontCompositeMaxDistance = m_spResource->GetFrontCompositeMaxDistance();
	}
	else
	{
		m_spResource->LoadFromFiles();
	}
	CreateResources();
}


MmdlActor::~MmdlActor()
{
	for (UINT i = 0; i < kFrameBufferCount; ++i)
	{
		if (m_pMappedTransformCB[i] && m_pTransformConstantBuffer[i]) {
			m_pTransformConstantBuffer[i]->Unmap(0, nullptr);
			m_pMappedTransformCB[i] = nullptr;
		}
		if (m_pMappedBoneTransforms[i] && m_pBoneTransformBuffer[i]) {
			m_pBoneTransformBuffer[i]->Unmap(0, nullptr);
			m_pMappedBoneTransforms[i] = nullptr;
		}
	}
}

void MmdlActor::SetWorldMatrix(const DirectX::XMMATRIX& World) noexcept
{
	m_WorldMatrix = World;
	const UINT slot = m_Dx12.GetCurrentBackBufferIndex() % kFrameBufferCount;
	if (m_pMappedTransformCB[slot]) { m_pMappedTransformCB[slot]->World = World; }
}

void MmdlActor::SetFootIKEnabled(bool Enabled) noexcept
{
	if (m_FootIKEnabled == Enabled) { return; }
	m_FootIKEnabled = Enabled;
	for (FootIKState& foot : m_FootIK)
	{
		foot.Locked = false;
		foot.HasPrevious = false;
		foot.Weight = 0.0f;
	}
}

#if _DEBUG
void MmdlActor::DrawFootIKDebug() const
{
	if (!m_FootIKEnabled) { return; }
	DebugColliderRenderer* p_renderer = ServiceLocator::Get<DebugColliderRenderer>();
	if (!p_renderer) { return; }
	for (const FootIKState& foot : m_FootIK)
	{
		if (!foot.HasPrevious) { continue; }
		const DirectX::XMFLOAT3 color = foot.Locked ? DirectX::XMFLOAT3{ 0.1f, 1.0f, 0.9f }
			: DirectX::XMFLOAT3{ 1.0f, 0.7f, 0.1f };
		p_renderer->RegisterCapsule(foot.AnimatedToe, foot.AnimatedToe, 0.04f, color);
		if (!foot.Locked && foot.Weight <= 0.0f) { continue; }
		p_renderer->RegisterCapsule(foot.Anchor, foot.Anchor, 0.06f, color);
		p_renderer->RegisterLine(foot.AnimatedToe, foot.Anchor, color);
		p_renderer->RegisterLine(foot.Anchor, foot.CorrectedToe, { 1.0f, 0.2f, 0.2f });
	}
}
#endif

void MmdlActor::ApplyFootIK(std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds)
{
	if (!m_FootIKEnabled) { return; }
	if (!m_FootIKInitialized)
	{
		m_FootIK[0].Upper = m_Skeleton.FindBoneIndex("player_UpperLeg_L");
		m_FootIK[0].Lower = m_Skeleton.FindBoneIndex("player_Foreleg_L");
		m_FootIK[0].Ankle = m_Skeleton.FindBoneIndex("player_Foot_L");
		m_FootIK[0].Toe = m_Skeleton.FindBoneIndex("player_Toe_L");
		m_FootIK[1].Upper = m_Skeleton.FindBoneIndex("player_UpperLeg_R");
		m_FootIK[1].Lower = m_Skeleton.FindBoneIndex("player_Foreleg_R");
		m_FootIK[1].Ankle = m_Skeleton.FindBoneIndex("player_Foot_R");
		m_FootIK[1].Toe = m_Skeleton.FindBoneIndex("player_Toe_R");
		m_FootIKInitialized = true;
	}
	for (const FootIKState& foot : m_FootIK)
	{
		if (foot.Upper < 0 || foot.Lower < 0 || foot.Ankle < 0 || foot.Toe < 0 ||
			m_Skeleton.Bones[foot.Lower].ParentIndex != foot.Upper ||
			m_Skeleton.Bones[foot.Ankle].ParentIndex != foot.Lower ||
			m_Skeleton.Bones[foot.Toe].ParentIndex != foot.Ankle) { return; }
	}
	DirectX::XMVECTOR animated_toes[2];
	for (int i = 0; i < 2; ++i)
	{
		animated_toes[i] = DirectX::XMVector3TransformCoord(Worlds[m_FootIK[i].Toe].r[3], m_WorldMatrix);
		DirectX::XMStoreFloat3(&m_FootIK[i].AnimatedToe, animated_toes[i]);
	}
	const float lower_y = std::min(DirectX::XMVectorGetY(animated_toes[0]), DirectX::XMVectorGetY(animated_toes[1]));
	const float scale_y = DirectX::XMVectorGetX(DirectX::XMVector3Length(m_WorldMatrix.r[1]));
	const float contact_height = std::max(0.025f, m_LocalHeight * scale_y * 0.04f);
	const float max_lock_distance = std::max(0.15f, m_LocalHeight * scale_y * 0.5f);
	const float dt = std::clamp(GameTime::GetDeltaTime(), 0.0f, 0.1f);
	const DirectX::XMMATRIX inverse_world = DirectX::XMMatrixInverse(nullptr, m_WorldMatrix);
	for (int i = 0; i < 2; ++i)
	{
		FootIKState& foot = m_FootIK[i];
		const float toe_y = DirectX::XMVectorGetY(animated_toes[i]);
		const float vertical_speed = foot.HasPrevious && dt > 0.0001f ? (toe_y - foot.PreviousToeY) / dt : 0.0f;
		const float anchor_distance = DirectX::XMVectorGetX(DirectX::XMVector3Length(
			DirectX::XMVectorSubtract(animated_toes[i], DirectX::XMLoadFloat3(&foot.Anchor))));
		if (foot.Locked && (toe_y > lower_y + contact_height * 1.6f || anchor_distance > max_lock_distance))
		{
			foot.Locked = false;
		}
		if (!foot.Locked && foot.HasPrevious && toe_y <= lower_y + contact_height && vertical_speed < 0.35f)
		{
			foot.Locked = true;
			foot.Anchor = foot.AnimatedToe;
		}
		foot.PreviousToeY = toe_y;
		foot.HasPrevious = true;
		foot.Weight = std::clamp(foot.Weight + (foot.Locked ? 14.0f : -12.0f) * dt, 0.0f, 1.0f);
		if (foot.Weight <= 0.0f) { continue; }
		const DirectX::XMVECTOR anchor_local = DirectX::XMVector3TransformCoord(
			DirectX::XMLoadFloat3(&foot.Anchor), inverse_world);
		const DirectX::XMVECTOR toe_offset = DirectX::XMVectorSubtract(Worlds[foot.Toe].r[3], Worlds[foot.Ankle].r[3]);
		const DirectX::XMVECTOR target = DirectX::XMVectorSubtract(anchor_local, toe_offset);
		const DirectX::XMVECTOR blended_target = DirectX::XMVectorLerp(Worlds[foot.Ankle].r[3], target, foot.Weight);
		SolveLeg(m_Skeleton, Locals, Worlds, foot.Upper, foot.Lower, foot.Ankle, blended_target);
		DirectX::XMStoreFloat3(&foot.CorrectedToe,
			DirectX::XMVector3TransformCoord(Worlds[foot.Toe].r[3], m_WorldMatrix));
	}
}

void MmdlActor::PlayAnimation(const std::string& ClipName)
{
	for (size_t i = 0; i < m_Skeleton.Clips.size(); ++i)
	{
		if (m_Skeleton.Clips[i].Name == ClipName)
		{
			// クロスフェード: 切替直前の各ボーンのローカル変換をブレンド源として保持する
			// (前フレームの計算結果を使うため、呼び出し側APIは一切変更不要).
			if (m_LastLocalTransforms.size() == m_Skeleton.Bones.size())
			{
				m_BlendSourceLocals = m_LastLocalTransforms;
				m_IsBlending   = true;
				m_BlendElapsed = 0.0f;
			}

			m_CurrentClipIndex = static_cast<int>(i);
			m_CurrentTime = 0.0f;
			m_IsExternallyDriven = false;
			return;
		}
	}
}

void MmdlActor::Update()
{
	if (m_CurrentClipIndex >= 0 && static_cast<size_t>(m_CurrentClipIndex) < m_Skeleton.Clips.size())
	{
		const float max_time = static_cast<float>(m_Skeleton.Clips[m_CurrentClipIndex].MaxTime);

		// キーフレームの時刻はAnimTicksPerSecond単位(秒ではない)なので、実時間から変換する.
		if (!m_IsExternallyDriven)
		{
			m_CurrentTime += GameTime::GetDeltaTime() * static_cast<float>(m_Skeleton.TicksPerSecond) * m_PlaybackSpeed;
			if (max_time > 0.0f) { m_CurrentTime = std::fmod(m_CurrentTime, max_time); } // ループ再生.
		}
	}

	// クロスフェード進行(完了したら通常再生へ戻る).
	if (m_IsBlending)
	{
		m_BlendElapsed += GameTime::GetDeltaTime();
		if (m_BlendElapsed >= kBlendDuration) { m_IsBlending = false; }
	}

	// 今フレームの書き込み先スロットは、GPUが前フレームの描画で読んでいるスロットとは別になる.
	const UINT slot = m_Dx12.GetCurrentBackBufferIndex() % kFrameBufferCount;
	if (m_pMappedTransformCB[slot]) { m_pMappedTransformCB[slot]->World = m_WorldMatrix; }
	UpdateBoneMatrices(slot);
}

void MmdlActor::UpdateBoneMatrices(UINT FrameSlot)
{
	if (!m_pMappedBoneTransforms[FrameSlot] || m_Skeleton.Bones.empty()) { return; }

	const XSkeleton::AnimationClip* p_clip =
		(m_CurrentClipIndex >= 0 && static_cast<size_t>(m_CurrentClipIndex) < m_Skeleton.Clips.size())
		? &m_Skeleton.Clips[m_CurrentClipIndex] : nullptr;

	// ボーンIndex→そのボーンを動かすBoneAnimationへの索引(再生中クリップがそのボーンに
	// キーを持たない場合はnullptrのまま=バインドポーズを使う).
	std::vector<const XSkeleton::BoneAnimation*> anim_by_bone(m_Skeleton.Bones.size(), nullptr);
	if (p_clip)
	{
		for (const XSkeleton::BoneAnimation& anim : p_clip->BoneAnimations)
		{
			if (anim.BoneIndex >= 0 && static_cast<size_t>(anim.BoneIndex) < anim_by_bone.size())
			{
				anim_by_bone[anim.BoneIndex] = &anim;
			}
		}
	}

	// ボーンは親が必ず自分より前のIndexになるように構築されている(Frame階層を親から子へ
	// 辿りながらpush_backしているため)ので、前から1回なめるだけでワールド変換を計算できる.
	std::vector<DirectX::XMMATRIX> world_transforms(m_Skeleton.Bones.size());

	// クロスフェード用の補間率(ブレンド中は旧ポーズ→新ポーズへ線形に近づく).
	const bool is_blending = m_IsBlending && m_BlendSourceLocals.size() == m_Skeleton.Bones.size();
	const float blend_alpha = is_blending ? std::min(m_BlendElapsed / kBlendDuration, 1.0f) : 1.0f;

	for (size_t i = 0; i < m_Skeleton.Bones.size(); ++i)
	{
		const XSkeleton::Bone& bone = m_Skeleton.Bones[i];

		DirectX::XMMATRIX local;
		if (const XSkeleton::BoneAnimation* p_anim = anim_by_bone[i])
		{
			const DirectX::XMVECTOR rotation = InterpolateQuaternionKeys(p_anim->RotationKeys, m_CurrentTime, DirectX::XMQuaternionIdentity());
			const DirectX::XMVECTOR scale = InterpolateVector3Keys(p_anim->ScaleKeys, m_CurrentTime, DirectX::XMVectorSet(1.0f, 1.0f, 1.0f, 0.0f));
			const DirectX::XMVECTOR translation = InterpolateVector3Keys(p_anim->PositionKeys, m_CurrentTime, DirectX::XMVectorZero());
			local = DirectX::XMMatrixAffineTransformation(scale, DirectX::XMVectorZero(), rotation, translation);
		}
		else
		{
			local = DirectX::XMLoadFloat4x4(&bone.LocalBindMatrix); // アニメーションキーが無いボーンはバインドポーズのまま.
		}

		// クロスフェード: 切替直前の姿勢→新クリップの姿勢へボーンごとに補間する
		// (位置/スケールはLerp、回転はSlerp. 親の補間結果を子が継承するため階層全体が滑らかに動く).
		if (is_blending && blend_alpha < 1.0f)
		{
			DirectX::XMVECTOR src_scale{}, src_rot{}, src_trans{};
			DirectX::XMVECTOR dst_scale{}, dst_rot{}, dst_trans{};
			DirectX::XMMatrixDecompose(&src_scale, &src_rot, &src_trans, m_BlendSourceLocals[i]);
			DirectX::XMMatrixDecompose(&dst_scale, &dst_rot, &dst_trans, local);

			const DirectX::XMVECTOR blended_scale = DirectX::XMVectorLerp(src_scale, dst_scale, blend_alpha);
			const DirectX::XMVECTOR blended_trans = DirectX::XMVectorLerp(src_trans, dst_trans, blend_alpha);
			const DirectX::XMVECTOR blended_rot = DirectX::XMQuaternionSlerp(
				DirectX::XMQuaternionNormalize(src_rot), DirectX::XMQuaternionNormalize(dst_rot), blend_alpha);

			local = DirectX::XMMatrixAffineTransformation(blended_scale, DirectX::XMVectorZero(), blended_rot, blended_trans);
		}

		// ルートモーション抽出(DESIGN.md既知制約の解消): ルートボーン(親を持たない腰等)が
		// アニメーションの移動キーでワールド空間を漂うため、水平成分(XZ)をバインド位置へ
		// 固定して打ち消す。垂直成分(Y)の上下バウンスと回転は自然さのため残す.
		// (ループ境界での位置ジャンプも同時に解消される).
		if (bone.ParentIndex < 0)
		{
			local.r[3] = DirectX::XMVectorSet(
				bone.LocalBindMatrix.m[3][0],
				DirectX::XMVectorGetY(local.r[3]),
				bone.LocalBindMatrix.m[3][2],
				1.0f);
		}

		// 次回のPlayAnimation切替時にブレンド源となるよう現フレームの姿勢を保持する.
		if (m_LastLocalTransforms.size() != m_Skeleton.Bones.size()) { m_LastLocalTransforms.resize(m_Skeleton.Bones.size()); }
		m_LastLocalTransforms[i] = local;

		world_transforms[i] = (bone.ParentIndex >= 0 && static_cast<size_t>(bone.ParentIndex) < i)
			? DirectX::XMMatrixMultiply(local, world_transforms[bone.ParentIndex])
			: local;
	}
	ApplyFootIK(m_LastLocalTransforms, world_transforms);

	// GPUへ送るのはボーンではなくSkinSlot単位(SkinWeights.matrixOffsetは実際には
	// (メッシュ,ボーン)の組ごとに値が異なりうるため. 詳細はMMdlSkeletonData.h参照).
	for (size_t i = 0; i < m_Skeleton.SkinSlots.size(); ++i)
	{
		const XSkeleton::SkinSlot& slot = m_Skeleton.SkinSlots[i];
		const DirectX::XMMATRIX offset = DirectX::XMLoadFloat4x4(&slot.OffsetMatrix);
		const DirectX::XMMATRIX world = (slot.BoneIndex >= 0 && static_cast<size_t>(slot.BoneIndex) < world_transforms.size())
			? world_transforms[slot.BoneIndex]
			: DirectX::XMMatrixIdentity();

		// スキニング行列 = オフセット行列(メッシュ座標系→バインド時のボーン座標系) *
		// ボーンの現在のワールド変換(行ベクトル規約のためオフセットを先に掛ける).
		m_pMappedBoneTransforms[FrameSlot][i] = DirectX::XMMatrixMultiply(offset, world);
	}

	// ボーンのワールド位置を記録する(ラグドール等の外部参照用).
	m_BoneWorldPositions.assign(world_transforms.size(), DirectX::XMFLOAT3{});
	for (size_t i = 0; i < world_transforms.size(); ++i)
	{
		DirectX::XMStoreFloat3(&m_BoneWorldPositions[i], world_transforms[i].r[3]);
	}
}

void MmdlActor::Draw()
{
	auto command_list = m_Dx12.GetCommandList();
	const UINT descriptor_size = m_CbvSrvUavDescriptorSize;

	command_list->IASetVertexBuffers(0, 1, &m_VertexBufferView);
	command_list->IASetIndexBuffer(&m_IndexBufferView);
	command_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

	ID3D12DescriptorHeap* pp_heaps[] = { m_pCbvSrvUavHeap.Get() };
	command_list->SetDescriptorHeaps(_countof(pp_heaps), pp_heaps);

	D3D12_GPU_DESCRIPTOR_HANDLE scene_cbv_handle = m_pCbvSrvUavHeap->GetGPUDescriptorHandleForHeapStart();
	command_list->SetGraphicsRootDescriptorTable(RP_SCENE_CBV, scene_cbv_handle);

	// Update()/SetWorldMatrix()が書いたスロットと同じもの(Present()を挟まないので一致する).
	const UINT frame_slot = m_Dx12.GetCurrentBackBufferIndex() % kFrameBufferCount;

	D3D12_GPU_DESCRIPTOR_HANDLE transform_cbv_handle = m_pCbvSrvUavHeap->GetGPUDescriptorHandleForHeapStart();
	transform_cbv_handle.ptr += static_cast<UINT64>(1 + frame_slot) * descriptor_size; // Scene CBV分 + フレームスロット分.
	command_list->SetGraphicsRootDescriptorTable(RP_TRANSFORM_CBV, transform_cbv_handle);

	D3D12_GPU_DESCRIPTOR_HANDLE bone_srv_handle = m_pCbvSrvUavHeap->GetGPUDescriptorHandleForHeapStart();
	bone_srv_handle.ptr += descriptor_size;                                                          // Scene CBV分.
	bone_srv_handle.ptr += static_cast<UINT64>(kFrameBufferCount) * descriptor_size;                 // Transform CBV全スロット分.
	bone_srv_handle.ptr += static_cast<UINT64>(m_ModelData.Materials.size()) * 4 * descriptor_size; // 全マテリアルセット分.
	bone_srv_handle.ptr += static_cast<UINT64>(frame_slot) * descriptor_size;                        // Bone SRVのフレームスロット分.
	command_list->SetGraphicsRootDescriptorTable(RP_BONE_SRV, bone_srv_handle);

	D3D12_GPU_DESCRIPTOR_HANDLE shadow_srv_handle = m_pCbvSrvUavHeap->GetGPUDescriptorHandleForHeapStart();
	shadow_srv_handle.ptr += descriptor_size;                                                        // Scene CBV分.
	shadow_srv_handle.ptr += static_cast<UINT64>(kFrameBufferCount) * descriptor_size;               // Transform CBV全スロット分.
	shadow_srv_handle.ptr += static_cast<UINT64>(m_ModelData.Materials.size()) * 4 * descriptor_size; // 全マテリアルセット分.
	shadow_srv_handle.ptr += static_cast<UINT64>(kFrameBufferCount) * descriptor_size;               // Bone SRV全スロット分.
	command_list->SetGraphicsRootDescriptorTable(RP_SHADOW_SRV, shadow_srv_handle);

	unsigned int index_offset = 0;
	for (size_t i = 0; i < m_ModelData.Materials.size(); ++i)
	{
		const unsigned int num_face_indices = m_ModelData.Materials[i].NumFaceCount;

		D3D12_GPU_DESCRIPTOR_HANDLE material_table_handle = m_pCbvSrvUavHeap->GetGPUDescriptorHandleForHeapStart();
		material_table_handle.ptr += descriptor_size; // Scene CBV分.
		material_table_handle.ptr += static_cast<UINT64>(kFrameBufferCount) * descriptor_size; // Transform CBV全スロット分.
		material_table_handle.ptr += static_cast<UINT64>(i) * 4 * descriptor_size;
		command_list->SetGraphicsRootDescriptorTable(RP_MATERIAL_TABLE_CBV_SRV, material_table_handle);

		command_list->DrawIndexedInstanced(num_face_indices, 1, index_offset, 0, 0);
		index_offset += num_face_indices;
	}
}

void MmdlActor::CreateResources()
{
	D3D12_HEAP_PROPERTIES upload_heap_properties = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);

	// ===== 頂点バッファ =====
	if (m_spResource->GetVertexBuffer())
	{
		m_pVertexBuffer = m_spResource->GetVertexBuffer();
	}
	else
	{
		D3D12_RESOURCE_DESC vertex_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(m_ModelData.Vertices.size() * Model::GPU_VERTEX_SIZE);
		MyAssert::IsFailed(_T("MmdlActor: 頂点バッファの作成"), &ID3D12Device::CreateCommittedResource, m_Dx12.GetDevice(),
			&upload_heap_properties, D3D12_HEAP_FLAG_NONE, &vertex_buffer_desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
			IID_PPV_ARGS(m_pVertexBuffer.ReleaseAndGetAddressOf()));

		Model::Vertex* p_mapped_vertex = nullptr;
		MyAssert::IsFailed(_T("MmdlActor: 頂点バッファをマップ"), &ID3D12Resource::Map, m_pVertexBuffer.Get(),
			0, nullptr, (void**)&p_mapped_vertex);
		std::copy(m_ModelData.Vertices.begin(), m_ModelData.Vertices.end(), p_mapped_vertex);
		m_pVertexBuffer->Unmap(0, nullptr);
	}

	m_VertexBufferView.BufferLocation = m_pVertexBuffer->GetGPUVirtualAddress();
	m_VertexBufferView.SizeInBytes    = static_cast<UINT>(m_ModelData.Vertices.size()) * Model::GPU_VERTEX_SIZE;
	m_VertexBufferView.StrideInBytes  = Model::GPU_VERTEX_SIZE;

	// ===== インデックスバッファ =====
	if (m_spResource->GetIndexBuffer())
	{
		m_pIndexBuffer = m_spResource->GetIndexBuffer();
	}
	else
	{
		D3D12_RESOURCE_DESC index_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(static_cast<UINT64>(m_ModelData.Indices.size()) * Model::GPU_INDEX_SIZE);
		MyAssert::IsFailed(_T("MmdlActor: インデックスバッファの作成"), &ID3D12Device::CreateCommittedResource, m_Dx12.GetDevice(),
			&upload_heap_properties, D3D12_HEAP_FLAG_NONE, &index_buffer_desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
			IID_PPV_ARGS(m_pIndexBuffer.ReleaseAndGetAddressOf()));

		uint32_t* p_mapped_index = nullptr;
		MyAssert::IsFailed(_T("MmdlActor: インデックスバッファをマップ"), &ID3D12Resource::Map, m_pIndexBuffer.Get(),
			0, nullptr, (void**)&p_mapped_index);
		std::copy(m_ModelData.Indices.begin(), m_ModelData.Indices.end(), p_mapped_index);
		m_pIndexBuffer->Unmap(0, nullptr);
	}

	m_IndexBufferView.BufferLocation = m_pIndexBuffer->GetGPUVirtualAddress();
	m_IndexBufferView.Format         = DXGI_FORMAT_R32_UINT;
	m_IndexBufferView.SizeInBytes    = static_cast<UINT>(m_ModelData.Indices.size()) * Model::GPU_INDEX_SIZE;

	// ===== Transform Constant Buffer (b1). CPUがUpdate()中に直接上書きし、GPUはDraw()で
	// 即参照する常時マップ済みバッファのため、kFrameBufferCount本作ってフレームごとに
	// 書き分ける(CPU/GPUのパイプライニング競合を避けるため. ヘッダのコメント参照) =====
	const UINT transform_cbv_size_aligned = (sizeof(PMX::TransformConstantBuffer) + 255) & ~255;
	D3D12_RESOURCE_DESC transform_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(transform_cbv_size_aligned);
	for (UINT i = 0; i < kFrameBufferCount; ++i)
	{
		MyAssert::IsFailed(_T("MmdlActor: Transform Constant Bufferの作成"), &ID3D12Device::CreateCommittedResource, m_Dx12.GetDevice(),
			&upload_heap_properties, D3D12_HEAP_FLAG_NONE, &transform_buffer_desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
			IID_PPV_ARGS(m_pTransformConstantBuffer[i].ReleaseAndGetAddressOf()));
		MyAssert::IsFailed(_T("MmdlActor: Transform Constant Bufferをマップ"), &ID3D12Resource::Map, m_pTransformConstantBuffer[i].Get(),
			0, nullptr, (void**)&m_pMappedTransformCB[i]);
	}

	// ボーン行列バッファはSkinSlot単位(SkinWeights.matrixOffsetは(メッシュ,ボーン)の組ごとに
	// 異なりうるため、ボーン数ではなくSkinSlot数で確保する. 詳細はMMdlSkeletonData.h参照).
	const UINT bone_count = static_cast<UINT>(std::max<size_t>(m_Skeleton.SkinSlots.size(), 1));
	for (UINT i = 0; i < kFrameBufferCount; ++i)
	{
		m_pMappedTransformCB[i]->World     = DirectX::XMMatrixIdentity();
		m_pMappedTransformCB[i]->BoneCount = bone_count;
	}

	// ===== Bone StructuredBuffer (t3、実SkinSlot数ぶん. スキニングされないファイルでも
	// ダミーの単位行列1要素を確保しておく(ルートシグネチャ上、有効なSRVが必要なため)).
	// Transform CBと同じ理由でkFrameBufferCount本作る =====
	D3D12_RESOURCE_DESC bone_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(static_cast<UINT64>(bone_count) * sizeof(DirectX::XMMATRIX));
	for (UINT i = 0; i < kFrameBufferCount; ++i)
	{
		MyAssert::IsFailed(_T("MmdlActor: Bone StructuredBufferの作成"), &ID3D12Device::CreateCommittedResource, m_Dx12.GetDevice(),
			&upload_heap_properties, D3D12_HEAP_FLAG_NONE, &bone_buffer_desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
			IID_PPV_ARGS(m_pBoneTransformBuffer[i].ReleaseAndGetAddressOf()));
		MyAssert::IsFailed(_T("MmdlActor: Bone StructuredBufferをマップ"), &ID3D12Resource::Map, m_pBoneTransformBuffer[i].Get(),
			0, nullptr, (void**)&m_pMappedBoneTransforms[i]);

		if (m_Skeleton.SkinSlots.empty())
		{
			m_pMappedBoneTransforms[i][0] = DirectX::XMMatrixIdentity();
		}
		else
		{
			UpdateBoneMatrices(i); // バインドポーズ(未再生状態)を全フレームスロットへ初期値として書き込む.
		}
	}

	// ===== CBV/SRV/UAV ディスクリプタヒープ =====
	UINT total_descriptors = 0;
	total_descriptors += 1; // RP_SCENE_CBV (b0)
	total_descriptors += kFrameBufferCount; // RP_TRANSFORM_CBV (b1). フレームごとに実体を分けるため複数持つ.
	total_descriptors += (1 + 3) * static_cast<UINT>(m_ModelData.Materials.size()); // マテリアルごとの (CBV + BaseTex + ToonTex + SphTex)
	total_descriptors += kFrameBufferCount; // RP_BONE_SRV (t3). 同上.
	total_descriptors += 1; // RP_SHADOW_SRV (ピクセルシェーダーt3. MmdlRenderer共有のシャドウマップ).

	D3D12_DESCRIPTOR_HEAP_DESC heap_desc = {};
	heap_desc.NumDescriptors = total_descriptors;
	heap_desc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
	heap_desc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
	heap_desc.NodeMask       = 0;
	MyAssert::IsFailed(_T("MmdlActor: CBV/SRV/UAV ディスクリプタヒープの作成"), &ID3D12Device::CreateDescriptorHeap, m_Dx12.GetDevice(),
		&heap_desc, IID_PPV_ARGS(m_pCbvSrvUavHeap.ReleaseAndGetAddressOf()));

	m_CbvSrvUavDescriptorSize = m_Dx12.GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);

	D3D12_CPU_DESCRIPTOR_HANDLE current_cpu_handle = m_pCbvSrvUavHeap->GetCPUDescriptorHandleForHeapStart();
	D3D12_GPU_DESCRIPTOR_HANDLE current_gpu_handle = m_pCbvSrvUavHeap->GetGPUDescriptorHandleForHeapStart();

	// --- RP_SCENE_CBV (b0、DirectX12が持つ共有バッファを参照するだけ) ---
	if (ID3D12Resource* p_scene_cb = m_Dx12.GetSceneConstantBuffer())
	{
		D3D12_CONSTANT_BUFFER_VIEW_DESC scene_cbv_desc = {};
		scene_cbv_desc.BufferLocation = p_scene_cb->GetGPUVirtualAddress();
		scene_cbv_desc.SizeInBytes    = static_cast<UINT>(p_scene_cb->GetDesc().Width);
		m_Dx12.GetDevice()->CreateConstantBufferView(&scene_cbv_desc, current_cpu_handle);
	}
	current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;
	current_gpu_handle.ptr += m_CbvSrvUavDescriptorSize;

	// --- RP_TRANSFORM_CBV (b1). kFrameBufferCount本分並べて作る(Draw()側でフレームIndex分だけ
	// オフセットして選ぶ. 詳細はヘッダのコメント参照) ---
	for (UINT i = 0; i < kFrameBufferCount; ++i)
	{
		D3D12_CONSTANT_BUFFER_VIEW_DESC transform_cbv_desc = {};
		transform_cbv_desc.BufferLocation = m_pTransformConstantBuffer[i]->GetGPUVirtualAddress();
		transform_cbv_desc.SizeInBytes    = transform_cbv_size_aligned;
		m_Dx12.GetDevice()->CreateConstantBufferView(&transform_cbv_desc, current_cpu_handle);
		current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;
		current_gpu_handle.ptr += m_CbvSrvUavDescriptorSize;
	}

	// --- マテリアルごとの (CBV + BaseTex SRV + ToonTex SRV + SphTex SRV) ---
	const int material_buffer_size_aligned = (Model::GPU_MATERIAL_SIZE + 255) & ~255;
	const UINT material_upload_buffer_size = static_cast<UINT>(static_cast<UINT64>(m_ModelData.Materials.size()) * material_buffer_size_aligned);

	MyComPtr<ID3D12Resource> p_material_upload_buffer = m_spResource->GetMaterialBuffer();
	D3D12_RESOURCE_DESC material_upload_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(material_upload_buffer_size);
	if (!p_material_upload_buffer)
	{
		MyAssert::IsFailed(_T("MmdlActor: マテリアルアップロードバッファの作成"), &ID3D12Device::CreateCommittedResource, m_Dx12.GetDevice(),
			&upload_heap_properties, D3D12_HEAP_FLAG_NONE, &material_upload_buffer_desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
			IID_PPV_ARGS(p_material_upload_buffer.ReleaseAndGetAddressOf()));
	}

	char* p_mapped_material_upload = nullptr;
	if (!m_spResource->GetMaterialBuffer())
	{
		MyAssert::IsFailed(_T("MmdlActor: マテリアルアップロードバッファをマップ"), &ID3D12Resource::Map, p_material_upload_buffer.Get(),
			0, nullptr, (void**)&p_mapped_material_upload);
	}

	m_pTextureResource = m_spResource->GetBaseTextureResources();
	m_pToonResource = m_spResource->GetToonTextureResources();
	m_pSphereResource = m_spResource->GetSphereTextureResources();
	if (m_pTextureResource.empty()) { m_pTextureResource.resize(m_ModelData.Materials.size()); }
	if (m_pToonResource.empty()) { m_pToonResource.resize(m_ModelData.Materials.size()); }
	if (m_pSphereResource.empty()) { m_pSphereResource.resize(m_ModelData.Materials.size()); }

	for (size_t i = 0; i < m_ModelData.Materials.size(); ++i)
	{
		const Model::Material& material = m_ModelData.Materials[i];

		Model::MaterialForHLSL gpu_material{};
		gpu_material.Diffuse       = material.Diffuse;
		gpu_material.Specular      = material.Specular;
		gpu_material.SpecularPower = material.SpecularPower;
		gpu_material.Ambient       = material.Ambient;
		gpu_material.UseSphereMap  = material.Textures.UseSphereMap ? 1.0f : 0.0f;
		gpu_material.UseToonMap    = material.Textures.UseToonMap ? 1.0f : 0.0f;
		if (p_mapped_material_upload)
		{
			std::memcpy(p_mapped_material_upload + i * material_buffer_size_aligned, &gpu_material, Model::GPU_MATERIAL_SIZE);
		}

		if (!m_pTextureResource[i]) { m_pTextureResource[i] = LoadTexture(material.Textures.BaseTexture.string()); }
		if (!m_pToonResource[i])
		{
			m_pToonResource[i] = material.Textures.ToonTexture.empty()
				? m_Renderer.GetWhiteTex() : LoadTexture(material.Textures.ToonTexture.string());
		}
		if (!m_pSphereResource[i])
		{
			m_pSphereResource[i] = material.Textures.SphereTexture.empty()
				? m_Renderer.GetWhiteTex() : LoadTexture(material.Textures.SphereTexture.string());
		}

		// --- マテリアルCBV (b2) ---
		D3D12_CONSTANT_BUFFER_VIEW_DESC material_cbv_desc = {};
		material_cbv_desc.BufferLocation = p_material_upload_buffer->GetGPUVirtualAddress() + static_cast<UINT64>(i) * material_buffer_size_aligned;
		material_cbv_desc.SizeInBytes    = material_buffer_size_aligned;
		m_Dx12.GetDevice()->CreateConstantBufferView(&material_cbv_desc, current_cpu_handle);
		current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;
		current_gpu_handle.ptr += m_CbvSrvUavDescriptorSize;

		D3D12_SHADER_RESOURCE_VIEW_DESC srv_desc = {};
		srv_desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		srv_desc.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURE2D;
		srv_desc.Texture2D.MipLevels     = 1;

		// --- ベーステクスチャSRV (t0) ---
		if (ID3D12Resource* p_base_tex = m_pTextureResource[i].Get())
		{
			srv_desc.Format               = p_base_tex->GetDesc().Format;
			srv_desc.Texture2D.MipLevels  = p_base_tex->GetDesc().MipLevels;
			m_Dx12.GetDevice()->CreateShaderResourceView(p_base_tex, &srv_desc, current_cpu_handle);
		}
		current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;
		current_gpu_handle.ptr += m_CbvSrvUavDescriptorSize;

		// --- トゥーンテクスチャSRV (t1) ---
		if (ID3D12Resource* p_toon_tex = m_pToonResource[i].Get())
		{
			srv_desc.Format               = p_toon_tex->GetDesc().Format;
			srv_desc.Texture2D.MipLevels  = p_toon_tex->GetDesc().MipLevels;
			m_Dx12.GetDevice()->CreateShaderResourceView(p_toon_tex, &srv_desc, current_cpu_handle);
		}
		current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;
		current_gpu_handle.ptr += m_CbvSrvUavDescriptorSize;

		// --- スフィアテクスチャSRV (t2) ---
		if (ID3D12Resource* p_sph_tex = m_pSphereResource[i].Get())
		{
			srv_desc.Format               = p_sph_tex->GetDesc().Format;
			srv_desc.Texture2D.MipLevels  = p_sph_tex->GetDesc().MipLevels;
			m_Dx12.GetDevice()->CreateShaderResourceView(p_sph_tex, &srv_desc, current_cpu_handle);
		}
		current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;
		current_gpu_handle.ptr += m_CbvSrvUavDescriptorSize;
	}
	if (p_mapped_material_upload) { p_material_upload_buffer->Unmap(0, nullptr); }

	// --- RP_BONE_SRV (t3). kFrameBufferCount本分並べて作る(TransformCBVと同じ理由) ---
	for (UINT i = 0; i < kFrameBufferCount; ++i)
	{
		D3D12_SHADER_RESOURCE_VIEW_DESC bone_srv_desc = {};
		bone_srv_desc.Shader4ComponentMapping   = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		bone_srv_desc.Format                    = DXGI_FORMAT_UNKNOWN;
		bone_srv_desc.ViewDimension              = D3D12_SRV_DIMENSION_BUFFER;
		bone_srv_desc.Buffer.FirstElement        = 0;
		bone_srv_desc.Buffer.NumElements         = bone_count;
		bone_srv_desc.Buffer.StructureByteStride = sizeof(DirectX::XMMATRIX);
		bone_srv_desc.Buffer.Flags               = D3D12_BUFFER_SRV_FLAG_NONE;
		m_Dx12.GetDevice()->CreateShaderResourceView(m_pBoneTransformBuffer[i].Get(), &bone_srv_desc, current_cpu_handle);
		current_cpu_handle.ptr += m_CbvSrvUavDescriptorSize;
		current_gpu_handle.ptr += m_CbvSrvUavDescriptorSize;
	}

	// --- RP_SHADOW_SRV (ピクセルシェーダーt3. MmdlRenderer共有のシャドウ深度バッファを参照するだけ) ---
	if (ID3D12Resource* p_shadow_map = m_Renderer.GetShadowMapResource())
	{
		D3D12_SHADER_RESOURCE_VIEW_DESC shadow_srv_desc = {};
		shadow_srv_desc.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
		shadow_srv_desc.Format                  = DXGI_FORMAT_R32_FLOAT; // 深度リソース(D32_FLOAT)をSRVとして読む際の形式.
		shadow_srv_desc.ViewDimension           = D3D12_SRV_DIMENSION_TEXTURE2D;
		shadow_srv_desc.Texture2D.MipLevels     = 1;
		m_Dx12.GetDevice()->CreateShaderResourceView(p_shadow_map, &shadow_srv_desc, current_cpu_handle);
	}

	// 静的な頂点・インデックス・ベーステクスチャはResourceが所有し、同じResourceを
	// 渡された次のActorでは再生成せず参照カウントだけを共有する.
	if (!m_spResource->GetVertexBuffer())
	{
		m_spResource->StoreGpuResources(std::move(m_pVertexBuffer), std::move(m_pIndexBuffer),
			std::move(p_material_upload_buffer), std::move(m_pTextureResource), std::move(m_pToonResource),
			std::move(m_pSphereResource));
		m_pVertexBuffer = m_spResource->GetVertexBuffer();
		m_pIndexBuffer = m_spResource->GetIndexBuffer();
		m_pTextureResource = m_spResource->GetBaseTextureResources();
		m_pToonResource = m_spResource->GetToonTextureResources();
		m_pSphereResource = m_spResource->GetSphereTextureResources();
	}
}

// ボーン名から最新のワールド位置を取得する.
bool MmdlActor::TryGetBoneWorldPosition(const std::string& BoneName, DirectX::XMFLOAT3& Out) const
{
	if (m_BoneWorldPositions.size() != m_Skeleton.Bones.size()) { return false; }

	for (size_t i = 0; i < m_Skeleton.Bones.size(); ++i)
	{
		if (m_Skeleton.Bones[i].Name == BoneName)
		{
			Out = m_BoneWorldPositions[i];
			return true;
		}
	}
	return false;
}

MyComPtr<ID3D12Resource> MmdlActor::LoadTexture(const std::string& Path)
{
	if (Path.empty()) { return m_Renderer.GetWhiteTex(); }

	MyComPtr<ID3D12Resource> texture = m_Dx12.GetTextureByPath(Path.c_str());
	// 読み込み失敗(ファイル欠損等)時もnullptrのまま返さず、白テクスチャへフォールバックする.
	return texture ? texture : m_Renderer.GetWhiteTex();
}
