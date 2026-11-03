#pragma once

#include <DirectXMath.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <vector>

#include "json/json.hpp"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : レベルJSONのデータ構造と入出力(ImGui非依存).
*            : 静的オブジェクト・Player/Bossスポーン・敵スポーン定義を保持し、
*            : JSONへの保存/読込を行う. 欠損フィールドは既定値で補完するため、
*            : 壊れた値・旧形式(EnemySpawns無し)でもクラッシュしない.
*            : 敵スポーンはデータ契約のみ(実際の生成はEnemyFactory側タスク).
**********************************************************************************/

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : レベル内の静的オブジェクトの配置.
**********************************************************************************/
struct LevelObjectDesc final
{
	LevelObjectDesc()
		: MstcFile    { }
		, Position    { 0.0f, 0.0f, 0.0f }
		, RotationDeg { 0.0f, 0.0f, 0.0f }
		, Scale       { 1.0f, 1.0f, 1.0f }
	{
	}

	/**********************************************************
	* @brief     : モデルと配置を指定して初期化する.
	* @param[in] : File        モデルのファイル名.
	* @param[in] : SpawnPos    配置位置.
	* @param[in] : Rotation    回転角(度).
	* @param[in] : ObjectScale 拡大率.
	**********************************************************/
	LevelObjectDesc(std::string File, DirectX::XMFLOAT3 SpawnPos, DirectX::XMFLOAT3 Rotation, DirectX::XMFLOAT3 ObjectScale)
		: MstcFile    { std::move(File) }
		, Position    { SpawnPos }
		, RotationDeg { Rotation }
		, Scale       { ObjectScale }
	{
	}

	std::string MstcFile; // Data\Model\mmdl\mstc配下のファイル名.
	DirectX::XMFLOAT3 Position;    // 配置位置.
	DirectX::XMFLOAT3 RotationDeg; // オイラー角(度. X=Pitch, Y=Yaw, Z=Roll).
	DirectX::XMFLOAT3 Scale;       // 拡大率.
};

// レベルに配置する図形の種類.
enum class ePrimitiveShape : int
{
	Box = 0,
	Plane,
	Sphere,
	Cylinder,
	_MAX
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : レベル内の図形と配置を保持する.
**********************************************************************************/
struct LevelPrimitiveDesc final
{
	LevelPrimitiveDesc() noexcept
		: Shape        { ePrimitiveShape::Box }
		, Position     { 0.0f, 0.0f, 0.0f }
		, RotationDeg  { 0.0f, 0.0f, 0.0f }
		, Scale        { 1.0f, 1.0f, 1.0f }
		, Color        { 0.7f, 0.7f, 0.7f, 1.0f }
		, HasCollision { false }
	{
	}

	ePrimitiveShape Shape;         // 図形の種類.
	DirectX::XMFLOAT3 Position;    // 配置位置.
	DirectX::XMFLOAT3 RotationDeg; // 回転角(度).
	DirectX::XMFLOAT3 Scale;       // 拡大率.
	DirectX::XMFLOAT4 Color;       // 描画色.
	bool HasCollision;             // 当たり判定を持つか.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 敵1体分の生成情報を保持する.
**********************************************************************************/
struct LevelEnemySpawnDesc final
{
	LevelEnemySpawnDesc()
		: DefinitionId { }
		, InstanceName { }
		, Position     { 0.0f, 0.0f, 0.0f }
		, RotationDeg  { 0.0f, 0.0f, 0.0f }
		, Scale        { 1.0f, 1.0f, 1.0f }
	{
	}

	std::string DefinitionId; // 敵定義のID.
	std::string InstanceName; // デバッグ表示用の任意名(空可).
	DirectX::XMFLOAT3 Position;    // 生成位置.
	DirectX::XMFLOAT3 RotationDeg; // 回転角(度).
	DirectX::XMFLOAT3 Scale;       // 拡大率.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : キャラクターの開始位置を保持する.
**********************************************************************************/
struct LevelSpawnDesc final
{
	/**********************************************************
	* @brief     : 開始位置を初期化する.
	* @param[in] : IsPresent     開始位置の指定があるか.
	* @param[in] : SpawnPosition 開始位置.
	* @param[in] : SpawnYawDeg   開始時の向き(度).
	**********************************************************/
	LevelSpawnDesc(bool IsPresent = false, DirectX::XMFLOAT3 SpawnPosition = { 0.0f, 0.0f, 0.0f }, float SpawnYawDeg = 0.0f) noexcept
		: HasValue { IsPresent }
		, Position { SpawnPosition }
		, YawDeg   { SpawnYawDeg }
	{
	}

	bool HasValue;              // 開始位置の指定があるか.
	DirectX::XMFLOAT3 Position; // 開始位置.
	float YawDeg;               // 開始時の向き(度).
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : レベル内の配置と開始位置を保持する.
**********************************************************************************/
struct LevelDesc final
{
	LevelDesc()
		: Objects     { }
		, EnemySpawns { }
		, Primitives  { }
		, PlayerSpawn { }
		, BossSpawn   { }
	{
	}

	std::vector<LevelObjectDesc>     Objects;     // 静的オブジェクトの配置.
	std::vector<LevelEnemySpawnDesc> EnemySpawns; // 敵の生成情報.
	std::vector<LevelPrimitiveDesc>  Primitives;  // 図形の配置.
	LevelSpawnDesc PlayerSpawn; // Playerの開始位置.
	LevelSpawnDesc BossSpawn;   // Bossの開始位置.
};

namespace LevelData {

	// JSONオブジェクトからLevelDescを復元する(欠損キーは既定値で補完).
	inline LevelDesc Parse(const nlohmann::json& Root)
	{
		LevelDesc desc{};

		if (!Root.is_object()) { return desc; }

		// モデルの指定がある配置だけ読み込む.
		if (Root.contains("Objects"))
		{
			for (const nlohmann::json& entry : Root["Objects"])
			{
				LevelObjectDesc object{};
				object.MstcFile    = entry.value("Mstc", std::string());
				if (object.MstcFile.empty()) { continue; }
				const auto position   = entry.value("Position",    std::vector<float>{ 0.0f, 0.0f, 0.0f });
				const auto rotation   = entry.value("RotationDeg", std::vector<float>{ 0.0f, 0.0f, 0.0f });
				const auto scale      = entry.value("Scale",       std::vector<float>{ 1.0f, 1.0f, 1.0f });
				if (position.size() >= 3) { object.Position    = { position[0], position[1], position[2] }; }
				if (rotation.size() >= 3) { object.RotationDeg = { rotation[0], rotation[1], rotation[2] }; }
				if (scale.size() >= 3)    { object.Scale       = { scale[0], scale[1], scale[2] }; }
				desc.Objects.push_back(std::move(object));
			}
		}

		// 敵定義のIDがある配置だけ読み込む.
		if (Root.contains("EnemySpawns"))
		{
			for (const nlohmann::json& entry : Root["EnemySpawns"])
			{
				LevelEnemySpawnDesc spawn{};
				spawn.DefinitionId = entry.value("DefinitionId", std::string());
				if (spawn.DefinitionId.empty()) { continue; } // ID欠損はスキップ(安全に無効化).
				spawn.InstanceName = entry.value("InstanceName", std::string());
				const auto position = entry.value("Position",    std::vector<float>{ 0.0f, 0.0f, 0.0f });
				const auto rotation = entry.value("RotationDeg", std::vector<float>{ 0.0f, 0.0f, 0.0f });
				const auto scale    = entry.value("Scale",       std::vector<float>{ 1.0f, 1.0f, 1.0f });
				if (position.size() >= 3) { spawn.Position    = { position[0], position[1], position[2] }; }
				if (rotation.size() >= 3) { spawn.RotationDeg = { rotation[0], rotation[1], rotation[2] }; }
				if (scale.size() >= 3)    { spawn.Scale       = { scale[0], scale[1], scale[2] }; }
				desc.EnemySpawns.push_back(std::move(spawn));
			}
		}

		// 図形の形状と当たり判定を読み込む.
		if (Root.contains("Primitives") && Root["Primitives"].is_array())
		{
			for (const nlohmann::json& entry : Root["Primitives"])
			{
				LevelPrimitiveDesc primitive{};
				const std::string shape = entry.value("Shape", std::string("Box"));
				if (shape == "Plane") { primitive.Shape = ePrimitiveShape::Plane; }
				else if (shape == "Sphere") { primitive.Shape = ePrimitiveShape::Sphere; }
				else if (shape == "Cylinder") { primitive.Shape = ePrimitiveShape::Cylinder; }
				const auto position = entry.value("Position", std::vector<float>{ 0.0f, 0.0f, 0.0f });
				const auto rotation = entry.value("RotationDeg", std::vector<float>{ 0.0f, 0.0f, 0.0f });
				const auto scale = entry.value("Scale", std::vector<float>{ 1.0f, 1.0f, 1.0f });
				const auto color = entry.value("Color", std::vector<float>{ 0.7f, 0.7f, 0.7f, 1.0f });
				if (position.size() >= 3) { primitive.Position = { position[0], position[1], position[2] }; }
				if (rotation.size() >= 3) { primitive.RotationDeg = { rotation[0], rotation[1], rotation[2] }; }
				if (scale.size() >= 3) { primitive.Scale = { scale[0], scale[1], scale[2] }; }
				if (color.size() >= 4) { primitive.Color = { color[0], color[1], color[2], color[3] }; }
				primitive.HasCollision = entry.value("HasCollision", false);
				desc.Primitives.push_back(primitive);
			}
		}

		// 指定のあるキャラクター開始位置を読み込む.
		if (Root.contains("PlayerSpawn"))
		{
			const nlohmann::json& spawn = Root["PlayerSpawn"];
			desc.PlayerSpawn.HasValue = true;
			const auto position = spawn.value("Position", std::vector<float>{ 0.0f, 0.0f, 0.0f });
			if (position.size() >= 3) { desc.PlayerSpawn.Position = { position[0], position[1], position[2] }; }
			desc.PlayerSpawn.YawDeg   = spawn.value("YawDeg", 0.0f);
		}

		if (Root.contains("BossSpawn"))
		{
			const nlohmann::json& spawn = Root["BossSpawn"];
			desc.BossSpawn.HasValue = true;
			const auto position = spawn.value("Position", std::vector<float>{ 0.0f, 0.0f, 8.0f });
			if (position.size() >= 3) { desc.BossSpawn.Position = { position[0], position[1], position[2] }; }
			desc.BossSpawn.YawDeg   = spawn.value("YawDeg", 180.0f);
		}

		return desc;
	}

	// LevelDescをJSONオブジェクトへ出力する(全項目を明示的に書き出す).
	inline nlohmann::json Serialize(const LevelDesc& Desc)
	{
		nlohmann::json objects = nlohmann::json::array();
		for (const LevelObjectDesc& object : Desc.Objects)
		{
			objects.push_back({
				{ "Mstc",        object.MstcFile },
				{ "Position",    { object.Position.x, object.Position.y, object.Position.z } },
				{ "RotationDeg", { object.RotationDeg.x, object.RotationDeg.y, object.RotationDeg.z } },
				{ "Scale",       { object.Scale.x, object.Scale.y, object.Scale.z } },
			});
		}

		nlohmann::json enemy_spawns = nlohmann::json::array();
		for (const LevelEnemySpawnDesc& spawn : Desc.EnemySpawns)
		{
			enemy_spawns.push_back({
				{ "DefinitionId", spawn.DefinitionId },
				{ "InstanceName", spawn.InstanceName },
				{ "Position",     { spawn.Position.x, spawn.Position.y, spawn.Position.z } },
				{ "RotationDeg",  { spawn.RotationDeg.x, spawn.RotationDeg.y, spawn.RotationDeg.z } },
				{ "Scale",        { spawn.Scale.x, spawn.Scale.y, spawn.Scale.z } },
			});
		}

		nlohmann::json primitives = nlohmann::json::array();
		for (const LevelPrimitiveDesc& primitive : Desc.Primitives)
		{
			const char* shape = "Box";
			if (primitive.Shape == ePrimitiveShape::Plane) { shape = "Plane"; }
			else if (primitive.Shape == ePrimitiveShape::Sphere) { shape = "Sphere"; }
			else if (primitive.Shape == ePrimitiveShape::Cylinder) { shape = "Cylinder"; }
			primitives.push_back({
				{ "Shape", shape },
				{ "Position", { primitive.Position.x, primitive.Position.y, primitive.Position.z } },
				{ "RotationDeg", { primitive.RotationDeg.x, primitive.RotationDeg.y, primitive.RotationDeg.z } },
				{ "Scale", { primitive.Scale.x, primitive.Scale.y, primitive.Scale.z } },
				{ "Color", { primitive.Color.x, primitive.Color.y, primitive.Color.z, primitive.Color.w } },
				{ "HasCollision", primitive.HasCollision },
			});
		}

		nlohmann::json out{};
		out["Objects"]     = objects;
		out["EnemySpawns"] = enemy_spawns;
		out["Primitives"]  = primitives;

		if (Desc.PlayerSpawn.HasValue)
		{
			out["PlayerSpawn"] = {
				{ "Position", { Desc.PlayerSpawn.Position.x, Desc.PlayerSpawn.Position.y, Desc.PlayerSpawn.Position.z } },
				{ "YawDeg",   Desc.PlayerSpawn.YawDeg }
			};
		}

		if (Desc.BossSpawn.HasValue)
		{
			out["BossSpawn"] = {
				{ "Position", { Desc.BossSpawn.Position.x, Desc.BossSpawn.Position.y, Desc.BossSpawn.Position.z } },
				{ "YawDeg",   Desc.BossSpawn.YawDeg }
			};
		}

		return out;
	}

	// レベルJSONを読み込む(ファイルが無い・壊れている場合は空のLevelDesc).
	inline LevelDesc LoadFromFile(const std::filesystem::path& Path)
	{
		std::ifstream file(Path);
		if (!file) { return LevelDesc{}; }

		try {
			nlohmann::json root{};
			file >> root;
			return Parse(root);
		}
		catch (const nlohmann::json::exception&) {
			return LevelDesc{}; // 壊れたJSONは空として扱い、クラッシュしない.
		}
	}

	// レベルJSONへ書き出す.
	inline bool WriteToFile(const std::filesystem::path& Path, const LevelDesc& Desc)
	{
		std::ofstream file(Path);
		if (!file) { return false; }
		file << Serialize(Desc).dump(2);
		file.close();
		return !file.fail();
	}

} // namespace LevelData
