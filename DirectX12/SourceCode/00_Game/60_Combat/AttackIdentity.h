#pragma once

#include "00_Game/40_Collision/00_Core/ColliderBase.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : 攻撃元と発動番号を識別する.
**********************************************************************************/
struct AttackIdentity final
{
	/**********************************************************
	* @brief     : 攻撃の識別情報を初期化する.
	* @param[in] : pSource 攻撃元の非所有参照.
	* @param[in] : Id      発動番号.
	**********************************************************/
	AttackIdentity(const ColliderBase* pSource = nullptr, std::uint32_t Id = 0) noexcept
		: Source       { pSource }
		, ActivationId { Id }
	{
	}

	/**********************************************************
	* @brief     : コライダーから攻撃の識別情報を作る.
	* @param[in] : Collider 攻撃コライダー.
	* @param[in] : Id       発動番号.
	* @return    : AttackIdentity 攻撃の識別情報.
	**********************************************************/
	static AttackIdentity From(const ColliderBase* Collider, std::uint32_t Id) noexcept
	{
		return { Collider ? Collider->GetAttackSource() : nullptr, Collider ? Id : 0 };
	}
	/**********************************************************
	* @brief     : 攻撃元と発動番号が一致するか確認する.
	* @param[in] : Collider 攻撃コライダー.
	* @param[in] : Id       発動番号.
	* @return    : bool 一致する場合はtrue.
	**********************************************************/
	bool Matches(const ColliderBase* Collider, std::uint32_t Id) const noexcept
	{
		return Source && Collider && ActivationId != 0 && ActivationId == Id && Source == Collider->GetAttackSource();
	}
	/**********************************************************
	* @brief     : 攻撃元と発動番号の範囲が一致するか確認する.
	* @param[in] : Collider 攻撃コライダー.
	* @param[in] : Id       比較する発動番号.
	* @param[in] : LatestId 範囲の末尾の発動番号.
	* @return    : bool 一致する場合はtrue.
	**********************************************************/
	bool MatchesThrough(const ColliderBase* Collider, std::uint32_t Id, std::uint32_t LatestId) const noexcept
	{
		return Source && Collider && ActivationId != 0 && Id >= ActivationId && Id <= LatestId &&
			Source == Collider->GetAttackSource();
	}

	const ColliderBase* Source;  // 攻撃元の非所有参照.
	std::uint32_t ActivationId; // 攻撃の発動番号.
};
