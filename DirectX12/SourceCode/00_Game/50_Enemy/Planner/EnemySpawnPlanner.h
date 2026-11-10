#pragma once

#include <cmath>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include "00_Game/00_Scene/Level/LevelData.h"
#include "00_Game/50_Enemy/Definition/EnemyDefinitionCatalog.h"
#include "99_Utility/Transform/Transform.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 生成予定の敵定義と配置を保持する.
**********************************************************************************/
struct EnemySpawnPlanEntry final
{
	EnemySpawnPlanEntry()
		: Definition	{ nullptr }
		, Transform		{ }
		, InstanceName	{ }
		, SourceIndex	{ 0 }
	{
	}

	const EnemyDefinition* Definition;           // カタログ内の定義への非所有参照.
	Transform              Transform;            // スポーン時のTransform.
	std::string            InstanceName;         // デバッグ表示用(空可).
	size_t                 SourceIndex;          // 元Level配列での位置.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 除外されたスポーンと理由を保持する.
**********************************************************************************/
struct EnemySpawnIssue final
{
	/**********************************************************
	* @brief     : 除外情報を初期化する.
	* @param[in] : Index      元の配置番号.
	* @param[in] : Id         敵定義のID.
	* @param[in] : ReasonText 除外理由.
	**********************************************************/
	EnemySpawnIssue(size_t Index = 0, std::string Id = {}, std::string ReasonText = {})
		: SourceIndex	{ Index }
		, DefinitionId	{ std::move(Id) }
		, Reason		{ std::move(ReasonText) }
	{
	}

	size_t      SourceIndex;  // 元の配置番号.
	std::string DefinitionId; // 敵定義のID.
	std::string Reason; // "unknown_definition" / "invalid_transform" / "duplicate_instance_name".
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 敵の生成予定と除外情報を保持する.
**********************************************************************************/
struct EnemySpawnPlan final
{
	EnemySpawnPlan()
		: Entries { }
		, Issues  { }
	{
	}

	std::vector<EnemySpawnPlanEntry> Entries; // 生成可能なスポーン(Level順序を保持).
	std::vector<EnemySpawnIssue>     Issues;  // 除外されたスポーンと理由.

	// 生成予定が空か.
	bool Empty() const noexcept { return Entries.empty(); }
	// 生成予定数の取得.
	size_t Count() const noexcept { return Entries.size(); }
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : レベルの敵配置から生成計画を作る.
*            : カタログを非所有参照し、生成計画もカタログ内の定義を参照する.
*            : カタログの破棄・再読込で生成計画の定義参照は無効になり得る.
**********************************************************************************/
class EnemySpawnPlanner final
{
public:
	explicit EnemySpawnPlanner(const EnemyDefinitionCatalog& Catalog) noexcept
		: m_Catalog{ Catalog }
	{
	}

	// 非所有参照を保持するため一時Catalogからの構築は禁止.
	EnemySpawnPlanner(EnemyDefinitionCatalog&&)            = delete;
	EnemySpawnPlanner(const EnemyDefinitionCatalog&&)      = delete;

	EnemySpawnPlanner(const EnemySpawnPlanner&)            = delete;
	EnemySpawnPlanner& operator=(const EnemySpawnPlanner&) = delete;

	// 敵スポーン定義一覧から生成計画を作る(決定的. Level順序を保持).
	[[nodiscard]] EnemySpawnPlan Plan(const std::vector<LevelEnemySpawnDesc>& Spawns) const
	{
		EnemySpawnPlan plan{};

		std::unordered_set<std::string> used_names{};

		for (size_t i = 0; i < Spawns.size(); ++i)
		{
			const LevelEnemySpawnDesc& spawn = Spawns[i];

			const auto add_issue = [&](std::string Reason) {
				plan.Issues.push_back({ i, spawn.DefinitionId, std::move(Reason) });
			};

			// 未知ID(カタログ未登録)は生成不能のため除外.
			const EnemyDefinition* definition = m_Catalog.Find(spawn.DefinitionId);
			if (definition == nullptr)
			{
				add_issue("unknown_definition");
				continue;
			}

			// 不正Transform(非有限値)は除外.
			if (!IsFinite(spawn.Position) || !IsFinite(spawn.RotationDeg) || !IsFinite(spawn.Scale))
			{
				add_issue("invalid_transform");
				continue;
			}

			// 重複InstanceName(空は除外対象外)は2体目以降を除外.
			if (!spawn.InstanceName.empty())
			{
				if (used_names.contains(spawn.InstanceName))
				{
					add_issue("duplicate_instance_name");
					continue;
				}
				used_names.insert(spawn.InstanceName);
			}

			EnemySpawnPlanEntry entry{};
			entry.Definition   = definition;
			entry.Transform    = MakeTransform(spawn.Position, spawn.RotationDeg, spawn.Scale);
			entry.InstanceName = spawn.InstanceName;
			entry.SourceIndex  = i;
			plan.Entries.push_back(std::move(entry));
		}

		return plan;
	}

private:
	static bool IsFinite(const DirectX::XMFLOAT3& Value) noexcept
	{
		return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z);
	}

	/**********************************************************
	* @brief     : 配置のTransformを作る.
	* @param[in] : Position    位置.
	* @param[in] : RotationDeg 回転角(度).
	* @param[in] : Scale       拡大率.
	* @return    : Transform   生成したTransform.
	**********************************************************/
	static Transform MakeTransform(
		const DirectX::XMFLOAT3& Position,
		const DirectX::XMFLOAT3& RotationDeg,
		const DirectX::XMFLOAT3& Scale) noexcept
	{
		constexpr float DEG_TO_RAD = 3.14159265358979f / 180.0f;
		Transform transform{};
		transform.Position             = Position;
		transform.Rotation.x           = RotationDeg.x * DEG_TO_RAD;
		transform.Rotation.y           = RotationDeg.y * DEG_TO_RAD;
		transform.Rotation.z           = RotationDeg.z * DEG_TO_RAD;
		transform.Scale                = Scale;
		return transform;
	}

private:
	const EnemyDefinitionCatalog& m_Catalog; // 敵定義の参照先.
};
