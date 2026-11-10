#include "00_Game/40_Collision/00_Core/CollisionMath.h"
#include "00_Game/40_Collision/10_Sphere/SphereCollider.h"
#include "99_Utility/Transform/Transform.h"

#include <cmath>

int main()
{
    Transform a_transform{};
    Transform b_transform{};
    SphereCollider a{ &a_transform };
    SphereCollider b{ &b_transform };
    a.SetRadius(1.0f);
    b.SetRadius(0.5f);

    b_transform.Position = { 1.25f, 0.0f, 0.0f };
    const auto hit{ CollisionMath::TestSphereVsSphere(a, b) };
    if (!hit.IsHit || hit.SelfCollider != &a || hit.OtherCollider != &b) { return 1; }
    if (std::fabs(hit.PenetrationDepth - 0.25f) > 1e-5f || hit.Normal.x < 0.999f) { return 2; }

    b_transform.Position.x = 1.5f;
    if (!CollisionMath::TestSphereVsSphere(a, b).IsHit) { return 3; }
    b_transform.Position.x = 1.51f;
    if (CollisionMath::TestSphereVsSphere(a, b).IsHit) { return 4; }

    a.SetPositionOffset({ 3.0f, 0.0f, 4.0f });
    if (std::fabs(a.GetBoundRadius() - 6.0f) > 1e-5f) { return 5; }
    return 0;
}
