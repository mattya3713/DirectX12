#include "CapsuleCollider.h"

#include <algorithm>
#include <cmath>
#include <limits>

#include "00_Game/40_Collision/00_Core/CollisionMath.h"
#include "99_Utility/Transform/Transform.h"

// 初期化.
CapsuleCollider::CapsuleCollider(const Transform* pOwnerTransform) noexcept
	: ColliderBase					( pOwnerTransform )
	, m_SweepStart					{}
	, m_PreviousPose				{}
	, m_BeforeMotionBreak			{}
	, m_AfterMotionBreak			{}
	, m_MotionBreakFraction			{ 0.0f }
	, m_MotionBreakActivationId		{ 0 }
	, m_IsMotionBreakSet			{ false }
	, m_PreviousActivationId		{ 0 }
	, m_SweepActivationId			{ 0 }
	, m_IsVerticalSweepSet			{ false }
	, m_IsPreviousPoseRecorded		{ false }
	, m_IsPreviousPoseValid			{ false }
	, m_TraceSamples				{}
	, m_TraceSampleCount			{ 0 }
	, m_TraceActivationId			{ 0 }
	, m_IsSampledTraceSet			{ false }
	, m_IsSampledTraceConsumed		{ false }
	, m_LocalAxis					{ 0.0f, 1.0f, 0.0f }
	, m_Radius						{ 0.5f }
	, m_Height						{ 2.0f }
{
}

// 相手の形状に応じて判定を呼び分ける.
CollisionInfo CapsuleCollider::CheckCollision(const ColliderBase& Other) const
{
	if (!ShouldCollide(Other)) { return {}; }

	return Other.DispatchCollision(*this);
}

// サンプル軌跡を解除.
void CapsuleCollider::ClearSampledTrace() noexcept
{
	m_TraceSampleCount = 0;
	m_IsSampledTraceSet = false;
	m_IsSampledTraceConsumed = false;
}

// 次フレーム用の姿勢を記録.
void CapsuleCollider::RecordPreviousPose() noexcept
{
	m_PreviousPose = GetPose();
	m_IsPreviousPoseRecorded = true;
	m_IsPreviousPoseValid = IsActive() && IsVertical() && IsFinitePose(m_PreviousPose);
	m_PreviousActivationId = GetActivationId();
	m_IsMotionBreakSet = false;
	// 全ペアの判定が終わるまで軌道を残し、次のフレームへは再送しない.
	if (m_IsSampledTraceSet) { m_IsSampledTraceConsumed = true; }
}

// 前フレームの軌跡を受け取れるか.
bool CapsuleCollider::CanReceiveSweep() const noexcept
{
	// 無敵解除や別の有効化へ、過去の通過を持ち越さない.
	return !m_IsPreviousPoseRecorded || (m_IsPreviousPoseValid && m_PreviousActivationId == GetActivationId());
}

// 軌跡との水平距離の2乗を算出.
float CapsuleCollider::DistanceToSweepXZSq(const DirectX::XMFLOAT3& Position) const noexcept
{
	if (IsSampledTraceSet())
	{
		// 回避の猶予半径は変えず、有効だった剣の中心位置を使う.
		float closest = (std::numeric_limits<float>::max)();
		for (const SegmentSample& sample : GetSampledTrace())
		{
			const float dx = Position.x - (sample.Start.x * 0.5f + sample.End.x * 0.5f);
			const float dz = Position.z - (sample.Start.z * 0.5f + sample.End.z * 0.5f);
			closest = (std::min)(closest, dx * dx + dz * dz);
		}
		return closest;
	}
	const DirectX::XMFLOAT3 end = GetPosition();
	const DirectX::XMFLOAT3 begin = IsVerticalSweepActive() ? m_SweepStart.Center : end;
	const float dx = end.x - begin.x, dz = end.z - begin.z;
	const float length_sq = dx * dx + dz * dz;
	const float t = length_sq > 0.0f ? std::clamp(((Position.x - begin.x) * dx + (Position.z - begin.z) * dz) / length_sq, 0.0f, 1.0f) : 0.0f;
	const float rx{ Position.x - begin.x - t * dx };
	const float rz{ Position.z - begin.z - t * dz };
	return rx * rx + rz * rz;
}

// 瞬間移動の前後を記録.
bool CapsuleCollider::SetMotionBreak(const Pose& Before, const Pose& After, float FrameFraction) noexcept
{
	m_IsMotionBreakSet = IsVertical() && IsActive() && IsFinitePose(Before) && IsFinitePose(After) &&
		std::isfinite(FrameFraction) && FrameFraction >= 0.0f && FrameFraction <= 1.0f;
	if (!m_IsMotionBreakSet) { return false; }
	m_BeforeMotionBreak = Before;
	m_AfterMotionBreak = After;
	m_MotionBreakFraction = FrameFraction;
	m_MotionBreakActivationId = GetActivationId();
	return true;
}

// サンプル軌跡を検証して登録.
bool CapsuleCollider::SetSampledTrace(std::span<const SegmentSample> Samples) noexcept
{
	ClearSampledTrace();
	// 不正な要求でも通常の最終姿勢へ戻して当てない.
	m_IsSampledTraceSet = true;
	m_TraceActivationId = GetActivationId();
	if (!IsActive() || !GetAttackSource()->IsActive() || Samples.empty() || Samples.size() > MAXIMUM_TRACE_SAMPLES) { return false; }
	float previous_fraction = -1.0f;
	const SegmentSample* cp_previous = nullptr;
	for (const SegmentSample& sample : Samples)
	{
		const float dx{ sample.End.x - sample.Start.x };
		const float dy{ sample.End.y - sample.Start.y };
		const float dz{ sample.End.z - sample.Start.z };
		const float length_sq = dx * dx + dy * dy + dz * dz;
		if (!std::isfinite(sample.Start.x) || !std::isfinite(sample.Start.y) || !std::isfinite(sample.Start.z) ||
			!std::isfinite(sample.End.x) || !std::isfinite(sample.End.y) || !std::isfinite(sample.End.z) ||
			!std::isfinite(sample.Radius) || sample.Radius <= 0.0f || !std::isfinite(length_sq) ||
			!std::isfinite(std::sqrt(length_sq) + 2.0f * sample.Radius) ||
			!std::isfinite(sample.FrameFraction) || sample.FrameFraction < previous_fraction ||
			sample.FrameFraction < 0.0f || sample.FrameFraction > 1.0f) { return false; }
		if (sample.SweepSphereFromPrevious)
		{
			if (!cp_previous || sample.FrameFraction <= previous_fraction ||
				sample.SourceActivationId != cp_previous->SourceActivationId || sample.Radius != cp_previous->Radius ||
				sample.Start.x != sample.End.x || sample.Start.y != sample.End.y || sample.Start.z != sample.End.z ||
				cp_previous->Start.x != cp_previous->End.x || cp_previous->Start.y != cp_previous->End.y || cp_previous->Start.z != cp_previous->End.z) { return false; }
		}
		previous_fraction = sample.FrameFraction;
		cp_previous = &sample;
	}
	std::copy(Samples.begin(), Samples.end(), m_TraceSamples.begin());
	m_TraceSampleCount = Samples.size();
	return true;
}

// カプセルの軸を正規化して設定.
bool CapsuleCollider::SetLocalAxis(const DirectX::XMFLOAT3& Axis) noexcept
{
	const float length_sq = Axis.x * Axis.x + Axis.y * Axis.y + Axis.z * Axis.z;
	if (!std::isfinite(length_sq) || length_sq < 1.0e-10f) { return false; }
	const float inverse_length = 1.0f / std::sqrt(length_sq);
	ClearVerticalSweep();
	m_IsMotionBreakSet = false;
	m_LocalAxis = { Axis.x * inverse_length, Axis.y * inverse_length, Axis.z * inverse_length };
	return true;
}

// 垂直移動の開始姿勢を記録.
void CapsuleCollider::SetVerticalSweep(const Pose& Begin) noexcept
{
	m_IsVerticalSweepSet = IsVertical() && IsFinitePose(Begin) && IsFinitePose(GetPose());
	if (m_IsVerticalSweepSet) { m_SweepStart = Begin; m_SweepActivationId = GetActivationId(); }
}

// 移動補間の開始姿勢を取得.
CapsuleCollider::Pose CapsuleCollider::GetMotionStart() const noexcept
{
	if (IsVerticalSweepActive()) { return m_SweepStart; }
	if (!m_IsPreviousPoseRecorded && IsMotionBreakSet()) { return m_BeforeMotionBreak; }
	return m_IsPreviousPoseValid && CanReceiveSweep() ? m_PreviousPose : GetPose();
}

// 瞬間移動の記録が今の有効化に属するか.
bool CapsuleCollider::IsMotionBreakSet() const noexcept
{
	return m_IsMotionBreakSet && IsActive() && IsVertical() && CanReceiveSweep() &&
		m_MotionBreakActivationId == GetActivationId();
}

// 瞬間移動の切れ目を除いて姿勢を補間.
CapsuleCollider::Pose CapsuleCollider::GetMotionPose(float FrameFraction) const noexcept
{
	Pose begin = GetMotionStart();
	Pose end = GetPose();
	float t = std::clamp(FrameFraction, 0.0f, 1.0f);
	if (IsMotionBreakSet())
	{
		// 瞬間移動の前後を分けて補間し、存在しない移動経路を作らない.
		if (t < m_MotionBreakFraction)
		{
			end = m_BeforeMotionBreak;
			t /= m_MotionBreakFraction;
		}
		else
		{
			begin = m_AfterMotionBreak;
			t = m_MotionBreakFraction < 1.0f ? (t - m_MotionBreakFraction) / (1.0f - m_MotionBreakFraction) : 1.0f;
		}
	}
	return {
		{ begin.Center.x + (end.Center.x - begin.Center.x) * t,
		  begin.Center.y + (end.Center.y - begin.Center.y) * t,
		  begin.Center.z + (end.Center.z - begin.Center.z) * t },
		begin.Radius + (end.Radius - begin.Radius) * t,
		begin.Height + (end.Height - begin.Height) * t
	};
}

// 今の有効化に属するサンプル軌跡を取得.
std::span<const CapsuleCollider::SegmentSample> CapsuleCollider::GetSampledTrace() const noexcept
{
	if (!m_IsSampledTraceSet || !IsActive() || !GetAttackSource()->IsActive() ||
		m_TraceActivationId != GetActivationId()) { return {}; }
	return { m_TraceSamples.data(), m_TraceSampleCount };
}

// 中心線分の始点を算出.
DirectX::XMVECTOR CapsuleCollider::GetSegmentStart() const noexcept
{
	DirectX::XMVECTOR start{}, end{};
	GetSegment(start, end);
	return start;
}

// 中心線分の終点を算出.
DirectX::XMVECTOR CapsuleCollider::GetSegmentEnd() const noexcept
{
	DirectX::XMVECTOR start{}, end{};
	GetSegment(start, end);
	return end;
}

// カプセルの軸に沿った中心線分を算出.
void CapsuleCollider::GetSegment(DirectX::XMVECTOR& OutStart, DirectX::XMVECTOR& OutEnd) const noexcept
{
	float segment_length = m_Height - 2.0f * m_Radius;
	if (segment_length < 0.0f) { segment_length = 0.0f; }
	const float half_segment_length = segment_length * 0.5f;

	const DirectX::XMFLOAT3 center = GetPosition();
	const float yaw = m_pOwnerTransform ? m_pOwnerTransform->Rotation.y : 0.0f;
	const DirectX::XMVECTOR axis = DirectX::XMVector3TransformNormal(
		DirectX::XMLoadFloat3(&m_LocalAxis), DirectX::XMMatrixRotationY(yaw));
	const DirectX::XMVECTOR offset = DirectX::XMVectorScale(axis, half_segment_length);
	OutStart = DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&center), offset);
	OutEnd = DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&center), offset);
}

// 半球と移動軌跡を含む外接球半径を算出.
float CapsuleCollider::GetBoundRadius() const noexcept
{
	const float offset_length = GetOffsetLength();
	float bound = (std::max)(m_Height * 0.5f, m_Radius) + offset_length;
	const DirectX::XMFLOAT3 center = GetPosition();
	// 狭域判定が補間する受け手の移動も、陣営によらず含める.
	if (IsVerticalSweepActive() || (IsVertical() && m_IsPreviousPoseValid && CanReceiveSweep()))
	{
		const Pose begin = GetMotionStart();
		const float dx = center.x - begin.Center.x, dy = center.y - begin.Center.y, dz = center.z - begin.Center.z;
		bound = (std::max)({ m_Height * 0.5f, m_Radius, begin.Height * 0.5f, begin.Radius }) + offset_length + std::sqrt(dx * dx + dy * dy + dz * dz);
	}
	if (IsMotionBreakSet())
	{
		for (const Pose& pose : {m_BeforeMotionBreak, m_AfterMotionBreak})
		{
			const float dx = pose.Center.x-center.x, dy = pose.Center.y-center.y, dz = pose.Center.z-center.z;
			bound = (std::max)(bound, std::sqrt(dx*dx+dy*dy+dz*dz) + (std::max)(pose.Radius,pose.Height*0.5f) + offset_length);
		}
	}
	for (const SegmentSample& sample : GetSampledTrace())
	{
		for (const DirectX::XMFLOAT3& point : { sample.Start, sample.End })
		{
			const float dx = point.x - center.x, dy = point.y - center.y, dz = point.z - center.z;
			bound = (std::max)(bound, std::sqrt(dx * dx + dy * dy + dz * dz) + sample.Radius);
		}
	}
	return bound;
}

// 箱とカプセルの衝突を判定.
CollisionInfo CapsuleCollider::DispatchCollision(const BoxCollider& Other) const
{
	// 判定関数へは箱を先に渡す.
	return CollisionMath::TestBoxVsCapsule(Other, *this);
}

// カプセル同士の衝突を判定.
CollisionInfo CapsuleCollider::DispatchCollision(const CapsuleCollider& Other) const
{
	return CollisionMath::TestCapsuleVsCapsule(*this, Other);
}

// カプセルと球の衝突を判定.
CollisionInfo CapsuleCollider::DispatchCollision(const SphereCollider& Other) const
{
	return CollisionMath::TestCapsuleVsSphere(*this, Other);
}

// 姿勢が有限値か確認.
bool CapsuleCollider::IsFinitePose(const Pose& Value) noexcept
{
	return std::isfinite(Value.Center.x) && std::isfinite(Value.Center.y) && std::isfinite(Value.Center.z) &&
		std::isfinite(Value.Radius) && std::isfinite(Value.Height) && Value.Radius >= 0.0f && Value.Height >= 0.0f;
}
