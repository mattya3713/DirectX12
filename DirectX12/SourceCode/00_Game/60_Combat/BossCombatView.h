#pragma once

#include <DirectXMath.h>

class Boss;
struct SwordParryImpact;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/13.
* @brief     : 戦闘演出に必要なBossの操作を公開する非所有View.
**********************************************************************************/

class BossCombatView final
{
public:
	explicit BossCombatView(Boss& Boss) noexcept;
	~BossCombatView() = default;

	/**********************************************************
	* @brief     : パリィ成立時のリアクションへ移る.
	* @param[in] : TargetPosition 移動先.
	* @param[in] : TargetYawDeg   移動後の向き(度).
	* @param[in] : Duration       補間時間(秒).
	* @param[in] : IsProjectile   飛び道具のパリィか.
	* @param[in] : pImpact        刀の接触情報(ある場合).
	**********************************************************/
	void EnterParryReaction(const DirectX::XMFLOAT3& TargetPosition, float TargetYawDeg, float Duration,
		bool IsProjectile = false, const SwordParryImpact* pImpact = nullptr) const;

	// 位置の設定.
	DirectX::XMFLOAT3 GetPosition() const noexcept;

	// カメラ構図用の実体球の設定.
	DirectX::XMFLOAT4 GetBodyFramingSphere() const noexcept;

private:
	Boss* m_pBoss; // 非所有.
};
