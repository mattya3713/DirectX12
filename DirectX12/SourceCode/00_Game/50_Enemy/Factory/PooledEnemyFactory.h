#pragma once

#include <memory>
#include <string>

#include "00_Game/00_Scene/Level/LevelData.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/10_Enemy/Enemy.h"
#include "00_Game/50_Enemy/Definition/EnemyDefinitionCatalog.h"
#include "99_Utility/ObjectPool/ReusableSlotPool.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 敵を生成し、返却された個体を再利用する.
* @pattern   : Factory, Object Pool.
**********************************************************************************/

class PooledEnemyFactory final
{
public:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : 敵プールの利用状況を保持する.
	**********************************************************************************/
	struct Stats final
	{
		/**********************************************************
		* @brief     : 利用状況を初期化する.
		* @param[in] : CreatedCount  累積生成数.
		* @param[in] : ReusedCount   累積再利用数.
		* @param[in] : ActiveCount   使用中の数.
		* @param[in] : ReturnedCount 累積返却数.
		**********************************************************/
		Stats(size_t CreatedCount = 0, size_t ReusedCount = 0, size_t ActiveCount = 0, size_t ReturnedCount = 0) noexcept
			: Created  { CreatedCount }
			, Reused   { ReusedCount }
			, Active   { ActiveCount }
			, Returned { ReturnedCount }
		{
		}

		size_t Created;  // 累積新規生成数.
		size_t Reused;   // 累積再利用数.
		size_t Active;   // 現在使用中の数.
		size_t Returned; // 累積返却数.
	};

public:
	/**********************************************************
	* @brief     : 敵の生成元を初期化する.
	* @param[in] : Catalog   敵の定義一覧.
	* @param[in] : MaxActive 同時に使用できる敵の上限.
	**********************************************************/
	explicit PooledEnemyFactory(const EnemyDefinitionCatalog& Catalog, size_t MaxActive = 32) noexcept
		: m_Catalog { Catalog }
		, m_Pool    { MaxActive }
	{
	}

	// カタログを非所有参照するため、一時オブジェクトからは構築しない.
	PooledEnemyFactory(const EnemyDefinitionCatalog&&, size_t MaxActive = 32) = delete;
	PooledEnemyFactory(EnemyDefinitionCatalog&&, size_t MaxActive = 32)       = delete;

	PooledEnemyFactory(const PooledEnemyFactory&)            = delete;
	PooledEnemyFactory& operator=(const PooledEnemyFactory&) = delete;

	/**********************************************************
	* @brief     : 定義IDから敵を生成または再利用する.
	* @param[in] : DefinitionId   敵の定義ID.
	* @param[in] : SpawnTransform 出現位置と姿勢.
	* @return    : Enemy* 生成した敵. 定義が無効または容量超過の場合はnullptr.
	**********************************************************/
	Enemy* Spawn(const std::string& DefinitionId, const Transform& SpawnTransform)
	{
		const EnemyDefinition* p_definition{ m_Catalog.Find(DefinitionId) };
		if (!p_definition || !p_definition->IsValid()) { return nullptr; }
		if (!m_Pool.HasFreeCapacity()) { return nullptr; }

		// 初期化に失敗しても、確保せずにプールへ戻せるようにする.
		m_Pool.PrepareReturn();
		Enemy* p_enemy{ m_Pool.Acquire([&]() {
			return std::make_unique<Enemy>();
		}) };
		if (!p_enemy) { return nullptr; }

		try {
			Reinitialize(*p_enemy, *p_definition, SpawnTransform);
		}
		catch (...) {
			p_enemy->SetAttackColliderActive(false);
			p_enemy->SetDamageColliderActive(false);
			p_enemy->SetBodyColliderActive(false);
			m_Pool.Return(p_enemy);
			throw;
		}
		return p_enemy;
	}

	// 敵を返却し、コライダーを無効化する. 返却できた場合はポインタをnullptrにする.
	bool Return(Enemy*& pEnemy)
	{
		if (!m_Pool.Return(pEnemy)) { return false; }

		// 返却中はすべてのコライダーを無効化する.
		pEnemy->SetAttackColliderActive(false);
		pEnemy->SetDamageColliderActive(false);
		pEnemy->SetBodyColliderActive(false);

		pEnemy = nullptr;
		return true;
	}

	// 利用状況の設定.
	Stats GetStats() const noexcept
	{
		return { m_Pool.CreatedCount(), m_Pool.ReusedCount(), m_Pool.ActiveCount(), m_Pool.ReturnedCount() };
	}

private:
	/**********************************************************
	* @brief         : 再利用する敵を初期状態に戻す.
	* @param[in,out] : Target         再利用する敵.
	* @param[in]     : Definition     適用する敵の定義.
	* @param[in]     : SpawnTransform 出現位置と姿勢.
	**********************************************************/
	void Reinitialize(Enemy& Target, const EnemyDefinition& Definition, const Transform& SpawnTransform)
	{
		// 定義適用(移動速度・最大HP+現在HPリセット).
		Target.ApplyTuning(Definition.MoveSpeed, Definition.MaxHP);

		// Collider状態を構築直後へ戻す(攻撃無効・被弾有効・実体有効.
		// 返却時に全無効化されるため、再利用時にここで復帰させる).
		Target.SetAttackColliderActive(false);
		Target.SetDamageColliderActive(true);
		Target.SetBodyColliderActive(true);

		// 同一スイング重複ヒット履歴の消去(前個体の攻撃判定を引き継がない).
		Target.ClearHitHistory(CharacterAccess::ReuseKey{});

		// State初期化(Idleへ戻す. Enter内でクリップ/ポーズが設定される).
		Target.ChangeState(EnemyState::eID::Idle);

		// Transform設定.
		Target.SetTransform(SpawnTransform);
	}

private:
	const EnemyDefinitionCatalog& m_Catalog; // 敵の定義一覧(非所有).
	ReusableSlotPool<Enemy>        m_Pool;    // 敵の再利用プール.
};
