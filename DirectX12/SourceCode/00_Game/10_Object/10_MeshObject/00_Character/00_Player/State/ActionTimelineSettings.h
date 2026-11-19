#pragma once

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>
#include <DirectXMath.h>

#include "00_Game/60_Combat/CombatTuning.h"

namespace ActionTimelineSettings {
	inline constexpr char ATTACK_0_FILE[] = "AttackCombo_0.json";
	inline constexpr char DODGE_FILE[] = "Data/Json/Player/DodgeTimeline.json";
	inline constexpr char DODGE_CLIP[] = "player_attack1";
	inline constexpr DirectX::XMFLOAT3 PLAYER_RIGHT_START{0.0281546f,0.0442510f,0.1726392f};
	inline constexpr DirectX::XMFLOAT3 PLAYER_RIGHT_END{0.2600411f,-0.0221226f,-0.7987245f};
	inline constexpr DirectX::XMFLOAT3 PLAYER_LEFT_START{0.2479683f,0.0496097f,-0.7949540f};
	inline constexpr DirectX::XMFLOAT3 PLAYER_LEFT_END{0.0278950f,-0.0433723f,0.1703810f};
	inline constexpr float PLAYER_RIGHT_RADIUS = 0.1277123f;
	inline constexpr float PLAYER_LEFT_RADIUS = 0.1415385f;

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/19.
	* @brief     : アクション開始時に確定する再生・本体移動・判定の設定.
	**********************************************************************************/
	struct Tracks final
	{
		Tracks()
			: Clip				{}
			, Speed				{ 1.0f }
			, Blend				{ 0.2f }
			, Distance			{}
			, Duration			{}
			, RushPhase			{ 1.0f }
			, InvincibleStart	{}
			, InvincibleEnd		{}
			, UseDodgeCurve		{ true }
		{
		}

		std::string Clip;        // 再生クリップの名前.
		float       Speed;       // 基準再生倍率.
		float       Blend;       // 入口のブレンド時間(秒).
		float       Distance;    // 本体の移動距離.
		float       Duration;    // 回避の状態時間(秒).
		float       RushPhase;   // 攻撃の踏み込み区間の割合.

		float InvincibleStart; // 無敵区間の始点(秒).
		float InvincibleEnd;   // 無敵区間の終点(秒. この時刻は含まない).
		bool  UseDodgeCurve;   // 既存回避の移動曲線を使う.
	};

	// 既定の回避は従来の戦闘設定と同じ値を使う.
	inline Tracks DodgeDefaults()
	{
		Tracks tracks{};
		tracks.Clip = DODGE_CLIP;
		tracks.Duration = CombatTuning::Get().DodgeDuration;
		tracks.Speed = DodgeRootMotion::AnimationDuration / tracks.Duration;
		tracks.Blend = DodgeRootMotion::EntryBlendDuration;
		tracks.Distance = CombatTuning::Get().DodgeDistance;
		tracks.InvincibleEnd = tracks.Duration;
		return tracks;
	}

	// 欠損・破損は呼び出し側で既定値へ戻す.
	inline nlohmann::json Read(const std::filesystem::path& Path)
	{
		std::ifstream stream{Path};
		return stream ? nlohmann::json::parse(stream, nullptr, false) : nlohmann::json{};
	}

	/**********************************************************
	* @brief     : 指定範囲内の設定値を取得する.
	* @param[in] : Node     設定JSON.
	* @param[in] : Key      項目名.
	* @param[in] : Fallback 値が無効な場合の既定値.
	* @param[in] : Min      許容する最小値.
	* @param[in] : Max      許容する最大値.
	* @return    : float    範囲内の値. 無効な場合は既定値.
	**********************************************************/
	inline float Number(const nlohmann::json& Node, const char* Key, float Fallback, float Min, float Max)
	{
		const auto it = Node.find(Key);
		if (it == Node.end() || !it->is_number()) { return Fallback; }
		const float value = it->get<float>();
		return std::isfinite(value) && value >= Min && value <= Max ? value : Fallback;
	}

	// 指定された項目だけを回避の既定値へ反映.
	inline Tracks ReadDodge(const nlohmann::json& Node)
	{
		Tracks tracks = DodgeDefaults();
		if (!Node.is_object()) { return tracks; }
		const auto clip = Node.find("AnimationClip");
		if (clip != Node.end() && clip->is_string() && !clip->get_ref<const std::string&>().empty()) {
			tracks.Clip = clip->get<std::string>();
		}
		tracks.Duration = Number(Node, "Duration", tracks.Duration, 0.05f, 5.0f);
		tracks.Speed = Number(Node, "AnimationSpeed", DodgeRootMotion::AnimationDuration / tracks.Duration, 0.01f, 60.0f);
		tracks.Blend = Number(Node, "EntryBlend", tracks.Blend, 0.001f, 0.2f);
		tracks.Distance = Number(Node, "Distance", tracks.Distance, 0.0f, 100.0f);
		tracks.InvincibleStart = Number(Node, "InvincibleStart", 0.0f, 0.0f, tracks.Duration);
		tracks.InvincibleEnd = Number(Node, "InvincibleEnd", tracks.Duration, tracks.InvincibleStart, tracks.Duration);
		const auto curve = Node.find("UseDodgeCurve");
		if (curve != Node.end() && curve->is_boolean()) { tracks.UseDodgeCurve = curve->get<bool>(); }
		return tracks;
	}

	/**********************************************************
	* @brief     : 通常回避の無敵区間内か判定する.
	* @param[in] : Settings 回避設定.
	* @param[in] : Seconds  回避開始からの経過秒数.
	* @return    : bool     開始以上かつ終了未満ならtrue.
	**********************************************************/
	inline bool IsInvincible(const Tracks& Settings, float Seconds) noexcept
	{
		return Seconds >= Settings.InvincibleStart && Seconds < Settings.InvincibleEnd;
	}

	/**********************************************************
	* @brief     : 通常回避の累積移動距離を算出する.
	* @param[in] : Settings 回避設定.
	* @param[in] : Seconds  回避開始からの経過秒数.
	* @return    : float    開始位置からの水平移動距離.
	**********************************************************/
	inline float DodgeDistanceAt(const Tracks& Settings, float Seconds) noexcept
	{
		const float progress = std::clamp(Seconds / Settings.Duration, 0.0f, 1.0f);
		return Settings.Distance * (Settings.UseDodgeCurve ? DodgeRootMotion::Sample(progress) : progress);
	}

	/**********************************************************
	* @brief     : 攻撃中の踏み込み進捗を算出する.
	* @param[in] : Seconds  攻撃開始からの経過秒数.
	* @param[in] : Duration 攻撃全体の秒数.
	* @param[in] : Phase    踏み込み区間が占める割合.
	* @return    : float    移動済み距離の割合(0〜1).
	**********************************************************/
	inline float AttackRushRatio(float Seconds, float Duration, float Phase) noexcept
	{
		const float progress = std::clamp(Seconds / (Duration * Phase), 0.0f, 1.0f);
		const float remainder = 1.0f - progress;
		return Phase >= 1.0f ? progress : 1.0f - remainder * remainder * remainder;
	}

	/**********************************************************
	* @brief        : 剣の判定位置と太さを調整する.
	* @param[in,out]: Shape       剣判定の区間と半径.
	* @param[in]    : RadiusScale 判定の半径倍率.
	* @param[in]    : Shift       中心線の長さに対する移動量.
	**********************************************************/
	template<typename Segment>
	void AdjustSword(Segment& Shape, float RadiusScale, float Shift) noexcept
	{
		const float x = (Shape.End.x - Shape.Start.x) * Shift;
		const float y = (Shape.End.y - Shape.Start.y) * Shift;
		const float z = (Shape.End.z - Shape.Start.z) * Shift;
		Shape.Start.x += x;
		Shape.End.x += x;
		Shape.Start.y += y;
		Shape.End.y += y;
		Shape.Start.z += z;
		Shape.End.z += z;
		Shape.Radius *= RadiusScale;
	}
} // namespace ActionTimelineSettings
