#pragma once

#include <memory>
#include <string>

#include "00_Game/50_Enemy/Definition/EnemyDefinitionCatalog.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/10_Enemy/Enemy.h"
#include "99_Utility/Transform/Transform.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 敵生成に使う定義と初期Transform.
**********************************************************************************/
struct EnemySpawnRequest final
{
	EnemySpawnRequest() noexcept
		: Definition		{ nullptr }
		, InitialTransform	{ }
	{
	}

	const EnemyDefinition* Definition;       // カタログ内の定義への非所有参照.
	Transform              InitialTransform; // スポーン時のTransform.

	// 要求として成立しているか.
	bool IsValid() const noexcept { return Definition != nullptr && Definition->IsValid(); }
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 敵定義からEnemyを生成する.
*            : 生成元カタログを非所有参照する.
*            : カタログの破棄・再読込で生成要求の定義参照は無効になり得る.
* @pattern   : Factory.
**********************************************************************************/
class EnemyFactory final
{
public:
	explicit EnemyFactory(const EnemyDefinitionCatalog& Catalog) noexcept
		: m_Catalog{ Catalog }
	{
	}

	// カタログを非所有参照するため、一時オブジェクトからは構築しない.
	explicit EnemyFactory(const EnemyDefinitionCatalog&&) noexcept = delete;
	explicit EnemyFactory(EnemyDefinitionCatalog&&) noexcept       = delete;

	EnemyFactory(const EnemyFactory&)            = delete;
	EnemyFactory& operator=(const EnemyFactory&) = delete;

	/**********************************************************
	* @brief         : 敵定義から生成要求を組み立てる.
	* @param[in]     : DefinitionId 敵定義のID.
	* @param[in,out] : OutRequest   定義を設定する要求. Transformは維持する.
	* @return        : bool         定義が有効ならtrue.
	**********************************************************/
	bool TryBuildRequest(const std::string& DefinitionId, EnemySpawnRequest& OutRequest) const noexcept
	{
		const EnemyDefinition* cp_definition = m_Catalog.Find(DefinitionId);
		if (!cp_definition || !cp_definition->IsValid()) { return false; }

		OutRequest.Definition = cp_definition;
		return true;
	}

	// 要求からEnemyを生成する(未知ID・不正要求はnullptr. 定義適用→Transformの順で初期化).
	std::unique_ptr<Enemy> Create(const EnemySpawnRequest& Request) const
	{
		if (!Request.IsValid()) { return nullptr; }

		// 構築時にコライダー登録とIdleステート初期化を行う.
		auto enemy = std::make_unique<Enemy>();

		// 定義適用(移動速度・最大HP).
		enemy->ApplyTuning(Request.Definition->MoveSpeed, Request.Definition->MaxHP);

		// Transform設定.
		enemy->SetTransform(Request.InitialTransform);

		return enemy;
	}

private:
	const EnemyDefinitionCatalog& m_Catalog; // 敵定義の参照先.
};
