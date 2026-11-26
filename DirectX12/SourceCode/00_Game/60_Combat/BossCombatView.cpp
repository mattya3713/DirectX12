#include "BossCombatView.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"

// 初期化.
BossCombatView::BossCombatView(Boss& Boss) noexcept
	: m_pBoss { &Boss }
{
}

// パリィ成立時のリアクションへ移る.
void BossCombatView::EnterParryReaction(const DirectX::XMFLOAT3& TargetPosition, float TargetYawDeg, float Duration,
	bool IsProjectile, const SwordParryImpact* pImpact) const
{
	m_pBoss->EnterParryReaction(TargetPosition, TargetYawDeg, Duration, IsProjectile, pImpact);
}

// 位置の取得.
DirectX::XMFLOAT3 BossCombatView::GetPosition() const noexcept
{
	return m_pBoss->GetPosition();
}

// カメラ構図用の実体球の取得.
DirectX::XMFLOAT4 BossCombatView::GetBodyFramingSphere() const noexcept
{
	return m_pBoss->GetBodyFramingSphere();
}
