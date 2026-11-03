#include "00_Game/40_Collision/00_Box/BoxCollider.h"
#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"
#include "00_Game/40_Collision/00_Core/CollisionMath.h"
#include "99_Utility/Transform/Transform.h"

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
    return 0;
}