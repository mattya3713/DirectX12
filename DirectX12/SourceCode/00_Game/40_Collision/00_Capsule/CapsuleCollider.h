#pragma once

#include <array>
#include <span>

#include "00_Game/40_Collision/00_Core/ColliderBase.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/11.
* @brief     : カプセルの形状・移動軌跡・衝突判定.
* @pattern   : Visitor(二重ディスパッチ).
**********************************************************************************/

class CapsuleCollider final : public ColliderBase
{
public:
	static constexpr std::size_t MAXIMUM_TRACE_SAMPLES = 64;

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : カプセルの位置と形状.
	**********************************************************************************/
	struct Pose final
	{
		DirectX::XMFLOAT3 Center {}; // 中心位置.
		float Radius = 0.0f;         // 半径.
		float Height = 0.0f;         // 両端の半球を含む全高.
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : フレーム内の判定軌跡の一地点.
	**********************************************************************************/
	struct SegmentSample final
	{
		DirectX::XMFLOAT3 Start {};               // 線分の始点.
		DirectX::XMFLOAT3 End {};                 // 線分の終点.
		float Radius = 0.0f;                      // 半径.
		float FrameFraction = 1.0f;               // フレーム内の位置(0〜1).
		std::uint32_t SourceActivationId = 0;     // 元の攻撃判定の有効化ID.
		bool SweepSphereFromPrevious = false;     // 前の地点から球を連続移動させるか.
		float BossAttack1ClipSeconds = -1.0f;     // 通常斬撃のクリップ時刻(対象外は負).
		DirectX::XMFLOAT3 ParryBladePoint {};     // 刀身の実測表面を追う点.
	};

public:
	explicit CapsuleCollider(const Transform* pOwnerTransform) noexcept;
	~CapsuleCollider() override = default;

	// 相手との衝突を判定.
	CollisionInfo CheckCollision(const ColliderBase& Other) const override;

	void ClearVerticalSweep() noexcept { m_IsVerticalSweepSet = false; }
	void ClearSampledTrace() noexcept;

	// 次フレームの補間用に現在の姿勢を記録.
	void RecordPreviousPose() noexcept;

	// 今の有効化で移動軌跡を受け取れるか.
	bool CanReceiveSweep() const noexcept;

	// 軌跡との水平距離の2乗を算出.
	float DistanceToSweepXZSq(const DirectX::XMFLOAT3& Position) const noexcept;

	/**********************************************************
	* @brief     : 瞬間移動の前後を分けて記録.
	* @param[in] : Before        消失直前の姿勢.
	* @param[in] : After         再出現直後の姿勢.
	* @param[in] : FrameFraction フレーム内の切り替わり位置(0〜1).
	* @return    : bool 記録できたらtrue.
	**********************************************************/
	bool SetMotionBreak(const Pose& Before, const Pose& After, float FrameFraction) noexcept;

	/**********************************************************
	* @brief     : 今フレームの判定軌跡を登録.
	* @param[in] : Samples 時間順の線分列. 空や上限超過は不可.
	* @return    : bool 登録できたらtrue. 不正な要求でも通常姿勢の判定には戻さない.
	**********************************************************/
	bool SetSampledTrace(std::span<const SegmentSample> Samples) noexcept;

	// 形状種別の設定.
	eShapeType GetShapeType() const noexcept override { return eShapeType::Capsule; }

	// 半径の設定.
	float GetRadius() const noexcept { return m_Radius; }
	void SetRadius(float Radius) noexcept { m_Radius = Radius; }

	// 全高の設定. 両端の半球を含む.
	float GetHeight() const noexcept { return m_Height; }
	void SetHeight(float Height) noexcept { m_Height = Height; }

	// ローカル軸を正規化して設定. 不正な軸ならfalse.
	bool SetLocalAxis(const DirectX::XMFLOAT3& Axis) noexcept;

	// 現在の姿勢の設定.
	Pose GetPose() const noexcept { return { GetPosition(), m_Radius, m_Height }; }

	// 軸が垂直か.
	bool IsVertical() const noexcept { return m_LocalAxis.x == 0.0f && m_LocalAxis.z == 0.0f; }

	// 垂直移動の軌跡の設定.
	bool IsVerticalSweepActive() const noexcept { return m_IsVerticalSweepSet && IsActive() && IsVertical() && m_SweepActivationId == GetActivationId(); }
	void SetVerticalSweep(const Pose& Begin) noexcept;

	// 補間開始姿勢の設定.
	Pose GetMotionStart() const noexcept;

	// 瞬間移動の切れ目が有効か.
	bool IsMotionBreakSet() const noexcept;

	// 瞬間移動の切り替わり位置の設定.
	float GetMotionBreakFraction() const noexcept { return m_MotionBreakFraction; }

	// 消失直前の姿勢の設定.
	const Pose& GetBeforeMotionBreak() const noexcept { return m_BeforeMotionBreak; }

	// 再出現直後の姿勢の設定.
	const Pose& GetAfterMotionBreak() const noexcept { return m_AfterMotionBreak; }

	// フレーム内の補間姿勢の設定. 瞬間移動の切れ目は補間しない.
	Pose GetMotionPose(float FrameFraction) const noexcept;

	// サンプル軌跡の登録状態の設定.
	bool IsSampledTraceSet() const noexcept { return m_IsSampledTraceSet; }

	// 未処理のサンプル軌跡があるか.
	bool IsSampledTracePending() const noexcept { return !m_IsSampledTraceConsumed && !GetSampledTrace().empty(); }

	// サンプル軌跡の設定. 固定長バッファへの非所有参照.
	std::span<const SegmentSample> GetSampledTrace() const noexcept;

	// 有効状態の設定. 無効化時は保持した軌跡も破棄.
	void SetActive(bool Active) noexcept
	{
		if (!Active) { ClearVerticalSweep(); ClearSampledTrace(); m_IsMotionBreakSet = false; }
		ColliderBase::SetActive(Active);
	}

	// 中心線分の始点の設定.
	DirectX::XMVECTOR GetSegmentStart() const noexcept;

	// 中心線分の終点の設定.
	DirectX::XMVECTOR GetSegmentEnd() const noexcept;

	/**********************************************************
	* @brief     : 中心線分の両端をワールド座標で算出.
	* @param[out]: OutStart 始点の出力先.
	* @param[out]: OutEnd   終点の出力先.
	**********************************************************/
	void GetSegment(DirectX::XMVECTOR& OutStart, DirectX::XMVECTOR& OutEnd) const noexcept;

	// 軌跡を含む外接球半径の設定.
	float GetBoundRadius() const noexcept override;

protected:
	// 箱との衝突を判定.
	CollisionInfo DispatchCollision(const BoxCollider& Other) const override;

	// カプセル同士の衝突を判定.
	CollisionInfo DispatchCollision(const CapsuleCollider& Other) const override;

	// 球との衝突を判定.
	CollisionInfo DispatchCollision(const SphereCollider& Other) const override;

private:
	// 姿勢が有限値か. 半径・高さは0以上.
	static bool IsFinitePose(const Pose& Value) noexcept;

private:
	Pose m_SweepStart;        // 垂直移動の開始姿勢.
	Pose m_PreviousPose;      // 前フレームの姿勢.
	Pose m_BeforeMotionBreak; // 消失直前の姿勢.
	Pose m_AfterMotionBreak;  // 再出現直後の姿勢.

	float         m_MotionBreakFraction;     // フレーム内の瞬間移動位置(0〜1).
	std::uint32_t m_MotionBreakActivationId; // 瞬間移動を記録した攻撃ID.
	bool          m_IsMotionBreakSet;        // 瞬間移動を記録済みか.
	std::uint32_t m_PreviousActivationId;    // 前フレームの攻撃ID.
	std::uint32_t m_SweepActivationId;       // 垂直移動を記録した攻撃ID.
	bool          m_IsVerticalSweepSet;      // 垂直移動を記録済みか.
	bool          m_IsPreviousPoseRecorded;  // 前フレームの記録があるか.
	bool          m_IsPreviousPoseValid;     // 前フレームの姿勢が有効か.

	std::array<SegmentSample, MAXIMUM_TRACE_SAMPLES> m_TraceSamples; // 判定軌跡の固定長バッファ.

	std::size_t   m_TraceSampleCount;       // 軌跡の要素数.
	std::uint32_t m_TraceActivationId;      // 軌跡を記録した攻撃ID.
	bool          m_IsSampledTraceSet;      // 軌跡が要求されたか. 不正な要求でもtrueを保つ.
	bool          m_IsSampledTraceConsumed; // 全ペアの衝突判定へ軌跡を渡し終えたか.

	DirectX::XMFLOAT3 m_LocalAxis; // カプセルのローカル軸(正規化済み).

	float m_Radius; // カプセルの半径.
	float m_Height; // 半球を含む全高.
};
