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
*            : JSONへの保存と読み込みを行う. 欠損項目は既定値を使う.
*            : ファイル読み込み時にJSONエラーがあれば空の配置を返す.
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

	/**********************************************************
	* @brief     : 数値配列をXMFLOAT3へ読み込む.
	* @param[in] : Entry 読み込み元のJSONオブジェクト.
	* @param[in] : Key   読み込むキー名.
	* @param[out]: Out   読み込み先. 欠損・要素数不足は既定値のまま.
	**********************************************************/
	inline void ReadFloat3(const nlohmann::json& Entry, const char* Key, DirectX::XMFLOAT3& Out)
	{
		const auto values{ Entry.value(Key, std::vector<float>{ Out.x, Out.y, Out.z }) };
		if (values.size() >= 3) { Out = { values[0], values[1], values[2] }; }
	}

	/**********************************************************
	* @brief     : 数値配列をXMFLOAT4へ読み込む.
	* @param[in] : Entry 読み込み元のJSONオブジェクト.
	* @param[in] : Key   読み込むキー名.
	* @param[out]: Out   読み込み先. 欠損・要素数不足は既定値のまま.
	**********************************************************/
	inline void ReadFloat4(const nlohmann::json& Entry, const char* Key, DirectX::XMFLOAT4& Out)
	{
		const auto values{ Entry.value(Key, std::vector<float>{ Out.x, Out.y, Out.z, Out.w }) };
		if (values.size() >= 4) { Out = { values[0], values[1], values[2], values[3] }; }
	}

	// XMFLOAT3をJSONの数値配列へ書き出す.
	inline nlohmann::json ToArray(const DirectX::XMFLOAT3& Value)
	{
		return { Value.x, Value.y, Value.z };
	}

	// XMFLOAT4をJSONの数値配列へ書き出す.
	inline nlohmann::json ToArray(const DirectX::XMFLOAT4& Value)
	{
		return { Value.x, Value.y, Value.z, Value.w };
	}

	// 図形名を種類へ変換する(未知の名前はBox).
	inline ePrimitiveShape ShapeFromName(const std::string& Name)
	{
		if (Name == "Plane")    { return ePrimitiveShape::Plane; }
		if (Name == "Sphere")   { return ePrimitiveShape::Sphere; }
		if (Name == "Cylinder") { return ePrimitiveShape::Cylinder; }
		return ePrimitiveShape::Box;
	}

	// 種類を図形名へ変換する(範囲外はBox).
	inline const char* ShapeToName(ePrimitiveShape Shape)
	{
		switch (Shape)
		{
		case ePrimitiveShape::Plane:    return "Plane";
		case ePrimitiveShape::Sphere:   return "Sphere";
		case ePrimitiveShape::Cylinder: return "Cylinder";
		default:                        return "Box";
		}
	}

	// JSONから配置を復元する. 型が不正な値はJSON例外を送出する.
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
				object.MstcFile = entry.value("Mstc", std::string());
				if (object.MstcFile.empty()) { continue; }
				ReadFloat3(entry, "Position",    object.Position);
				ReadFloat3(entry, "RotationDeg", object.RotationDeg);
				ReadFloat3(entry, "Scale",       object.Scale);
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
				ReadFloat3(entry, "Position",    spawn.Position);
				ReadFloat3(entry, "RotationDeg", spawn.RotationDeg);
				ReadFloat3(entry, "Scale",       spawn.Scale);
				desc.EnemySpawns.push_back(std::move(spawn));
			}
		}

		// 図形の形状と当たり判定を読み込む.
		if (Root.contains("Primitives") && Root["Primitives"].is_array())
		{
			for (const nlohmann::json& entry : Root["Primitives"])
			{
				LevelPrimitiveDesc primitive{};
				primitive.Shape = ShapeFromName(entry.value("Shape", std::string("Box")));
				ReadFloat3(entry, "Position",    primitive.Position);
				ReadFloat3(entry, "RotationDeg", primitive.RotationDeg);
				ReadFloat3(entry, "Scale",       primitive.Scale);
				ReadFloat4(entry, "Color",       primitive.Color);
				primitive.HasCollision = entry.value("HasCollision", false);
				desc.Primitives.push_back(std::move(primitive));
			}
		}

		// 指定のあるキャラクター開始位置を読み込む.
		if (Root.contains("PlayerSpawn"))
		{
			const nlohmann::json& spawn = Root["PlayerSpawn"];
			desc.PlayerSpawn.HasValue = true;
			ReadFloat3(spawn, "Position", desc.PlayerSpawn.Position);
			desc.PlayerSpawn.YawDeg = spawn.value("YawDeg", 0.0f);
		}

		if (Root.contains("BossSpawn"))
		{
			const nlohmann::json& spawn = Root["BossSpawn"];
			desc.BossSpawn.HasValue = true;
			// Position欠損時のみ既定位置(0,0,8). 要素数不足は既定(0,0,0)のまま.
			if (spawn.contains("Position"))
			{
				ReadFloat3(spawn, "Position", desc.BossSpawn.Position);
			}
			else
			{
				desc.BossSpawn.Position = { 0.0f, 0.0f, 8.0f };
			}
			desc.BossSpawn.YawDeg = spawn.value("YawDeg", 180.0f);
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
				{ "Position",    ToArray(object.Position) },
				{ "RotationDeg", ToArray(object.RotationDeg) },
				{ "Scale",       ToArray(object.Scale) },
			});
		}

		nlohmann::json enemy_spawns = nlohmann::json::array();
		for (const LevelEnemySpawnDesc& spawn : Desc.EnemySpawns)
		{
			enemy_spawns.push_back({
				{ "DefinitionId", spawn.DefinitionId },
				{ "InstanceName", spawn.InstanceName },
				{ "Position",     ToArray(spawn.Position) },
				{ "RotationDeg",  ToArray(spawn.RotationDeg) },
				{ "Scale",        ToArray(spawn.Scale) },
			});
		}

		nlohmann::json primitives = nlohmann::json::array();
		for (const LevelPrimitiveDesc& primitive : Desc.Primitives)
		{
			primitives.push_back({
				{ "Shape",       ShapeToName(primitive.Shape) },
				{ "Position",    ToArray(primitive.Position) },
				{ "RotationDeg", ToArray(primitive.RotationDeg) },
				{ "Scale",       ToArray(primitive.Scale) },
				{ "Color",       ToArray(primitive.Color) },
				{ "HasCollision", primitive.HasCollision },
			});
		}

		nlohmann::json out{};
		out["Objects"]     = std::move(objects);
		out["EnemySpawns"] = std::move(enemy_spawns);
		out["Primitives"]  = std::move(primitives);

		if (Desc.PlayerSpawn.HasValue)
		{
			out["PlayerSpawn"] = {
				{ "Position", ToArray(Desc.PlayerSpawn.Position) },
				{ "YawDeg",   Desc.PlayerSpawn.YawDeg }
			};
		}

		if (Desc.BossSpawn.HasValue)
		{
			out["BossSpawn"] = {
				{ "Position", ToArray(Desc.BossSpawn.Position) },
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

	/**********************************************************
	* @brief     : レベルデータをJSONファイルへ書き出す.
	* @param[in] : Path 出力先のパス.
	* @param[in] : Desc 保存する配置データ.
	* @return    : 書き込みに成功した場合はtrue.
	**********************************************************/
	inline bool WriteToFile(const std::filesystem::path& Path, const LevelDesc& Desc)
	{
		// 変換に失敗しても既存ファイルを消さないよう、先にJSONを作る.
		const std::string json = Serialize(Desc).dump(2);
		std::ofstream file(Path);
		if (!file) { return false; }
		file << json;
		file.close();
		return !file.fail();
	}

} // namespace LevelData
