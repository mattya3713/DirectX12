#include "00_Game/40_Collision/00_Box/BoxCollider.h"
#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"
#include "00_Game/40_Collision/00_Core/CollisionMath.h"
#include "00_Game/40_Collision/10_Sphere/SphereCollider.h"
#include "99_Utility/Transform/Transform.h"
#include <cmath>

int main()
{
    Transform box_transform{};
    Transform capsule_transform{};
    BoxCollider box{ &box_transform };
    CapsuleCollider capsule{ &capsule_transform };
    box.SetSize({ 2.0f, 2.0f, 2.0f });
    capsule.SetRadius(0.5f);
    capsule.SetHeight(2.0f);
    capsule_transform.Position = { 0.0f, 1.75f, 0.0f };
    if (!CollisionMath::TestBoxVsCapsule(box, capsule).IsHit) { return 1; }
    capsule_transform.Position = { 0.0f, 2.25f, 0.0f };
    if (CollisionMath::TestBoxVsCapsule(box, capsule).IsHit) { return 2; }
    capsule_transform.Position = { 1.45f, 1.8f, 0.0f };
    if (CollisionMath::TestBoxVsCapsule(box, capsule).IsHit) { return 3; }
    capsule_transform.Position = { 0.0f, -1.75f, 0.0f };
    if (!CollisionMath::TestBoxVsCapsule(box, capsule).IsHit) { return 4; }
    capsule_transform.Position = { 1.4f, 0.0f, 0.0f };
    if (!CollisionMath::TestBoxVsCapsule(box, capsule).IsHit) { return 5; }

    // Yaw回転後も箱の軸が直交し、単位長を保つ.
    box_transform.Rotation.y = DirectX::XM_PIDIV2;
    const auto axis_x{ box.GetLocalAxisX() };
    const auto axis_z{ box.GetLocalAxisZ() };
    if (std::fabs(DirectX::XMVectorGetX(axis_x)) > 1e-5f ||
        std::fabs(DirectX::XMVectorGetZ(axis_x) + 1.0f) > 1e-5f ||
        std::fabs(DirectX::XMVectorGetX(axis_z) - 1.0f) > 1e-5f ||
        std::fabs(DirectX::XMVectorGetZ(axis_z)) > 1e-5f) { return 6; }
    if (std::fabs(DirectX::XMVectorGetX(DirectX::XMVector3Dot(axis_x, axis_z))) > 1e-5f) { return 7; }

    // 長方形の長辺が回転後のZ方向にも接触する.
    box.SetSize({ 4.0f, 2.0f, 2.0f });
    capsule_transform.Position = { 0.0f, 0.0f, 2.4f };
    if (!CollisionMath::TestBoxVsCapsule(box, capsule).IsHit) { return 10; }
    capsule_transform.Position.z = 2.6f;
    if (CollisionMath::TestBoxVsCapsule(box, capsule).IsHit) { return 11; }

    // 球でも回転後の面に接触し、箱の上端より離れれば当たらない.
    Transform sphere_transform{};
    SphereCollider sphere{ &sphere_transform };
    sphere.SetRadius(0.5f);
    box_transform.Position = { 0.0f, 2.0f, 0.0f };
    sphere_transform.Position = { 0.0f, 3.0f, 2.25f };
    const auto sphere_hit{ CollisionMath::TestBoxVsSphere(box, sphere) };
    if (!sphere_hit.IsHit || sphere_hit.SelfCollider != &box || sphere_hit.OtherCollider != &sphere) { return 12; }
    if (std::fabs(sphere_hit.ContactPoint.y - 3.0f) > 1e-5f ||
        std::fabs(sphere_hit.ContactPoint.z - 2.0f) > 1e-5f ||
        std::fabs(sphere_hit.PenetrationDepth - 0.25f) > 1e-5f || sphere_hit.Normal.z < 0.999f) { return 13; }
    sphere_transform.Position.y = 3.5f;
    if (CollisionMath::TestBoxVsSphere(box, sphere).IsHit) { return 14; }

    box.SetSize({ 2.0f, 2.0f, 2.0f });

    // 外接球半径は箱の半対角線と位置オフセットの長さを含む.
    if (std::fabs(box.GetBoundRadius() - std::sqrt(3.0f)) > 1e-5f) { return 8; }
    box.SetPositionOffset({ 3.0f, 0.0f, 4.0f });
    if (std::fabs(box.GetBoundRadius() - (std::sqrt(3.0f) + 5.0f)) > 1e-5f) { return 9; }

    // 球状の武器軌跡は、受け手が通過した場合だけ当たる.
    Transform weapon_transform{}, receiver_transform{};
    CapsuleCollider weapon{ &weapon_transform }, receiver{ &receiver_transform };
    receiver_transform.Position.x = -5.0f;
    const auto before = receiver.GetPose();
    receiver.RecordPreviousPose();
    receiver_transform.Position.x = 5.0f;
    const auto after = receiver.GetPose();
    weapon.SetActive(false);
    weapon.SetActive(true);
    const auto activation_id = weapon.GetActivationId();
    const DirectX::XMFLOAT3 origin{};
    const CapsuleCollider::SegmentSample samples[]{
        { origin, origin, 0.25f, 0.0f, activation_id, false },
        { origin, origin, 0.25f, 1.0f, activation_id, true },
    };
    if (!weapon.SetSampledTrace(samples)) { return 15; }
    const auto linear_hit = CollisionMath::TestCapsuleVsCapsule(weapon, receiver);
    if (!linear_hit.IsHit || linear_hit.SelfCollider != &weapon ||
        linear_hit.OtherCollider != &receiver || linear_hit.SelfActivationId != activation_id) { return 16; }

    // 瞬間移動の前後をまたぐ区間には攻撃が当たらない.
    if (!receiver.SetMotionBreak(before, after, 0.5f) ||
        CollisionMath::TestCapsuleVsCapsule(weapon, receiver).IsHit) { return 17; }

    // 次フレームには消費済みの武器軌跡を再送しない.
    weapon.RecordPreviousPose();
    if (weapon.IsSampledTracePending() ||
        CollisionMath::TestCapsuleVsCapsule(weapon, receiver).IsHit) { return 18; }

    return 0;
}
