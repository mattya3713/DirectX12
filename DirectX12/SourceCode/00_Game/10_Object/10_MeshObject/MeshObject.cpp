#include "MeshObject.h"

#include <cmath>
#include <utility>

#include "10_Ggraphic/30_Asset/Parser/IMesh.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlMesh.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"

namespace {
	// メッシュが持つモデルアクターを取得する.
	MmdlActor* FindMmdlActor(IMesh* pMesh) noexcept
	{
		MMdlMesh* p_mesh{ dynamic_cast<MMdlMesh*>(pMesh) };
		return p_mesh ? p_mesh->GetActor() : nullptr;
	}
}

// 初期化.
MeshObject::MeshObject()
	: m_spMesh                     {}
	, m_AnimationClip              {}
	, m_AnimationSpeed             { 1.0f }
	, m_IsAnimationLooping         { true }
	, m_IsFootMatchedStopEnabled   { false }
{
}

// 更新.
void MeshObject::Update()
{
	if (TrySyncMeshWorldTransform()) { m_spMesh->Update(); }
}

// 描画.
void MeshObject::Draw()
{
	if (!m_spMesh) { return; }

	m_spMesh->Draw();
}

// メッシュの接続.
void MeshObject::AttachMesh(std::shared_ptr<IMesh> pMesh)
{
	if (pMesh)
	{
		if (MmdlActor* p_actor{ FindMmdlActor(pMesh.get()) })
		{
			p_actor->SetFootMatchedStopEnabled(m_IsFootMatchedStopEnabled);
		}

		if (!m_AnimationClip.empty())
		{
			pMesh->PlayNamedClip(m_AnimationClip);
			pMesh->SetPlaybackSpeed(m_AnimationSpeed);
			pMesh->SetAnimationLooping(m_IsAnimationLooping);
		}
	}

	// 再生設定に失敗したときは、接続中のメッシュを保持する.
	m_spMesh = std::move(pMesh);
}

// クリップの再生.
void MeshObject::PlayNamedClip(const std::string& ClipName)
{
	m_AnimationClip = ClipName;
	m_IsAnimationLooping = true;
	if (!m_spMesh) { return; }

	m_spMesh->PlayNamedClip(ClipName);
	// ファサードで未知クリップが拒否された場合も予約を持ち越さない.
	SetNextUpperBodyBlendDuration(-1.0f);
	SetNextAnimationBlendDuration(-1.0f);
}

// 接続中のモデルにクリップがあるか確認.
bool MeshObject::HasNamedClip(const std::string& ClipName) const noexcept
{
	const MmdlActor* cp_actor = GetMmdlActor();
	if (!cp_actor) { return false; }
	for (const auto& clip : cp_actor->GetClips()) {
		if (clip.Name == ClipName) { return true; }
	}
	return false;
}

// モーションマッチングの速度設定.
bool MeshObject::SetMotionMatchingVelocity(const DirectX::XMFLOAT3& WorldVelocity)
{
	MmdlActor* p_actor{ GetMmdlActor() };
	return p_actor && p_actor->SetMotionMatchingVelocity(WorldVelocity);
}

// 再生フレームの設定.
void MeshObject::SetCurrentFrame(float ActionFrame)
{
	if (m_spMesh) { m_spMesh->SetCurrentFrame(ActionFrame); }
}

// 接地停止補間の設定.
void MeshObject::SetFootMatchedStopEnabled(bool Enabled)
{
	m_IsFootMatchedStopEnabled = Enabled;
	if (MmdlActor* p_actor{ GetMmdlActor() }) { p_actor->SetFootMatchedStopEnabled(Enabled); }
}

// 足先補正の設定.
void MeshObject::SetBlendFootClearance(bool Enabled, float GroundY)
{
	if (MmdlActor* p_actor{ GetMmdlActor() }) { p_actor->SetBlendFootClearance(Enabled, GroundY); }
}

// 次の再生更新を省略.
void MeshObject::SkipNextAnimationAdvance() noexcept
{
	if (MmdlActor* p_actor{ GetMmdlActor() }) { p_actor->SkipNextAnimationAdvance(); }
}

// 上半身の補間時間の設定.
void MeshObject::SetNextUpperBodyBlendDuration(float Seconds) noexcept
{
	if (MmdlActor* p_actor{ GetMmdlActor() }) { p_actor->SetNextUpperBodyBlendDuration(Seconds); }
}

// 次の補間時間の設定.
void MeshObject::SetNextAnimationBlendDuration(float Seconds) noexcept
{
	if (MmdlActor* p_actor{ GetMmdlActor() }) { p_actor->SetNextAnimationBlendDuration(Seconds); }
}

// クロスフェードの解除.
void MeshObject::ClearAnimationCrossFade() noexcept
{
	if (MmdlActor* p_actor{ GetMmdlActor() }) { p_actor->ClearAnimationCrossFade(); }
}

// クリップの再生時間を取得.
float MeshObject::GetCurrentAnimationDurationSeconds() const noexcept
{
	MmdlActor* p_actor{ GetMmdlActor() };
	if (!p_actor) { return 0.0f; }
	return p_actor->GetCurrentAnimationDurationSeconds();
}

// ボーン位置の取得.
bool MeshObject::TryGetBoneWorldPosition(const std::string& BoneName, DirectX::XMFLOAT3& Out) const
{
	MmdlActor* p_actor{ GetMmdlActor() };
	if (!p_actor) { return false; }
	DirectX::XMFLOAT3 model_position{};
	if (!p_actor->TryGetBoneModelPosition(BoneName, model_position)) { return false; }
	const DirectX::XMMATRIX world{ GetMeshWorldTransform().GetMatrix() };
	DirectX::XMVECTOR point{ DirectX::XMLoadFloat3(&model_position) };
	point = DirectX::XMVector3TransformCoord(point, world);
	DirectX::XMStoreFloat3(&Out, point);
	return true;
}

// ボーン上の位置の取得.
bool MeshObject::TryGetBoneWorldPoint(const std::string& BoneName, const DirectX::XMFLOAT3& LocalPoint, DirectX::XMFLOAT3& Out) const
{
	MmdlActor* p_actor{ GetMmdlActor() };
	DirectX::XMFLOAT3 model_point{};
	if (!p_actor || !p_actor->TryGetBoneModelPoint(BoneName, LocalPoint, model_point)) { return false; }
	DirectX::XMStoreFloat3(&Out, DirectX::XMVector3TransformCoord(
		DirectX::XMLoadFloat3(&model_point), GetMeshWorldTransform().GetMatrix()));
	return true;
}

// クリップのボーン線分を取得.
bool MeshObject::TrySampleUnblendedBoneWorldSegment(const std::string& ClipName, const std::string& BoneName, float Seconds,
	const Transform& OwnerPose, const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
	DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const
{
	MmdlActor* p_actor{ GetMmdlActor() };
	DirectX::XMFLOAT3 start{};
	DirectX::XMFLOAT3 end{};
	if (!p_actor || !p_actor->TrySampleUnblendedBoneSegment(ClipName,BoneName,Seconds,Start,End,start,end)) { return false; }
	return TryTransformBoneSegment(OwnerPose, start, end, OutStart, OutEnd);
}

// 補間中のボーン線分を取得.
bool MeshObject::TrySampleCrossFadedBoneWorldSegment(const std::string& ClipName, const std::string& BoneName,
	float Seconds, float BlendOffsetSeconds, const Transform& OwnerPose,
	const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
	DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const
{
	MmdlActor* p_actor{ GetMmdlActor() };
	DirectX::XMFLOAT3 start{};
	DirectX::XMFLOAT3 end{};
	if (!p_actor || !p_actor->TrySampleCrossFadedBoneSegment(ClipName, BoneName, Seconds, BlendOffsetSeconds, Start, End, start, end)) { return false; }
	return TryTransformBoneSegment(OwnerPose, start, end, OutStart, OutEnd);
}

#if _DEBUG
// 支持足の取得.
int MeshObject::GetDebugStopSupportMask() const noexcept
{
	MmdlActor* p_actor{ GetMmdlActor() };
	if (!p_actor) { return 0; }
	return p_actor->GetDebugStopSupportMask();
}

// 接地時刻の取得.
float MeshObject::GetDebugStopPlacementTime() const noexcept
{
	MmdlActor* p_actor{ GetMmdlActor() };
	if (!p_actor) { return -1.0f; }
	return p_actor->GetDebugStopPlacementTime();
}

// 再生開始位置の初期化.
bool MeshObject::ResetDebugAnimationStart(const std::string& ClipName)
{
	MmdlActor* p_actor{ GetMmdlActor() };
	if (!p_actor) { return false; }
	bool known{ false };
	for (const XSkeleton::AnimationClip& clip : p_actor->GetClips()) {
		if (clip.Name == ClipName) { known = true; break; }
	}
	if (!known) { return false; }
	PlayNamedClip(ClipName);
	// 直前のクロスフェード元姿勢と足ブレンド履歴を残さない.
	p_actor->ClearAnimationCrossFade();
	return p_actor->GetCurrentAnimationSeconds() == 0.0f;
}
#endif

// 描画に使う姿勢だけを同期する.
bool MeshObject::TrySyncMeshWorldTransform()
{
	if (!m_spMesh) { return false; }
	m_spMesh->SetWorldTransform(GetMeshWorldTransform());
	return true;
}

// 接続中のアクターを取得.
MmdlActor* MeshObject::GetMmdlActor() const noexcept
{
	return FindMmdlActor(m_spMesh.get());
}

// 描画と同じ変換で、現在のボーン上の線分をワールド座標へ移す.
bool MeshObject::TryGetBoneWorldSegment(std::string_view BoneName, const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
	DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const
{
	const MmdlActor* cp_actor{ GetMmdlActor() };
	DirectX::XMFLOAT3 model_start{};
	DirectX::XMFLOAT3 model_end{};
	if (!cp_actor || !cp_actor->TryGetBoneModelSegment(BoneName, Start, End, model_start, model_end)) { return false; }
	const DirectX::XMMATRIX world{ GetMeshWorldTransform().GetMatrix() };
	DirectX::XMStoreFloat3(&OutStart, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&model_start), world));
	DirectX::XMStoreFloat3(&OutEnd, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&model_end), world));
	return true;
}

// ボーン線分の座標変換.
bool MeshObject::TryTransformBoneSegment(const Transform& OwnerPose, const DirectX::XMFLOAT3& Start,
	const DirectX::XMFLOAT3& End, DirectX::XMFLOAT3& OutStart, DirectX::XMFLOAT3& OutEnd) const
{
	DirectX::XMVECTOR determinant{};
	const DirectX::XMMATRIX inverse_owner{ DirectX::XMMatrixInverse(&determinant, GetTransform().GetMatrix()) };
	const float det{ DirectX::XMVectorGetX(determinant) };
	if (!std::isfinite(det) || std::fabs(det) < 1e-8f) { return false; }
	// モデル固有の正面補正は描画と同じものを使う.
	const DirectX::XMMATRIX world{ GetMeshWorldTransform().GetMatrix() * inverse_owner * OwnerPose.GetMatrix() };
	DirectX::XMFLOAT3 start{};
	DirectX::XMFLOAT3 end{};
	DirectX::XMStoreFloat3(&start, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&Start), world));
	DirectX::XMStoreFloat3(&end, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&End), world));
	if (!std::isfinite(start.x) || !std::isfinite(start.y) || !std::isfinite(start.z) ||
		!std::isfinite(end.x) || !std::isfinite(end.y) || !std::isfinite(end.z)) { return false; }
	OutStart = start; OutEnd = end;
	return true;
}
