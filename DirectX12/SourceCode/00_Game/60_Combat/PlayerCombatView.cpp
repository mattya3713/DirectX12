#include "PlayerCombatView.h"

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"

// 初期化.
PlayerCombatView::PlayerCombatView(Player& Player) noexcept
	: m_pPlayer { &Player }
{
}

// パリィ成立時の位置と向きの補間を開始.
void PlayerCombatView::EnterParryReaction(const DirectX::XMFLOAT3& TargetPosition, float TargetYawDeg, float Duration) const noexcept
{
	m_pPlayer->EnterParryReaction(TargetPosition, TargetYawDeg, Duration);
}

// 位置の取得.
DirectX::XMFLOAT3 PlayerCombatView::GetPosition() const noexcept
{
	return m_pPlayer->GetPosition();
}

// カメラ構図用の実体球の取得.
DirectX::XMFLOAT4 PlayerCombatView::GetBodyFramingSphere() const noexcept
{
	return m_pPlayer->GetBodyFramingSphere();
}

// 演出用の高さ方向の拡大率の取得.
float PlayerCombatView::GetPresentationScaleY() const noexcept
{
	return m_pPlayer->GetTransform().Scale.y;
}
