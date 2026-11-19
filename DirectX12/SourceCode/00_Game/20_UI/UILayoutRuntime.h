#pragma once

#include <algorithm>
#include <cmath>
#include <map>
#include <string>

#include "00_Game/10_Object/30_UIObject/UILayoutModel.h"
#include "99_Utility/FileManager/FileManager.h"

class SpriteRenderer;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : HUDに反映するHPの割合.
**********************************************************************************/
struct UIHudSnapshot final
{
	float PlayerHpRatio = 1.0f; // 0〜1.
	float BossHpRatio   = 1.0f; // 0〜1.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : UIレイアウトの読み込みとHUD表示.
**********************************************************************************/

class UILayoutRuntime final
{
public:
	UILayoutRuntime()
		: m_Model              {}
		, m_BaseWidths         {}
		, m_PlayerHealthTrail  {}
		, m_BossHealthTrail    {}
		, m_IsLoaded           { false }
	{
	}
	~UILayoutRuntime() = default;

	UILayoutRuntime(const UILayoutRuntime&)            = delete;
	UILayoutRuntime& operator=(const UILayoutRuntime&) = delete;

	// layout.jsonを読み込む(欠損/壊れの場合はfalse. 呼び出し側はLoadDefaultLayout()へフォールバックする).
	bool LoadFromJson(const std::string& Path)
	{
		m_Model = UILayoutModel{};
		m_BaseWidths.clear();
		m_IsLoaded = false;
		m_PlayerHealthTrail = {};
		m_BossHealthTrail = {};

		const nlohmann::json data = FileManager::JsonLoad(Path);
		if (data.empty()) { return false; } // ファイル欠損/パース失敗.

		if (!m_Model.FromJson(data)) { return false; }
		if (m_Model.Elements.empty()) { return false; } // 空レイアウトもフォールバック対象.

		CacheBaseWidths();
		m_IsLoaded = true;
		return true;
	}

	// 既定表示を構築する(Player/BossのHPバー2本のみの最小構成).
	void LoadDefaultLayout()
	{
		constexpr const char* FALLBACK_IMAGE_PATH = "Data\\Image\\toon01.bmp";

		m_Model = UILayoutModel{};
		m_BaseWidths.clear();
		m_PlayerHealthTrail = {};
		m_BossHealthTrail = {};

		UIElementDesc player_bar{};
		player_bar.Id       = "default_player_hp";
		player_bar.Type     = "Sprite";
		player_bar.Name     = "PlayerHP";
		player_bar.ImageId  = FALLBACK_IMAGE_PATH;
		player_bar.AnchorX  = 0.03f;
		player_bar.AnchorY  = 0.05f;
		player_bar.Width    = 300.0f;
		player_bar.Height   = 24.0f;
		player_bar.ColorR   = 0.25f;
		player_bar.ColorG   = 0.9f;
		player_bar.ColorB   = 0.3f;
		m_Model.Elements.push_back(player_bar);

		UIElementDesc boss_bar{};
		boss_bar.Id      = "default_boss_hp";
		boss_bar.Type    = "Sprite";
		boss_bar.Name    = "BossHP";
		boss_bar.ImageId  = FALLBACK_IMAGE_PATH;
		boss_bar.AnchorX = 0.5f;
		boss_bar.AnchorY = 0.04f;
		boss_bar.OffsetX = -250.0f; // 中央寄せ(幅500の半分を左へ).
		boss_bar.Width   = 500.0f;
		boss_bar.Height  = 20.0f;
		boss_bar.ColorR  = 0.9f;
		boss_bar.ColorG  = 0.25f;
		boss_bar.ColorB  = 0.25f;
		m_Model.Elements.push_back(boss_bar);

		CacheBaseWidths();
		m_IsLoaded = true;
	}

	bool IsLoaded() const noexcept { return m_IsLoaded; }
	const UILayoutModel& GetModel() const noexcept { return m_Model; }
	UILayoutModel&       GetModel() noexcept { return m_Model; }

	/**********************************************************
	* @brief     : ゲーム値をHUDに反映.
	* @param[in] : Snapshot  HPの割合.
	* @param[in] : DeltaTime 前回からの経過時間(秒).
	**********************************************************/
	void BindGameValues(const UIHudSnapshot& Snapshot, float DeltaTime = 0.0f)
	{
		UpdateHealthTrail(m_PlayerHealthTrail, Snapshot.PlayerHpRatio, DeltaTime);
		UpdateHealthTrail(m_BossHealthTrail, Snapshot.BossHpRatio, DeltaTime);

		for (UIElementDesc& element : m_Model.Elements)
		{
			float ratio = 0.0f;
			if      (element.Name == "PlayerHP") { ratio = Snapshot.PlayerHpRatio; }
			else if (element.Name == "BossHP")   { ratio = Snapshot.BossHpRatio; }
			else { continue; }

			if (!std::isfinite(ratio)) { continue; }

			const auto it = m_BaseWidths.find(element.Id);
			const float base_width = (it != m_BaseWidths.end()) ? it->second : element.Width;
			element.Width = base_width * std::clamp(ratio, 0.0f, 1.0f);
		}
	}

	/**********************************************************
	* @brief         : レイアウトを描画.
	* @param[in,out] : Renderer         描画に使うレンダラー.
	* @param[in]     : EntranceProgress HUDの表示進行度(0〜1).
	**********************************************************/
	void Draw(SpriteRenderer& Renderer, float EntranceProgress = 1.0f);

private:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : HP減少時の残量表示を管理する.
	**********************************************************************************/
	struct HealthTrail final
	{
		bool  Initialized = false; // 初期値を設定済みか.
		float Target      = 1.0f;  // 更新先のHP割合.
		float Start       = 1.0f;  // 減少表示の開始割合.
		float Ratio       = 1.0f;  // 現在の表示割合.
		float Elapsed     = 0.0f;  // 減少開始からの経過時間(秒).
	};

	static void UpdateHealthTrail(HealthTrail& Trail, float Ratio, float DeltaTime) noexcept
	{
		if (!std::isfinite(Ratio)) { return; }
		const float ratio = std::clamp(Ratio, 0.0f, 1.0f);
		if (!Trail.Initialized || ratio > Trail.Target) {
			Trail = { true, ratio, ratio, ratio, 0.0f };
			return;
		}
		if (ratio < Trail.Target) {
			Trail.Start = Trail.Ratio;
			Trail.Target = ratio;
			Trail.Elapsed = 0.0f;
			return;
		}
		if (!std::isfinite(DeltaTime) || DeltaTime <= 0.0f) { return; }

		constexpr float hold_duration = 1.0f;
		constexpr float ease_duration = 0.5f;
		Trail.Elapsed = (std::min)(Trail.Elapsed + DeltaTime, hold_duration + ease_duration);
		if (Trail.Elapsed <= hold_duration) {
			Trail.Ratio = Trail.Start;
		}
		else if (Trail.Elapsed >= hold_duration + ease_duration) {
			Trail.Ratio = Trail.Target;
		}
		else {
			const float t = (Trail.Elapsed - hold_duration) / ease_duration;
			const float eased = 1.0f - std::pow(2.0f, -10.0f * t);
			Trail.Ratio = Trail.Start + (Trail.Target - Trail.Start) * eased;
		}
	}

	// HPバー化で幅を書き換えるため、読み込み時の基準幅を要素IDごとに記録する.
	void CacheBaseWidths()
	{
		for (const UIElementDesc& element : m_Model.Elements)
		{
			m_BaseWidths[element.Id] = element.Width;
		}
	}

	UILayoutModel m_Model;                     // 起動時に1度だけ解析したレイアウト.
	std::map<std::string, float> m_BaseWidths; // 要素ID→基準幅(HPバーの満タン時幅).
	HealthTrail m_PlayerHealthTrail;           // 主人公のダメージ残量.
	HealthTrail m_BossHealthTrail;             // ボスのダメージ残量.
	bool m_IsLoaded;                          // layout.jsonまたは既定表示のいずれかが読み込まれた.
};
