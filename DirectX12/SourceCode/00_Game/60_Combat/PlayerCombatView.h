#pragma once

#include <DirectXMath.h>

class Player;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/13.
* @brief     : 戦闘演出に必要なPlayerの操作を公開する非所有View.
**********************************************************************************/

class PlayerCombatView final
{
public:
	explicit PlayerCombatView(Player& Player) noexcept;
	~PlayerCombatView() = default;

	/**********************************************************
	* @brief     : パリィ成立時の補間先と時間を設定する.
	* @param[in] : TargetPosition 移動先.
	* @param[in] : TargetYawDeg   移動後の向き(度).
	* @param[in] : Duration       補間時間(秒).
	**********************************************************/
	void EnterParryReaction(const DirectX::XMFLOAT3& TargetPosition, float TargetYawDeg, float Duration) const noexcept;

	// 位置の設定.
	DirectX::XMFLOAT3 GetPosition() const noexcept;

	// カメラ構図用の実体球の設定.
	DirectX::XMFLOAT4 GetBodyFramingSphere() const noexcept;
	// 演出用の高さ方向の拡大率の設定.
	float GetPresentationScaleY() const noexcept;

private:
	Player* m_pPlayer; // 非所有.
};
