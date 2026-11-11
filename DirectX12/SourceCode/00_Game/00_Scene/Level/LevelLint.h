#pragma once

#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "json/json.hpp"

#include "00_Game/50_Enemy/Definition/EnemyDefinitionCatalog.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/24.
* @brief     : レベルJSONの静的検証(lint). 読み取りのみでロード挙動は変えず、
*            : 記述ミスをError(個体落ち・データ不備確定)/Warning(動くが怪しい)
*            : の2段階で報告する. 実行時の「ログして個体スキップ」
*            : (EnemySpawnPlanner)とは役割分担.
*            : 検証は生のJSONに対して行う(LevelData::Parseは欠損を黙って補完・
*            : スキップするため、そこでは見えないミスを拾える).
**********************************************************************************/

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/24.
* @brief     : レベル検証の指摘1件を保持する.
**********************************************************************************/
struct LevelLintIssue final
{
	/**********************************************************
	* @brief     : 指摘を初期化する.
	* @param[in] : Error     エラーならtrue、警告ならfalse.
	* @param[in] : Location  発生位置.
	* @param[in] : Text      指摘内容.
	**********************************************************/
	LevelLintIssue(bool Error = false, std::string Location = {}, std::string Text = {})
		: IsError { Error }
		, Path    { std::move(Location) }
		, Message { std::move(Text) }
	{
	}

	bool IsError;        // エラーか.
	std::string Path;    // 発生位置.
	std::string Message; // 指摘内容.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/24.
* @brief     : レベル検証の指摘一覧を保持する.
**********************************************************************************/
struct LevelLintReport final
{
	LevelLintReport()
		: Issues { }
	{
	}

	// 指摘がないか.
	bool IsClean() const noexcept { return Issues.empty(); }
	// エラー件数を取得.
	size_t ErrorCount() const noexcept
	{
		size_t count = 0;
		for (const LevelLintIssue& issue : Issues) { if (issue.IsError) { ++count; } }
		return count;
	}
	// 警告件数を取得.
	size_t WarningCount() const noexcept { return Issues.size() - ErrorCount(); }

	std::vector<LevelLintIssue> Issues; // 発生順の指摘一覧.
};

namespace LevelLint {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/24.
	* @brief     : レベル検証の条件を保持する.
	**********************************************************************************/
	struct Options final
	{
		Options()
			: Catalog       { nullptr }
			, MstcDir       { "Data\\Model\\mmdl\\mstc" }
			, FarPositionSq { 25000000.0f }
		{
		}

		const EnemyDefinitionCatalog* Catalog; // nullptrなら未知ID検証をスキップ.
		std::filesystem::path MstcDir; // モデル存在確認の基準ディレクトリ.
		float FarPositionSq;           // スポーン座標の警告閾値の2乗.
	};

namespace {

	/**********************************************************
	* @brief     : 検証結果に指摘を追加.
	* @param[out]: Report    検証結果.
	* @param[in] : IsError   エラーかどうか.
	* @param[in] : Path      発生位置.
	* @param[in] : Message   指摘内容.
	**********************************************************/
	inline void AddIssue(LevelLintReport& Report, bool IsError, std::string Path, std::string Message)
	{
		Report.Issues.emplace_back(IsError, std::move(Path), std::move(Message));
	}

	/**********************************************************
	* @brief     : 3要素の数値配列を取得.
	* @param[in] : Entry     検証対象のJSON.
	* @param[in] : Key       配列のキー.
	* @param[out]: OutX      X成分.
	* @param[out]: OutY      Y成分.
	* @param[out]: OutZ      Z成分.
	* @param[out]: OutReason 不正な場合の理由.
	* @return    : 欠損または有効な配列ならtrue.
	**********************************************************/
	inline bool GetVec3(const nlohmann::json& Entry, const char* Key,
		float& OutX, float& OutY, float& OutZ, std::string& OutReason)
	{
		if (!Entry.contains(Key)) { return true; } // 欠損はParse側の既定値に任せる(検証対象外).

		const nlohmann::json& value = Entry.at(Key);
		if (!value.is_array() || value.size() < 3) {
			OutReason = std::string(Key) + " は3要素の数値配列である必要があります";
			return false;
		}

		for (const nlohmann::json& element : value) {
			if (!element.is_number()) {
				OutReason = std::string(Key) + " に数値以外が含まれています";
				return false;
			}
		}

		OutX = value[0].get<float>();
		OutY = value[1].get<float>();
		OutZ = value[2].get<float>();

		if (!std::isfinite(OutX) || !std::isfinite(OutY) || !std::isfinite(OutZ)) {
			OutReason = std::string(Key) + " に非有限値(NaN/Inf)があります";
			return false;
		}

		return true;
	}

	/**********************************************************
	* @brief     : 位置・回転・スケールを検証.
	* @param[in] : Entry     検証対象のJSON.
	* @param[in] : BasePath  指摘の発生位置.
	* @param[out]: Report    検証結果.
	**********************************************************/
	inline void CheckTransform(const nlohmann::json& Entry, const std::string& BasePath, LevelLintReport& Report)
	{
		float x = 0.0f, y = 0.0f, z = 0.0f;

		for (const char* key : { "Position", "RotationDeg", "Scale" }) {
			if (!Entry.contains(key)) { continue; }
			std::string reason{};
			if (!GetVec3(Entry, key, x, y, z, reason)) {
				AddIssue(Report, true, BasePath + "." + key, reason);
				continue;
			}

			if (std::strcmp(key, "Scale") == 0 && (x < 0.0f || y < 0.0f || z < 0.0f)) {
				AddIssue(Report, false, BasePath + ".Scale", "負のスケールが指定されています(意図した見た目にならない可能性)");
			}
		}
	}

} // namespace

/**********************************************************
* @brief     : レベルデータを検証.
* @param[in] : Root      レベルデータのJSON.
* @param[in] : Options_  検証条件.
* @return    : LevelLintReport 検証結果.
**********************************************************/
inline LevelLintReport Run(const nlohmann::json& Root, const Options& Options_)
{
	LevelLintReport report{};

	if (!Root.is_object()) {
		AddIssue(report, true, "(root)", "ルートはJSONオブジェクトである必要があります");
		return report;
	}

	// 静的オブジェクトのファイルと配置を検証.
	if (Root.contains("Objects")) {
		const nlohmann::json& objects = Root["Objects"];
		if (!objects.is_array()) {
			AddIssue(report, true, "Objects", "配列である必要があります");
		}
		else {
			for (size_t i = 0; i < objects.size(); ++i) {
				const nlohmann::json& entry = objects[i];
				const std::string base = "Objects[" + std::to_string(i) + "]";

				if (!entry.is_object()) {
					AddIssue(report, true, base, "オブジェクトである必要があります");
					continue;
				}

				const bool mstc_is_string = !entry.contains("Mstc") || entry["Mstc"].is_string();
				const std::string mstc = mstc_is_string ? entry.value("Mstc", std::string()) : std::string{};
				if (!mstc_is_string) {
					AddIssue(report, true, base + ".Mstc", "文字列である必要があります");
				}
				else if (mstc.empty()) {
					// Parse段階で無視されるため、ここでは確実にデータ不備として通知する.
					AddIssue(report, true, base + ".Mstc", "必須フィールド Mstc が空です(このエントリは読込時に破棄されます)");
				}
				else if (!Options_.MstcDir.empty()) {
					try {
						const auto status{ std::filesystem::status(Options_.MstcDir / mstc) };
						if (!std::filesystem::exists(status)) {
							AddIssue(report, false, base + ".Mstc", "モデルファイルが見つかりません: " + mstc);
						}
						else if (!std::filesystem::is_regular_file(status)) {
							AddIssue(report, false, base + ".Mstc", "通常のモデルファイルではありません: " + mstc);
						}
					}
					catch (const std::filesystem::filesystem_error&) {
						AddIssue(report, false, base + ".Mstc", "モデルファイルの存在を確認できません");
					}
				}

				CheckTransform(entry, base, report);
			}
		}
	}

	// 敵の定義と配置を検証.
	if (Root.contains("EnemySpawns")) {
		const nlohmann::json& spawns = Root["EnemySpawns"];
		if (!spawns.is_array()) {
			AddIssue(report, true, "EnemySpawns", "配列である必要があります");
		}
		else {
			std::set<std::string> used_names{};

			for (size_t i = 0; i < spawns.size(); ++i) {
				const nlohmann::json& entry = spawns[i];
				const std::string base = "EnemySpawns[" + std::to_string(i) + "]";

				if (!entry.is_object()) {
					AddIssue(report, true, base, "オブジェクトである必要があります");
					continue;
				}

				const bool id_is_string = !entry.contains("DefinitionId") || entry["DefinitionId"].is_string();
				const std::string definition_id = id_is_string ? entry.value("DefinitionId", std::string()) : std::string{};
				if (!id_is_string) {
					AddIssue(report, true, base + ".DefinitionId", "文字列である必要があります");
				}
				else if (definition_id.empty()) {
					AddIssue(report, true, base + ".DefinitionId", "必須フィールド DefinitionId が空です(このエントリは読込時に破棄されます)");
				}
				else if (Options_.Catalog != nullptr && !Options_.Catalog->Contains(definition_id)) {
					AddIssue(report, true, base + ".DefinitionId", "未登録の敵IDです: " + definition_id);
				}

				const bool name_is_string = !entry.contains("InstanceName") || entry["InstanceName"].is_string();
				const std::string instance_name = name_is_string ? entry.value("InstanceName", std::string()) : std::string{};
				if (!name_is_string) {
					AddIssue(report, true, base + ".InstanceName", "文字列である必要があります");
				}
				else if (!instance_name.empty() && !used_names.insert(instance_name).second) {
					AddIssue(report, false, base + ".InstanceName",
						"InstanceName が重複しています: " + instance_name + "(2体目以降は読込時に除外されます)");
				}

				CheckTransform(entry, base, report);

				// スポーン座標の異常値(極端に遠い)はWarning扱い.
				const auto position{ entry.find("Position") };
				if (position != entry.end() && position->is_array() && position->size() >= 3
					&& (*position)[0].is_number() && (*position)[1].is_number() && (*position)[2].is_number()) {
					const float x = (*position)[0].get<float>();
					const float y = (*position)[1].get<float>();
					const float z = (*position)[2].get<float>();
					if (std::isfinite(x) && std::isfinite(y) && std::isfinite(z)
						&& (x * x + y * y + z * z) > Options_.FarPositionSq) {
						AddIssue(report, false, base + ".Position", "スポーン座標が原点から大きく離れています(到達不能な配置の可能性)");
					}
				}
			}
		}
	}

	// PlayerとBossの開始位置を検証.
	for (const char* key : { "PlayerSpawn", "BossSpawn" }) {
		if (!Root.contains(key)) { continue; }

		const nlohmann::json& entry = Root[key];
		const std::string base = key;

		if (!entry.is_object()) {
			AddIssue(report, true, base, "オブジェクトである必要があります");
			continue;
		}

		CheckTransform(entry, base, report);

		if (entry.contains("YawDeg")) {
			const nlohmann::json& yaw = entry["YawDeg"];
			if (!yaw.is_number() || !std::isfinite(yaw.get<float>())) {
				AddIssue(report, true, base + ".YawDeg", "数値である必要があります");
			}
		}
	}

	return report;
}

/**********************************************************
* @brief     : レベルファイルを検証し、読込失敗や構文エラーを報告.
* @param[in] : Path      ファイルのパス.
* @param[in] : Options_  検証条件.
* @return    : LevelLintReport 検証結果.
**********************************************************/
inline LevelLintReport RunFile(const std::filesystem::path& Path, const Options& Options_ = {})
{
	LevelLintReport report{};

	std::ifstream file(Path);
	if (!file) {
		AddIssue(report, true, "(file)", "ファイルを開けません: " + Path.string());
		return report;
	}

	nlohmann::json root{};
	try {
		file >> root;
	}
	catch (const nlohmann::json::exception&) {
		AddIssue(report, true, "(syntax)", "JSON構文エラーです: " + Path.string());
		return report;
	}

	// 環境によっては例外ではなくdiscardedが返る場合があるため両方で判定する.
	if (root.is_discarded()) {
		AddIssue(report, true, "(syntax)", "JSON構文エラーです: " + Path.string());
		return report;
	}

	return Run(root, Options_);
}

} // namespace LevelLint
