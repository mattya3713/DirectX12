#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <DirectXMath.h>

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateID.h"
#include "00_Game/60_Combat/CombatTuning.h"

namespace ActionTimelineSettings {
	inline constexpr char ATTACK_0_FILE[] = "AttackCombo_0.json";
	inline constexpr char ATTACK_1_FILE[] = "AttackCombo_1.json";
	inline constexpr char ATTACK_2_FILE[] = "AttackCombo_2.json";
	inline constexpr char ATTACK_0_PATH[] = "Data/Json/Player/AttackCombo/AttackCombo_0.json";
	inline constexpr char ATTACK_1_PATH[] = "Data/Json/Player/AttackCombo/AttackCombo_1.json";
	inline constexpr char ATTACK_2_PATH[] = "Data/Json/Player/AttackCombo/AttackCombo_2.json";
	inline constexpr char DODGE_FILE[]    = "Data/Json/Player/DodgeTimeline.json";
	inline constexpr char DODGE_CLIP[]    = "player_attack1";

	// 3段目の1ミリ秒判定窓を損なわない最小長さ(秒).
	inline constexpr float MIN_COLLIDER_WINDOW_DURATION = 0.001f;

	inline constexpr DirectX::XMFLOAT3 PLAYER_RIGHT_START{0.0281546f, 0.0442510f, 0.1726392f};
	inline constexpr DirectX::XMFLOAT3 PLAYER_RIGHT_END{0.2600411f, -0.0221226f, -0.7987245f};
	inline constexpr DirectX::XMFLOAT3 PLAYER_LEFT_START{0.2479683f, 0.0496097f, -0.7949540f};
	inline constexpr DirectX::XMFLOAT3 PLAYER_LEFT_END{0.0278950f, -0.0433723f, 0.1703810f};
	inline constexpr float PLAYER_RIGHT_RADIUS = 0.1277123f;
	inline constexpr float PLAYER_LEFT_RADIUS  = 0.1415385f;

	// ステートごとに編集可能な項目の分類フラグ.
	enum class StateCapability : std::uint32_t
	{
		None          = 0,
		Editable      = 1u << 0, // 編集・プレビュー・保存に対応済み.
		ClipAndSpeed  = 1u << 1, // クリップ・再生倍率・入口ブレンド.
		AttackMotion  = 1u << 2, // 攻撃の踏み込み距離・踏み込み区間割合.
		DodgeMotion   = 1u << 3, // 回避の距離・継続時間・回避曲線/等速.
		SwordWindows  = 1u << 4, // 左右の剣の判定位置/半径・判定窓.
		ComboTiming   = 1u << 5, // コンボ受付開始・最短遷移・終了時刻.
		Invincibility = 1u << 6, // 無敵の開始・終了.
	};

	/**********************************************************
	* @brief     : ステート能力フラグを合成する.
	* @param[in] : A 左辺フラグ.
	* @param[in] : B 右辺フラグ.
	* @return    : std::uint32_t 合成したビットマスク.
	**********************************************************/
	constexpr std::uint32_t CombineCapabilities(StateCapability A, StateCapability B) noexcept
	{
		return static_cast<std::uint32_t>(A) | static_cast<std::uint32_t>(B);
	}

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/12/01.
	* @brief     : ステートIDに紐づく表示名・設定先・編集可能項目の定義.
	**********************************************************************************/
	struct StateDescriptor final
	{
		PlayerState::eID StateId;           // ステートID(選択の基準).
		const char8_t*   DisplayName;       // 一覧・ヘッダー用の表示名(UTF-8).
		const char*      SettingsPath;      // 設定JSONパス(未対応は空文字).
		const char*      SelectionKey;      // 既存のファイル名/識別キー.
		const char*      DefaultClip;       // 既定のアニメーションクリップ名.
		std::uint32_t    Capabilities;      // 対応している編集項目のビット論理和.
		const char8_t*   UnsupportedNotice; // 未対応ステートの案内文(UTF-8).

		// 指定した編集項目に対応しているか.
		constexpr bool HasCapability(StateCapability Capability) const noexcept
		{
			return (Capabilities & static_cast<std::uint32_t>(Capability)) != 0u;
		}

		// 現在編集可能なステートか.
		constexpr bool IsEditable() const noexcept
		{
			return HasCapability(StateCapability::Editable);
		}
	};

	inline constexpr std::uint32_t ATTACK_STATE_CAPABILITIES =
		static_cast<std::uint32_t>(StateCapability::Editable) |
		static_cast<std::uint32_t>(StateCapability::ClipAndSpeed) |
		static_cast<std::uint32_t>(StateCapability::AttackMotion) |
		static_cast<std::uint32_t>(StateCapability::SwordWindows) |
		static_cast<std::uint32_t>(StateCapability::ComboTiming);

	inline constexpr std::uint32_t DODGE_STATE_CAPABILITIES =
		static_cast<std::uint32_t>(StateCapability::Editable) |
		static_cast<std::uint32_t>(StateCapability::ClipAndSpeed) |
		static_cast<std::uint32_t>(StateCapability::DodgeMotion) |
		static_cast<std::uint32_t>(StateCapability::Invincibility);

	// プレイヤーステート定義一覧(新しいステートはここへ能力と設定先を足す).
	inline constexpr std::array<StateDescriptor, 9> STATE_DESCRIPTORS{{
		{
			PlayerState::eID::AttackCombo_0,
			u8"通常攻撃 1段目",
			ATTACK_0_PATH,
			ATTACK_0_FILE,
			"player_attack1",
			ATTACK_STATE_CAPABILITIES,
			u8""
		},
		{
			PlayerState::eID::AttackCombo_1,
			u8"通常攻撃 2段目",
			ATTACK_1_PATH,
			ATTACK_1_FILE,
			"player_attack2",
			ATTACK_STATE_CAPABILITIES,
			u8""
		},
		{
			PlayerState::eID::AttackCombo_2,
			u8"通常攻撃 3段目",
			ATTACK_2_PATH,
			ATTACK_2_FILE,
			"player_attack3",
			ATTACK_STATE_CAPABILITIES,
			u8""
		},
		{
			PlayerState::eID::DodgeExecute,
			u8"通常回避",
			DODGE_FILE,
			"DodgeExecute",
			DODGE_CLIP,
			DODGE_STATE_CAPABILITIES,
			u8""
		},
		{
			PlayerState::eID::Idle,
			u8"待機",
			"",
			"Idle",
			"dual_sword_ue_idle_fk_v1",
			0u,
			u8"未対応（次期対象）"
		},
		{
			PlayerState::eID::Run,
			u8"走り",
			"",
			"Run",
			"dual_sword_ue_run_fk_v1",
			0u,
			u8"未対応（次期対象）"
		},
		{
			PlayerState::eID::KnockBack,
			u8"被弾",
			"",
			"KnockBack",
			"",
			0u,
			u8"未対応（次期対象）"
		},
		{
			PlayerState::eID::Parry,
			u8"パリィ",
			"",
			"Parry.json",
			"player_parry",
			0u,
			u8"未対応（専用項目定義後）"
		},
		{
			PlayerState::eID::SpecialMove,
			u8"必殺技",
			"",
			"SpecialMove",
			"",
			0u,
			u8"未対応（専用項目定義後）"
		},
	}};

	// 登録済みステート一覧を取得する.
	inline std::span<const StateDescriptor> GetStateDescriptors() noexcept
	{
		return STATE_DESCRIPTORS;
	}

	// ステートIDから定義を検索する.
	inline const StateDescriptor* FindStateDescriptor(PlayerState::eID StateId) noexcept
	{
		for (const StateDescriptor& descriptor : STATE_DESCRIPTORS)
		{
			if (descriptor.StateId == StateId) { return &descriptor; }
		}
		return nullptr;
	}

	// 設定ファイルパスまたは識別キーから定義を検索する.
	inline const StateDescriptor* FindStateDescriptorByPath(const std::filesystem::path& Path) noexcept
	{
		const std::string filename = Path.filename().string();
		const std::string generic  = Path.generic_string();
		for (const StateDescriptor& descriptor : STATE_DESCRIPTORS)
		{
			if (descriptor.SelectionKey[0] != '\0' &&
				(filename == descriptor.SelectionKey || generic == descriptor.SelectionKey))
			{
				return &descriptor;
			}
			if (descriptor.SettingsPath[0] != '\0' &&
				(generic == descriptor.SettingsPath ||
				 filename == std::filesystem::path(descriptor.SettingsPath).filename().string()))
			{
				return &descriptor;
			}
		}
		return nullptr;
	}

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/12/01.
	* @brief     : 左右それぞれの剣判定の半径倍率と中心線オフセット.
	**********************************************************************************/
	struct SwordConfig final
	{
		SwordConfig() noexcept
			: RightRadiusScale	{ 1.0f }
			, RightShift		{ 0.0f }
			, LeftRadiusScale	{ 1.0f }
			, LeftShift			{ 0.0f }
		{
		}

		bool operator==(const SwordConfig& Other) const noexcept
		{
			return RightRadiusScale == Other.RightRadiusScale &&
				RightShift == Other.RightShift &&
				LeftRadiusScale == Other.LeftRadiusScale &&
				LeftShift == Other.LeftShift;
		}

		// すべて既定値のままか.
		bool IsDefault() const noexcept
		{
			return RightRadiusScale == 1.0f && RightShift == 0.0f &&
				LeftRadiusScale == 1.0f && LeftShift == 0.0f;
		}

		float RightRadiusScale; // 右剣の判定半径倍率.
		float RightShift;       // 右剣の中心線オフセット.
		float LeftRadiusScale;  // 左剣の判定半径倍率.
		float LeftShift;        // 左剣の中心線オフセット.
	};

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

		std::string Clip;      // 再生クリップの名前.
		float       Speed;     // 基準再生倍率.
		float       Blend;     // 入口のブレンド時間(秒).
		float       Distance;  // 本体の移動距離.
		float       Duration;  // 回避の状態時間(秒).
		float       RushPhase; // 攻撃の踏み込み区間の割合.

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

	// JSONから左右の剣設定を読み取る(旧共通キーもフォールバックとして扱う).
	inline SwordConfig ReadSwordConfig(const nlohmann::json& Node)
	{
		SwordConfig config{};
		if (!Node.is_object()) { return config; }
		const float shared_radius = Number(Node, "SwordRadiusScale", 1.0f, 0.1f, 4.0f);
		const float shared_shift  = Number(Node, "SwordShift", 0.0f, -1.0f, 1.0f);
		config.RightRadiusScale = Number(Node, "RightSwordRadiusScale", shared_radius, 0.1f, 4.0f);
		config.RightShift       = Number(Node, "RightSwordShift", shared_shift, -1.0f, 1.0f);
		config.LeftRadiusScale  = Number(Node, "LeftSwordRadiusScale", shared_radius, 0.1f, 4.0f);
		config.LeftShift        = Number(Node, "LeftSwordShift", shared_shift, -1.0f, 1.0f);
		return config;
	}

	// JSONオブジェクトに剣設定キーが含まれているか.
	inline bool HasSwordKeys(const nlohmann::json& Node)
	{
		if (!Node.is_object()) { return false; }
		return Node.contains("SwordRadiusScale") || Node.contains("SwordShift") ||
			Node.contains("RightSwordRadiusScale") || Node.contains("RightSwordShift") ||
			Node.contains("LeftSwordRadiusScale") || Node.contains("LeftSwordShift");
	}

	/**********************************************************
	* @brief        : JSONへ左右の剣設定を書き出す(無変更かつ未設定時は汚さない).
	* @param[in,out]: OutNode 書き出し先JSONオブジェクト.
	* @param[in]    : Config  保存する剣設定.
	**********************************************************/
	inline void WriteSwordConfig(nlohmann::json& OutNode, const SwordConfig& Config)
	{
		if (Config.IsDefault() && !HasSwordKeys(OutNode)) { return; }
		OutNode["RightSwordRadiusScale"] = Config.RightRadiusScale;
		OutNode["RightSwordShift"]       = Config.RightShift;
		OutNode["LeftSwordRadiusScale"]  = Config.LeftRadiusScale;
		OutNode["LeftSwordShift"]        = Config.LeftShift;
		if (Config.RightRadiusScale == Config.LeftRadiusScale && Config.RightShift == Config.LeftShift)
		{
			OutNode["SwordRadiusScale"] = Config.RightRadiusScale;
			OutNode["SwordShift"]       = Config.RightShift;
		}
		else
		{
			OutNode.erase("SwordRadiusScale");
			OutNode.erase("SwordShift");
		}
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
	* @brief     : コンボ補正込みの戦闘中アニメーション再生速度を算出する.
	* @param[in] : BaseClipSpeed エディターで設定した基準再生倍率(0以下は従来設定).
	* @param[in] : ComboCount    現在のコンボ数(0以上).
	* @return    : float         実戦で適用される再生速度.
	**********************************************************/
	inline float CalcCombatPlaybackSpeed(float BaseClipSpeed, int ComboCount) noexcept
	{
		const CombatTuningData& tuning = CombatTuning::Get();
		float base = tuning.AttackBaseSpeed;
		if (!std::isfinite(base) || base < 0.5f || base > 2.5f) { base = 1.0f; }
		const float combo = static_cast<float>((std::max)(0, ComboCount));
		const float bonus = (std::min)(combo * tuning.ComboSpeedPerCombo, tuning.ComboSpeedMaxBonus);
		float speed = base * (1.0f + bonus);
		if (std::isfinite(BaseClipSpeed) && BaseClipSpeed > 0.0f)
		{
			speed *= BaseClipSpeed / CombatTuningData{}.AttackBaseSpeed;
		}
		return std::isfinite(speed) ? speed : 1.0f;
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
