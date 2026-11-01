#include "CollisionDetector.h"

#include <algorithm>
#include <cmath>
#include <DirectXMath.h>

#include "00_Game/40_Collision/00_Core/ColliderBase.h"
#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"
#include "00_Game/40_Collision/00_Core/CollisionMath.h"

void CollisionDetector::ExecuteCollisionDetection()
{
	// 前フレームの情報をクリア.
	for (ColliderBase* p_collider : m_Colliders)
	{
		if (p_collider) { p_collider->ClearCollisionEvents(); }
	}

	// Broad Phase: 詳細判定は形状計算が重いので、まずXZ平面の外接球距離で弾く.
	// (コライダーはYaw回転のみだが高さ方向の分離は見ない. 弾き漏れ=保守的なので安全).
	struct Entry
	{
		ColliderBase* p_collider;
		float x;
		float z;
		float radius;
	};
	static std::vector<Entry> entries; // 再確保を避けるため使い回す(シングルスレッド専用).
	entries.clear();
	entries.reserve(m_Colliders.size());

	for (ColliderBase* p_collider : m_Colliders)
	{
		if (!p_collider || !p_collider->GetActive()) { continue; }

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

			const float dx = b.x - a.x;
			const float dz = b.z - a.z;
			const float reach = a.radius + b.radius;
			if (dx * dx + dz * dz > reach * reach) { continue; } // XZで分離 → 詳細判定不要.

			const CollisionInfo initial_info = a.p_collider->CheckCollision(*b.p_collider);
			if (!initial_info.IsHit) { continue; }
			const auto emit = [&](CollisionInfo info) {

			// Dispatch経由で視点が逆になる場合があるので、a→bに揃える.
			if (info.SelfCollider == b.p_collider && info.OtherCollider == a.p_collider)
			{
				const ColliderBase* p_temp = info.SelfCollider;
				info.SelfCollider = info.OtherCollider;
				info.OtherCollider = p_temp;
				const std::uint32_t self_id = info.SelfActivationId;
				info.SelfActivationId = info.AttackActivationId;
				info.AttackActivationId = self_id;

				DirectX::XMVECTOR v_normal = DirectX::XMLoadFloat3(&info.Normal);
				v_normal = DirectX::XMVectorNegate(v_normal);
				DirectX::XMStoreFloat3(&info.Normal, v_normal);
			}

			// Aへの情報(相手Bの攻撃力を持たせる).
			info.AttackAmount = b.p_collider->GetAttackAmount();
			if (info.AttackActivationId == 0) { info.AttackActivationId = b.p_collider->GetActivationId(); }
			if (info.SelfActivationId == 0) { info.SelfActivationId = a.p_collider->GetActivationId(); }
			a.p_collider->AddCollisionInfo(info);

			// Bへは法線を反転し、コライダーの左右を入れ替えた情報を渡す.
			CollisionInfo info_reverse = info;
			DirectX::XMVECTOR v_normal_reverse = DirectX::XMLoadFloat3(&info.Normal);
			v_normal_reverse = DirectX::XMVectorNegate(v_normal_reverse);
			DirectX::XMStoreFloat3(&info_reverse.Normal, v_normal_reverse);

			info_reverse.SelfCollider    = info.OtherCollider;
			info_reverse.OtherCollider    = info.SelfCollider;
			info_reverse.AttackAmount = a.p_collider->GetAttackAmount();
			info_reverse.AttackActivationId = info.SelfActivationId;
			info_reverse.SelfActivationId = info.AttackActivationId;

			b.p_collider->AddCollisionInfo(info_reverse);
			};
			emit(initial_info);
			const CapsuleCollider* p_trace = nullptr;
			const ColliderBase* p_receiver = nullptr;
			for (ColliderBase* p_candidate : {a.p_collider, b.p_collider})
			{
				if (p_candidate->GetShapeType() != ColliderBase::eShapeType::Capsule) { continue; }
				const auto* p_capsule = static_cast<const CapsuleCollider*>(p_candidate);
				if (p_capsule->IsSampledTracePending())
				{
					p_trace = p_capsule;
					p_receiver = p_candidate == a.p_collider ? b.p_collider : a.p_collider;
					break;
				}
			}
			if (!p_trace) { continue; }
			const std::uint32_t first_id = initial_info.SelfCollider == p_trace ? initial_info.SelfActivationId : initial_info.AttackActivationId;
			std::uint32_t previous_id = 0;
			for (const CapsuleCollider::SegmentSample& sample : p_trace->GetSampledTrace())
			{
				const std::uint32_t id = sample.SourceActivationId;
				if (id == 0 || id == previous_id) { continue; }
				previous_id = id;
				if (id == first_id) { continue; }
				const CollisionInfo extra = CollisionMath::TestSampledCapsuleActivation(*p_trace, *p_receiver, id);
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

void CollisionDetector::RegisterCollider(ColliderBase& Collider)
{
	m_Colliders.push_back(&Collider);
}

void CollisionDetector::UnregisterCollider(ColliderBase* pCollider)
{
	if (!pCollider) { return; }

	const auto it = std::remove(m_Colliders.begin(), m_Colliders.end(), pCollider);
	m_Colliders.erase(it, m_Colliders.end());
}
