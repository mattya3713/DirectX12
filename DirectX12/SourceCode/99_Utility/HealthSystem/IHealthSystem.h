#pragma once

#include <functional>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : HPとダメージ通知のインターフェース.
**********************************************************************************/

class IHealthSystem
{
public:
	// 引数は要求されたダメージ量. HPの実減少量とは限らない.
	using DamageCallback = std::function<void(float)>;
	using DeathCallback = std::function<void()>;

public:
	virtual ~IHealthSystem() = default;

	// 最大HPの取得.
	virtual float GetMaxHP() const noexcept = 0;
	// 現在HPの取得.
	virtual float GetHP() const noexcept = 0;
	// 生存しているか.
	virtual bool IsAlive() const noexcept = 0;
	// ダメージを与える(内部でOnDamage/OnDeathコールバックを呼ぶ).
	virtual void ApplyDamage(float DamageAmount) = 0;

	// ダメージを受けた時のコールバックを設定する.
	virtual void SetOnDamage(DamageCallback Callback) = 0;
	// 死亡した瞬間(生存→死亡に変化した時)のコールバックを設定する.
	virtual void SetOnDeath(DeathCallback Callback) = 0;
};
