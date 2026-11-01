#include "CapsuleCollider.h"

#include <cmath>
#include <algorithm>
#include <limits>

#include "00_Game/40_Collision/00_Core/CollisionMath.h"
#include "99_Utility/Transform/Transform.h"

CapsuleCollider::CapsuleCollider(const Transform* pOwnerTransform) noexcept
	: ColliderBase(pOwnerTransform)
{
}

bool CapsuleCollider::SetLocalAxis(const DirectX::XMFLOAT3& Axis) noexcept
{
	const float length_sq = Axis.x * Axis.x + Axis.y * Axis.y + Axis.z * Axis.z;
	if (!std::isfinite(length_sq) || length_sq < 1.0e-10f) { return false; }
	const float inverse_length = 1.0f / std::sqrt(length_sq);
	ClearVerticalSweep();
	m_HasMotionBreak = false;
	m_LocalAxis = { Axis.x * inverse_length, Axis.y * inverse_length, Axis.z * inverse_length };
	return true;
}

bool CapsuleCollider::IsFinitePose(const Pose& Value) noexcept
{
	return std::isfinite(Value.Center.x) && std::isfinite(Value.Center.y) && std::isfinite(Value.Center.z) &&
		std::isfinite(Value.Radius) && std::isfinite(Value.Height) && Value.Radius >= 0.0f && Value.Height >= 0.0f;
}

void CapsuleCollider::SetVerticalSweep(const Pose& Begin) noexcept
{
	m_HasVerticalSweep = IsVertical() && IsFinitePose(Begin) && IsFinitePose(GetPose());
	if (m_HasVerticalSweep) { m_SweepStart = Begin; m_SweepActivationId = GetActivationId(); }
}

bool CapsuleCollider::CanReceiveSweep() const noexcept
{
	// 無敵解除や別の有効化へ、過去の通過を持ち越さない.
	return !m_PreviousPoseRecorded || (m_PreviousPoseValid && m_PreviousActivationId == GetActivationId());
}

CapsuleCollider::Pose CapsuleCollider::GetMotionStart() const noexcept
{
	if (IsVerticalSweepActive()) { return m_SweepStart; }
	if (!m_PreviousPoseRecorded && HasMotionBreak()) { return m_BeforeMotionBreak; }
	return m_PreviousPoseValid && CanReceiveSweep() ? m_PreviousPose : GetPose();
}

bool CapsuleCollider::SetMotionBreak(const Pose& Before, const Pose& After, float FrameFraction) noexcept
{
	m_HasMotionBreak = IsVertical() && GetActive() && IsFinitePose(Before) && IsFinitePose(After) &&
		std::isfinite(FrameFraction) && FrameFraction >= 0.0f && FrameFraction <= 1.0f;
	if (!m_HasMotionBreak) { return false; }
	m_BeforeMotionBreak = Before;
	m_AfterMotionBreak = After;
	m_MotionBreakFraction = FrameFraction;
	m_MotionBreakActivationId = GetActivationId();
	return true;
}

bool CapsuleCollider::HasMotionBreak() const noexcept
{
	return m_HasMotionBreak && GetActive() && IsVertical() && CanReceiveSweep() &&
		m_MotionBreakActivationId == GetActivationId();
}

CapsuleCollider::Pose CapsuleCollider::GetMotionPose(float FrameFraction) const noexcept
{
	Pose begin = GetMotionStart(), end = GetPose();
	float t = std::clamp(FrameFraction, 0.0f, 1.0f);
	if (HasMotionBreak())
	{
		// 再出現前後を補間して、存在しない移動経路を作らない.
		if (t < m_MotionBreakFraction) { end = m_BeforeMotionBreak; t /= m_MotionBreakFraction; }
		else
		{
			begin = m_AfterMotionBreak;
			t = m_MotionBreakFraction < 1.0f ? (t-m_MotionBreakFraction)/(1.0f-m_MotionBreakFraction) : 1.0f;
		}
	}
	return {{begin.Center.x+(end.Center.x-begin.Center.x)*t, begin.Center.y+(end.Center.y-begin.Center.y)*t,
		begin.Center.z+(end.Center.z-begin.Center.z)*t}, begin.Radius+(end.Radius-begin.Radius)*t,
		begin.Height+(end.Height-begin.Height)*t};
}

void CapsuleCollider::RecordPreviousPose() noexcept
{
	m_PreviousPose = GetPose();
	m_PreviousPoseRecorded = true;
	m_PreviousPoseValid = GetActive() && IsVertical() && IsFinitePose(m_PreviousPose);
	m_PreviousActivationId = GetActivationId();
	m_HasMotionBreak = false;
	// 全ペアの判定が終わるまで軌道を残し、次のフレームへは再送しない.
	if (m_HasSampledTrace) { m_SampledTraceConsumed = true; }
}

void CapsuleCollider::ClearSampledTrace() noexcept
{
	m_TraceSampleCount = 0;
	m_HasSampledTrace = false;
	m_SampledTraceConsumed = false;
}

std::span<const CapsuleCollider::SegmentSample> CapsuleCollider::GetSampledTrace() const noexcept
{
	if (!m_HasSampledTrace || !GetActive() || !GetAttackSource()->GetActive() ||
		m_TraceActivationId != GetActivationId()) { return {}; }
	return { m_TraceSamples.data(), m_TraceSampleCount };
}

bool CapsuleCollider::SetSampledTrace(std::span<const SegmentSample> Samples) noexcept
{
	ClearSampledTrace();
	// 不正な要求でも通常の最終姿勢へ戻して当てない.
	m_HasSampledTrace = true;
	m_TraceActivationId = GetActivationId();
	if (!GetActive() || !GetAttackSource()->GetActive() || Samples.empty() || Samples.size() > MaximumTraceSamples) { return false; }
	float previous_fraction = -1.0f;
	const SegmentSample* p_previous = nullptr;
	for (const SegmentSample& sample : Samples)
	{
		const float dx = sample.End.x - sample.Start.x, dy = sample.End.y - sample.Start.y, dz = sample.End.z - sample.Start.z;
		const float length_sq = dx * dx + dy * dy + dz * dz;
		if (!std::isfinite(sample.Start.x) || !std::isfinite(sample.Start.y) || !std::isfinite(sample.Start.z) ||
			!std::isfinite(sample.End.x) || !std::isfinite(sample.End.y) || !std::isfinite(sample.End.z) ||
			!std::isfinite(sample.Radius) || sample.Radius <= 0.0f || !std::isfinite(length_sq) ||
			!std::isfinite(std::sqrt(length_sq) + 2.0f * sample.Radius) ||
			!std::isfinite(sample.FrameFraction) || sample.FrameFraction < previous_fraction ||
			sample.FrameFraction < 0.0f || sample.FrameFraction > 1.0f) { return false; }
		if (sample.SweepSphereFromPrevious)
		{
			if (!p_previous || sample.FrameFraction <= previous_fraction ||
				sample.SourceActivationId != p_previous->SourceActivationId || sample.Radius != p_previous->Radius ||
				sample.Start.x != sample.End.x || sample.Start.y != sample.End.y || sample.Start.z != sample.End.z ||
				p_previous->Start.x != p_previous->End.x || p_previous->Start.y != p_previous->End.y || p_previous->Start.z != p_previous->End.z) { return false; }
		}
		previous_fraction = sample.FrameFraction;
		p_previous = &sample;
	}
	std::copy(Samples.begin(), Samples.end(), m_TraceSamples.begin());
	m_TraceSampleCount = Samples.size();
	return true;
}

float CapsuleCollider::DistanceToSweepXZSq(const DirectX::XMFLOAT3& Position) const noexcept
{
	if (HasSampledTrace())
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
	const float rx = Position.x - begin.x - t * dx, rz = Position.z - begin.z - t * dz;
	return rx * rx + rz * rz;
}

void CapsuleCollider::GetSegment(DirectX::XMVECTOR& Start, DirectX::XMVECTOR& End) const noexcept
{
	float segment_length = m_Height - 2.0f * m_Radius;
	if (segment_length < 0.0f) { segment_length = 0.0f; }
	const float half_segment_length = segment_length * 0.5f;

	const DirectX::XMFLOAT3 center = GetPosition();
	const float yaw = m_pOwnerTransform ? m_pOwnerTransform->Rotation.y : 0.0f;
	const DirectX::XMVECTOR axis = DirectX::XMVector3TransformNormal(
		DirectX::XMLoadFloat3(&m_LocalAxis), DirectX::XMMatrixRotationY(yaw));
	const DirectX::XMVECTOR offset = DirectX::XMVectorScale(axis, half_segment_length);
	Start = DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&center), offset);
	End = DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&center), offset);
}

DirectX::XMVECTOR CapsuleCollider::GetSegmentStart() const noexcept
{
	DirectX::XMVECTOR start, end;
	GetSegment(start, end);
	return start;
}

DirectX::XMVECTOR CapsuleCollider::GetSegmentEnd() const noexcept
{
	DirectX::XMVECTOR start, end;
	GetSegment(start, end);
	return end;
}

// 半球が全高からはみ出す場合(Height < 2*Radius)は球としての半径を採用する.
float CapsuleCollider::GetBoundRadius() const noexcept
{
	float bound = std::max(m_Height * 0.5f, m_Radius) + GetOffsetLength();
	// 狭域判定が補間する受け手の移動も、陣営によらず含める.
	if (IsVerticalSweepActive() || (IsVertical() && m_PreviousPoseValid && CanReceiveSweep()))
	{
		const Pose begin = GetMotionStart();
		const DirectX::XMFLOAT3 end = GetPosition();
		const float dx = end.x - begin.Center.x, dy = end.y - begin.Center.y, dz = end.z - begin.Center.z;
		bound = std::max({ m_Height * 0.5f, m_Radius, begin.Height * 0.5f, begin.Radius }) + GetOffsetLength() + std::sqrt(dx * dx + dy * dy + dz * dz);
	}
	const DirectX::XMFLOAT3 center = GetPosition();
	if (HasMotionBreak())
	{
		for (const Pose& pose : {m_BeforeMotionBreak, m_AfterMotionBreak})
		{
			const float dx = pose.Center.x-center.x, dy = pose.Center.y-center.y, dz = pose.Center.z-center.z;
			bound = (std::max)(bound, std::sqrt(dx*dx+dy*dy+dz*dz) + (std::max)(pose.Radius,pose.Height*0.5f) + GetOffsetLength());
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

CollisionInfo CapsuleCollider::CheckCollision(const ColliderBase& Other) const
{
	if (!ShouldCollide(Other)) { return {}; }

	return Other.DispatchCollision(*this);
}

CollisionInfo CapsuleCollider::DispatchCollision(const BoxCollider& Other) const
{
	// CollisionMathの引数順(Boxが先)を守るため、ここでOther(Box)を第1引数にする.
	return CollisionMath::TestBoxVsCapsule(Other, *this);
}

CollisionInfo CapsuleCollider::DispatchCollision(const CapsuleCollider& Other) const
{
	return CollisionMath::TestCapsuleVsCapsule(*this, Other);
}

CollisionInfo CapsuleCollider::DispatchCollision(const SphereCollider& Other) const
{
	return CollisionMath::TestCapsuleVsSphere(*this, Other);
}
