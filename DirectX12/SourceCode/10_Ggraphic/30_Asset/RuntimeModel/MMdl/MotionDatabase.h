#pragma once
#include "99_Utility/FileManager/FileManager.h"
#include <array>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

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
	struct Sample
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
	struct Clip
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
		Query[18] = X;
		Query[19] = Z;
		for (size_t i{ 0 }; i < 3; ++i) {
			Query[20 + i * 4] = X * m_Horizons[i];
			Query[21 + i * 4] = Z * m_Horizons[i];
			Query[22 + i * 4] = m_Forward[0];
			Query[23 + i * 4] = m_Forward[1];
		}
	}

	/**********************************************************
	* @brief     : 検索条件とサンプルの差を計算する.
	* @param[in] : Row   比較するサンプル.
	* @param[in] : Query 検索する特徴量.
	* @return    : 正規化した差の重み付き二乗和.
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
	* @return    : 該当サンプル. 見つからない場合はnullptr.
	**********************************************************/
	const Sample* Search(const std::array<float, 32>& Query, bool Idle) const noexcept
	{
		for (float value : Query) { if (!std::isfinite(value)) { return nullptr; } }
		const Sample* p_best{ nullptr };
		float best{ std::numeric_limits<float>::max() };
		for (const Sample& row : m_Samples) {
			if (m_Clips[row.Clip].Idle != Idle) { continue; }
			// 再生直後に検索範囲の終端へ達する候補は避ける.
			if (!Idle && row.Time + 0.15f > m_Clips[row.Clip].End) { continue; }
			const float cost{ Cost(row, Query) };
			if (cost < best) { best = cost; p_best = &row; }
		}
		return p_best;
	}

	/**********************************************************
	* @brief     : クリップ内で指定時刻に最も近いサンプルを探す.
	* @param[in] : ClipIndex クリップ番号.
	* @param[in] : Time      時刻(秒).
	* @return    : 該当サンプル. 見つからない場合はnullptr.
	**********************************************************/
	const Sample* Nearest(int ClipIndex, float Time) const noexcept
	{
		const Sample* p_best{ nullptr };
		float distance{ std::numeric_limits<float>::max() };
		for (const Sample& row : m_Samples) {
			const float next{ std::fabs(row.Time - Time) };
			if (row.Clip == ClipIndex && next < distance) { p_best = &row; distance = next; }
		}
		return p_best;
	}

	// クリップ一覧の取得.
	const std::vector<Clip>& GetClips() const noexcept { return m_Clips; }
	// 特徴量一覧の取得.
	const std::vector<Sample>& GetSamples() const noexcept { return m_Samples; }
	// 特徴量の倍率の取得.
	float GetPlayerScale() const noexcept { return m_PlayerScale; }
private:
	// 特徴量ファイルを読み込み、内容を検証する.
	void LoadData(const std::filesystem::path& Path)
	{
		const auto data{ FileManager::JsonLoad(Path) };
		if (data.at("version").get<int>() != 1 || data.at("dimensions").get<int>() != 32) { throw std::runtime_error("Unsupported motion database"); }
		m_Scale = data.at("scale").get<std::array<float, 32>>();
		m_Weights = data.at("weights").get<std::array<float, 32>>();
		m_Horizons = data.at("horizons").get<std::array<float, 3>>();
		m_PlayerScale = data.at("player_scale").get<float>();
		// 正規化係数と予測時間の不正値を除く.
		for (size_t i{ 0 }; i < 32; ++i) {
			if (!std::isfinite(m_Scale[i]) || m_Scale[i] <= 0 || !std::isfinite(m_Weights[i]) || m_Weights[i] <= 0) { throw std::runtime_error("Invalid motion normalization"); }
		}
		for (float h : m_Horizons) { if (!std::isfinite(h) || h <= 0) { throw std::runtime_error("Invalid motion horizon"); } }
		if (!std::isfinite(m_PlayerScale) || m_PlayerScale <= 0) { throw std::runtime_error("Invalid motion scale"); }
		// クリップごとにサンプルの順序と値を確かめる.
		for (const auto& entry : data.at("clips")) {
			Clip clip{entry.at("clip").get<std::string>(), entry.at("valid_end").get<float>(), entry.at("kind").get<std::string>() == "idle"};
			if (!std::isfinite(clip.End) || clip.End <= 0) { throw std::runtime_error("Invalid motion range"); }
			for (const Clip& old : m_Clips) { if (old.Name == clip.Name) { throw std::runtime_error("Duplicate motion clip"); } }
			float previous{ -1.0f };
			for (const auto& row : entry.at("samples")) {
				Sample sample{static_cast<int>(m_Clips.size()), row.at("time").get<float>(), row.at("values").get<std::array<float, 32>>()};
				if (!std::isfinite(sample.Time) || sample.Time <= previous || sample.Time > clip.End + 1e-5f) { throw std::runtime_error("Invalid motion time"); }
				for (float v : sample.Values) { if (!std::isfinite(v)) { throw std::runtime_error("Invalid motion feature"); } }
				previous = sample.Time;
				m_Samples.push_back(sample);
			}
			if (previous < 0) { throw std::runtime_error("Empty motion clip"); }
			m_Clips.push_back(std::move(clip));
		}
		// 件数と前方向を確認する.
		if (m_Samples.empty() || m_Samples.size() != data.at("sample_count").get<size_t>()) { throw std::runtime_error("Incomplete motion database"); }
		m_Forward = data.at("clips").at(0).at("canonical_forward_xz").get<std::array<float, 2>>();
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
