#pragma once

#include <cmath>
#include <string>

#include "json/json.hpp"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 敵種別ごとの定義データ.
**********************************************************************************/

struct EnemyDefinition final
{
	static constexpr float DEFAULT_MAX_HP     = 100.0f; // 最大HPの既定値.
	static constexpr float DEFAULT_MOVE_SPEED = 3.0f;   // 移動速度の既定値.

	std::string Id;           // 種別ID(カタログ検索キー. 例: "goblin", "goblin_fast").
	std::string DisplayName;  // デバッグ表示用の名前.
	std::string ModelId;      // 使用モデルの識別子(将来ResourceCatalogから解決).
	float       MaxHP        = DEFAULT_MAX_HP;     // 最大HP.
	float       MoveSpeed    = DEFAULT_MOVE_SPEED; // 移動速度.
	std::string AttackRef;    // 攻撃定義への参照キー(将来の攻撃カタログ用. 空なら攻撃なし).
	std::string RagdollDefID; // Ragdoll定義への参照キー(空ならRagdoll無効).

	// 値として成立しているか(不正データのカタログ混入を防ぐための最小検証).
	bool IsValid() const noexcept
	{
		return !Id.empty() && std::isfinite(MaxHP) && MaxHP > 0.0f && std::isfinite(MoveSpeed) && MoveSpeed >= 0.0f;
	}
};

/**********************************************************
* @brief      : JSONから敵定義を読み込む(欠損項目は既定値を使う).
* @param[in]  : Data 読み込むJSON.
* @param[out] : Def  出力先の敵定義.
**********************************************************/
inline void from_json(const nlohmann::json& Data, EnemyDefinition& Def)
{
	Def.Id          = Data.value("Id", std::string());
	Def.DisplayName = Data.value("DisplayName", Def.Id);
	Def.ModelId     = Data.value("ModelId", std::string());
	Def.MaxHP       = Data.value("MaxHP", EnemyDefinition::DEFAULT_MAX_HP);
	Def.MoveSpeed   = Data.value("MoveSpeed", EnemyDefinition::DEFAULT_MOVE_SPEED);
	Def.AttackRef   = Data.value("AttackRef", std::string());
	Def.RagdollDefID = Data.value("RagdollDefId", std::string());
}

/**********************************************************
* @brief         : 敵定義をJSONに変換する.
* @param[in,out] : Data 出力先のJSON.
* @param[in]     : Def  変換する敵定義.
**********************************************************/
inline void to_json(nlohmann::json& Data, const EnemyDefinition& Def)
{
	Data["Id"]          = Def.Id;
	Data["DisplayName"] = Def.DisplayName;
	Data["ModelId"]     = Def.ModelId;
	Data["MaxHP"]       = Def.MaxHP;
	Data["MoveSpeed"]   = Def.MoveSpeed;
	if (!Def.AttackRef.empty()) { Data["AttackRef"] = Def.AttackRef; } else { Data.erase("AttackRef"); }
	if (!Def.RagdollDefID.empty()) { Data["RagdollDefId"] = Def.RagdollDefID; } else { Data.erase("RagdollDefId"); }
}
