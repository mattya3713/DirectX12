#include "CollisionDetector.h"

#include <algorithm>
#include <cmath>

#include <DirectXMath.h>

#include "00_Game/40_Collision/00_Core/ColliderBase.h"
#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"
#include "00_Game/40_Collision/00_Core/CollisionMath.h"

// 初期化.
CollisionDetector::CollisionDetector() noexcept
	: m_Colliders	{}
{
}

// 衝突結果を更新して次の姿勢を記録.
void CollisionDetector::ExecuteCollisionDetection()
{
	// 前フレームの情報をクリア.
	for (ColliderBase* p_collider : m_Colliders)
	{
		if (p_collider) { p_collider->ClearCollisionEvents(); }
	}

	// 広域判定では高さを使わず、水平距離で離れたペアだけ弾く.
	struct Entry
	{
		ColliderBase* Collider; // 判定(非所有).
		float X;               // 中心のX座標.
		float Z;               // 中心のZ座標.
		float Radius;          // 外接球半径.
	};
	static std::vector<Entry> entries{}; // 再確保を避けるため使い回す(シングルスレッド専用).
	entries.clear();
	entries.reserve(m_Colliders.size());

	for (ColliderBase* p_collider : m_Colliders)
	{
		if (!p_collider || !p_collider->IsActive()) { continue; }

		const DirectX::XMFLOAT3 position = p_collider->GetPosition();
		entries.push_back({ p_collider, position.x, position.z, p_collider->GetBoundRadius() });
	}

	const size_t entry_count = entries.size();
	for (size_t i = 0; i < entry_count; ++i)
	{
		const Entry& a = entries[i];
		for (size_t j = i + 1; j < entry_count; ++j)
		{
			const Entry& b = entries[j];

			const float dx = b.X - a.X;
			const float dz = b.Z - a.Z;
			const float reach = a.Radius + b.Radius;
			if (dx * dx + dz * dz > reach * reach) { continue; } // XZで分離 → 詳細判定不要.

			const CollisionInfo initial_info = a.Collider->CheckCollision(*b.Collider);
			if (!initial_info.IsHit) { continue; }
			const auto emit = [&](CollisionInfo Info) {

				// Dispatch経由で視点が逆になる場合があるので、a→bに揃える.
				if (Info.SelfCollider == b.Collider && Info.OtherCollider == a.Collider)
				{
					const ColliderBase* cp_temp = Info.SelfCollider;
					Info.SelfCollider = Info.OtherCollider;
					Info.OtherCollider = cp_temp;
					const std::uint32_t self_id = Info.SelfActivationId;
					Info.SelfActivationId = Info.AttackActivationId;
					Info.AttackActivationId = self_id;

					DirectX::XMVECTOR v_normal = DirectX::XMLoadFloat3(&Info.Normal);
					v_normal = DirectX::XMVectorNegate(v_normal);
					DirectX::XMStoreFloat3(&Info.Normal, v_normal);
				}

				// Aへの情報(相手Bの攻撃力を持たせる).
				Info.AttackAmount = b.Collider->GetAttackAmount();
				if (Info.AttackActivationId == 0) { Info.AttackActivationId = b.Collider->GetActivationId(); }
				if (Info.SelfActivationId == 0) { Info.SelfActivationId = a.Collider->GetActivationId(); }
				a.Collider->AddCollisionInfo(Info);

				// Bへは法線を反転し、コライダーの左右を入れ替えた情報を渡す.
				CollisionInfo info_reverse = Info;
				DirectX::XMVECTOR v_normal_reverse = DirectX::XMLoadFloat3(&Info.Normal);
				v_normal_reverse = DirectX::XMVectorNegate(v_normal_reverse);
				DirectX::XMStoreFloat3(&info_reverse.Normal, v_normal_reverse);

				info_reverse.SelfCollider    = Info.OtherCollider;
				info_reverse.OtherCollider    = Info.SelfCollider;
				info_reverse.AttackAmount = a.Collider->GetAttackAmount();
				info_reverse.AttackActivationId = Info.SelfActivationId;
				info_reverse.SelfActivationId = Info.AttackActivationId;

				b.Collider->AddCollisionInfo(info_reverse);
			};
			emit(initial_info);
			const CapsuleCollider* cp_trace = nullptr;
			const ColliderBase* cp_receiver = nullptr;
			for (ColliderBase* p_candidate : {a.Collider, b.Collider})
			{
				if (p_candidate->GetShapeType() != ColliderBase::eShapeType::Capsule) { continue; }
				const auto* cp_capsule = static_cast<const CapsuleCollider*>(p_candidate);
				if (cp_capsule->IsSampledTracePending())
				{
					cp_trace = cp_capsule;
					cp_receiver = p_candidate == a.Collider ? b.Collider : a.Collider;
					break;
				}
			}
			if (!cp_trace) { continue; }
			const std::uint32_t first_id = initial_info.SelfCollider == cp_trace ? initial_info.SelfActivationId : initial_info.AttackActivationId;
			std::uint32_t previous_id = 0;
			for (const CapsuleCollider::SegmentSample& sample : cp_trace->GetSampledTrace())
			{
				const std::uint32_t id = sample.SourceActivationId;
				if (id == 0 || id == previous_id) { continue; }
				previous_id = id;
				if (id == first_id) { continue; }
				const CollisionInfo extra = CollisionMath::TestSampledCapsuleActivation(*cp_trace, *cp_receiver, id);
				if (extra.IsHit) { emit(extra); }
			}
		}
	}
	// 全ペアを見終わってから、次の判定用の姿勢を確定する.
	for (ColliderBase* p_collider : m_Colliders)
	{
		if (p_collider && p_collider->GetShapeType() == ColliderBase::eShapeType::Capsule)
		{
			static_cast<CapsuleCollider*>(p_collider)->RecordPreviousPose();
		}
	}
}

// 判定を登録.
void CollisionDetector::RegisterCollider(ColliderBase& Collider)
{
	m_Colliders.push_back(&Collider);
}

// 判定の登録を解除.
void CollisionDetector::UnregisterCollider(ColliderBase* pCollider) noexcept
{
	if (!pCollider) { return; }

	const auto it = std::remove(m_Colliders.begin(), m_Colliders.end(), pCollider);
	m_Colliders.erase(it, m_Colliders.end());
}
