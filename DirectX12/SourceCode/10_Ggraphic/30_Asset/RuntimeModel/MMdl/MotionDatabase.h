#pragma once
#include <array>
#include <cmath>
#include <filesystem>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "99_Utility/FileManager/FileManager.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : モーション選択に使うクリップと特徴量を管理する.
**********************************************************************************/
class MotionDatabase final
{
public:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 一時刻のモーション特徴量.
	**********************************************************************************/
	struct Sample final
	{
		int Clip = -1;                  // クリップ番号.
		float Time = 0;                 // クリップ内の時刻(秒).
		std::array<float, 32> Values{}; // 特徴量.
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 検索対象のアニメーションクリップ.
	**********************************************************************************/
	struct Clip final
	{
		std::string Name; // クリップ名.
		float End = 0;    // 検索対象の終端(秒).
		bool Idle = false; // 待機モーションか.
	};

public:
	MotionDatabase() noexcept
		: m_Clips{}
		, m_Samples{}
		, m_Scale{}
		, m_Weights{}
		, m_Horizons{}
		, m_Forward{}
		, m_PlayerScale{ 1.36f }
	{
	}

	MotionDatabase(const MotionDatabase&) = delete;
	MotionDatabase& operator=(const MotionDatabase&) = delete;
	MotionDatabase(MotionDatabase&&) = default;
	MotionDatabase& operator=(MotionDatabase&&) = default;
	// ファイルを読み込み、成功時にデータを置き換える.
	void Load(const std::filesystem::path& Path)
	{
		MotionDatabase pending{};
		pending.LoadData(Path);
		*this = std::move(pending);
	}
	/**********************************************************
	* @brief         : 検索条件に移動速度と予測軌道を設定する.
	* @param[in,out] : Query 検索する特徴量.
	* @param[in]     : X     モデル座標でのX速度.
	* @param[in]     : Z     モデル座標でのZ速度.
	**********************************************************/
	void SetTrajectory(std::array<float, 32>& Query, float X, float Z) const noexcept
	{
		Query[VelocityIndex] = X;
		Query[VelocityIndex + 1] = Z;
		for (size_t i{ 0 }; i < 3; ++i) {
			Query[TrajectoryIndex + i * 4] = X * m_Horizons[i];
			Query[TrajectoryIndex + i * 4 + 1] = Z * m_Horizons[i];
			Query[TrajectoryIndex + i * 4 + 2] = m_Forward[0];
			Query[TrajectoryIndex + i * 4 + 3] = m_Forward[1];
		}
	}

	/**********************************************************
	* @brief     : 検索条件とサンプルの差を計算する.
	* @param[in] : Row   比較するサンプル.
	* @param[in] : Query 検索する特徴量.
	* @return    : float 正規化した差の重み付き二乗和.
	**********************************************************/
	float Cost(const Sample& Row, const std::array<float, 32>& Query) const noexcept
	{
		float cost{ 0.0f };
		for (size_t i{ 0 }; i < 32; ++i) {
			const float difference{ (Row.Values[i] - Query[i]) / m_Scale[i] };
			cost += m_Weights[i] * difference * difference;
		}
		return cost;
	}

	/**********************************************************
	* @brief     : 特徴量が最も近いサンプルを探す.
	* @param[in] : Query 検索する特徴量.
	* @param[in] : Idle  待機モーションを探す場合はtrue.
	* @return    : const Sample* 該当サンプル. 見つからない場合はnullptr.
	*            : 再読込成功・移動・破棄後は使用しない.
	**********************************************************/
	const Sample* Search(const std::array<float, 32>& Query, bool Idle) const noexcept
	{
		for (float value : Query) { if (!std::isfinite(value)) { return nullptr; } }
		const Sample* p_best{ nullptr };
		float best{ std::numeric_limits<float>::max() };
		for (const Sample& row : m_Samples) {
			const Clip& clip{ m_Clips[row.Clip] };
			if (clip.Idle != Idle) { continue; }
			// 再生直後に検索範囲の終端へ達する候補は避ける.
			if (!Idle && row.Time + EndMargin > clip.End) { continue; }
			const float cost{ Cost(row, Query) };
			if (cost < best) { best = cost; p_best = &row; }
		}
		return p_best;
	}

	/**********************************************************
	* @brief     : クリップ内で指定時刻に最も近いサンプルを探す.
	* @param[in] : ClipIndex クリップ番号.
	* @param[in] : Time      時刻(秒).
	* @return    : const Sample* 該当サンプル. 見つからない場合はnullptr.
	*            : 再読込成功・移動・破棄後は使用しない.
	**********************************************************/
	const Sample* Nearest(int ClipIndex, float Time) const noexcept
	{
		const Sample* p_best{ nullptr };
		float distance{ std::numeric_limits<float>::max() };
		for (const Sample& row : m_Samples) {
			if (row.Clip != ClipIndex) { continue; }
			const float next{ std::fabs(row.Time - Time) };
			if (next < distance) { p_best = &row; distance = next; }
		}
		return p_best;
	}

	// クリップ一覧の取得. 要素への参照は再読込成功・移動・破棄後に使用しない.
	const std::vector<Clip>& GetClips() const noexcept { return m_Clips; }
	// 特徴量一覧の取得. 要素への参照は再読込成功・移動・破棄後に使用しない.
	const std::vector<Sample>& GetSamples() const noexcept { return m_Samples; }
	// 特徴量の倍率の取得.
	float GetPlayerScale() const noexcept { return m_PlayerScale; }
private:
	// 検索条件に入れる速度成分の先頭.
	static constexpr size_t VelocityIndex{ 18 };
	// 予測軌道ブロックの先頭.
	static constexpr size_t TrajectoryIndex{ 20 };
	// 再生直後の検索で終端に残す余裕(秒).
	static constexpr float EndMargin{ 0.15f };

	// ファイルを読み込み、内容を検証する.
	void LoadData(const std::filesystem::path& Path)
	{
		const nlohmann::json data{ FileManager::JsonLoad(Path) };
		if (data.at("version").get<int>() != 1 || data.at("dimensions").get<int>() != 32) { throw std::runtime_error("Unsupported motion database"); }
		LoadNormalization(data);
		LoadClips(data);
		// 件数を確認する.
		if (m_Samples.empty() || m_Samples.size() != data.at("sample_count").get<size_t>()) { throw std::runtime_error("Incomplete motion database"); }
		LoadForward(data);
	}

	// 正規化係数と予測時間を読み込み、不正値を除く.
	void LoadNormalization(const nlohmann::json& Data)
	{
		m_Scale = Data.at("scale").get<std::array<float, 32>>();
		m_Weights = Data.at("weights").get<std::array<float, 32>>();
		m_Horizons = Data.at("horizons").get<std::array<float, 3>>();
		m_PlayerScale = Data.at("player_scale").get<float>();
		for (size_t i{ 0 }; i < 32; ++i) {
			if (!std::isfinite(m_Scale[i]) || m_Scale[i] <= 0 || !std::isfinite(m_Weights[i]) || m_Weights[i] <= 0) { throw std::runtime_error("Invalid motion normalization"); }
		}
		for (float h : m_Horizons) { if (!std::isfinite(h) || h <= 0) { throw std::runtime_error("Invalid motion horizon"); } }
		if (!std::isfinite(m_PlayerScale) || m_PlayerScale <= 0) { throw std::runtime_error("Invalid motion scale"); }
	}

	// クリップごとにサンプルの順序と値を確かめる.
	void LoadClips(const nlohmann::json& Data)
	{
		for (const auto& entry : Data.at("clips")) {
			Clip clip{entry.at("clip").get<std::string>(), entry.at("valid_end").get<float>(), entry.at("kind").get<std::string>() == "idle"};
			if (!std::isfinite(clip.End) || clip.End <= 0) { throw std::runtime_error("Invalid motion range"); }
			for (const Clip& old : m_Clips) { if (old.Name == clip.Name) { throw std::runtime_error("Duplicate motion clip"); } }
			LoadSamples(entry, clip);
			m_Clips.push_back(std::move(clip));
		}
	}

	/**********************************************************
	* @brief     : クリップのサンプルと時刻の順序を確認する.
	* @param[in] : Entry    クリップのデータ.
	* @param[in] : ClipInfo クリップの範囲.
	**********************************************************/
	void LoadSamples(const nlohmann::json& Entry, const Clip& ClipInfo)
	{
		float previous{ -1.0f };
		for (const auto& row : Entry.at("samples")) {
			Sample sample{static_cast<int>(m_Clips.size()), row.at("time").get<float>(), row.at("values").get<std::array<float, 32>>()};
			if (!std::isfinite(sample.Time) || sample.Time < 0.0f || sample.Time <= previous || sample.Time > ClipInfo.End + 1e-5f) { throw std::runtime_error("Invalid motion time"); }
			for (float v : sample.Values) { if (!std::isfinite(v)) { throw std::runtime_error("Invalid motion feature"); } }
			previous = sample.Time;
			m_Samples.push_back(sample);
		}
		if (previous < 0) { throw std::runtime_error("Empty motion clip"); }
	}

	// 基準となる前方向を読み込む.
	void LoadForward(const nlohmann::json& Data)
	{
		m_Forward = Data.at("clips").at(0).at("canonical_forward_xz").get<std::array<float, 2>>();
		if (!std::isfinite(m_Forward[0]) || !std::isfinite(m_Forward[1]) || std::hypot(m_Forward[0], m_Forward[1]) < 1e-5f) { throw std::runtime_error("Invalid motion forward"); }
	}
private:
	std::vector<Clip> m_Clips;     // クリップ一覧.
	std::vector<Sample> m_Samples; // 特徴量一覧.
	std::array<float, 32> m_Scale;   // 特徴量の正規化係数.
	std::array<float, 32> m_Weights; // 特徴量の重み.
	std::array<float, 3> m_Horizons; // 軌道を予測する時間(秒).
	std::array<float, 2> m_Forward;  // 基準となる前方向.
	float m_PlayerScale;             // 特徴量に適用する倍率.
};
