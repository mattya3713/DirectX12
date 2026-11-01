#pragma once

#include "00_Game/40_Collision/00_Core/ColliderBase.h"

#include <array>
#include <span>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/11.
* @brief     : カプセル型の当たり判定(キャラクターの本体等に使う想定).
**********************************************************************************/

class CapsuleCollider final : public ColliderBase
{
public:
	struct Pose
	{
		DirectX::XMFLOAT3 Center{};
		float Radius = 0.0f;
		float Height = 0.0f;
	};
	struct SegmentSample
	{
		DirectX::XMFLOAT3 Start{};
		DirectX::XMFLOAT3 End{};
		float Radius = 0.0f;
		float FrameFraction = 1.0f;
		std::uint32_t SourceActivationId = 0;
		bool SweepSphereFromPrevious = false;
	};
	static constexpr std::size_t MaximumTraceSamples = 64;

	explicit CapsuleCollider(const Transform* pOwnerTransform) noexcept;
	~CapsuleCollider() override = default;

	eShapeType GetShapeType() const noexcept override { return eShapeType::Capsule; }

	// 半径・高さの取得・設定.
	float GetRadius() const noexcept { return m_Radius; }
	float GetHeight() const noexcept { return m_Height; }
	void SetRadius(float Radius) noexcept { m_Radius = Radius; }
	void SetHeight(float Height) noexcept { m_Height = Height; }
	bool SetLocalAxis(const DirectX::XMFLOAT3& Axis) noexcept;
	Pose GetPose() const noexcept { return { GetPosition(), m_Radius, m_Height }; }
	bool IsVertical() const noexcept { return m_LocalAxis.x == 0.0f && m_LocalAxis.z == 0.0f; }
	void SetVerticalSweep(const Pose& Begin) noexcept;
	void ClearVerticalSweep() noexcept { m_HasVerticalSweep = false; }
	bool IsVerticalSweepActive() const noexcept { return m_HasVerticalSweep && GetActive() && IsVertical() && m_SweepActivationId == GetActivationId(); }
	Pose GetMotionStart() const noexcept;
	bool SetMotionBreak(const Pose& Before, const Pose& After, float FrameFraction) noexcept;
	bool HasMotionBreak() const noexcept;
	float GetMotionBreakFraction() const noexcept { return m_MotionBreakFraction; }
	const Pose& GetBeforeMotionBreak() const noexcept { return m_BeforeMotionBreak; }
	const Pose& GetAfterMotionBreak() const noexcept { return m_AfterMotionBreak; }
	Pose GetMotionPose(float FrameFraction) const noexcept;
	bool CanReceiveSweep() const noexcept;
	void RecordPreviousPose() noexcept;
	float DistanceToSweepXZSq(const DirectX::XMFLOAT3& Position) const noexcept;
	bool SetSampledTrace(std::span<const SegmentSample> Samples) noexcept;
	void ClearSampledTrace() noexcept;
	bool HasSampledTrace() const noexcept { return m_HasSampledTrace; }
	bool IsSampledTracePending() const noexcept { return !m_SampledTraceConsumed && !GetSampledTrace().empty(); }
	std::span<const SegmentSample> GetSampledTrace() const noexcept;
	void SetActive(bool Active) noexcept
	{
		if (!Active) { ClearVerticalSweep(); ClearSampledTrace(); m_HasMotionBreak = false; }
		ColliderBase::SetActive(Active);
	}

	// カプセル中心線分の始点・終点をワールド座標で取得する(CollisionMathから使う).
	DirectX::XMVECTOR GetSegmentStart() const noexcept;
	DirectX::XMVECTOR GetSegmentEnd() const noexcept;

	// 始点・終点をsin/cos1回でまとめて取得する(判定関数側のホットパス用).
	void GetSegment(DirectX::XMVECTOR& Start, DirectX::XMVECTOR& End) const noexcept;

	float GetBoundRadius() const noexcept override;

	CollisionInfo CheckCollision(const ColliderBase& Other) const override;

protected:
	CollisionInfo DispatchCollision(const BoxCollider& Other) const override;
	CollisionInfo DispatchCollision(const CapsuleCollider& Other) const override;
	CollisionInfo DispatchCollision(const SphereCollider& Other) const override;

private:
	static bool IsFinitePose(const Pose& Value) noexcept;
	Pose m_SweepStart{};
	Pose m_PreviousPose{};
	Pose m_BeforeMotionBreak{}, m_AfterMotionBreak{};
	float m_MotionBreakFraction = 0.0f;
	std::uint32_t m_MotionBreakActivationId = 0;
	bool m_HasMotionBreak = false;
	std::uint32_t m_PreviousActivationId = 0;
	std::uint32_t m_SweepActivationId = 0;
	bool m_HasVerticalSweep = false;
	bool m_PreviousPoseRecorded = false;
	bool m_PreviousPoseValid = false;
	std::array<SegmentSample, MaximumTraceSamples> m_TraceSamples{};
	std::size_t m_TraceSampleCount = 0;
	std::uint32_t m_TraceActivationId = 0;
	bool m_HasSampledTrace = false;
	bool m_SampledTraceConsumed = false;
	DirectX::XMFLOAT3 m_LocalAxis{ 0.0f, 1.0f, 0.0f };
	float m_Radius = 0.5f; // カプセルの半径.
	float m_Height = 2.0f; // カプセルの全高(半球部分を含む. 中心線分の長さはHeight - 2*Radius).
};
