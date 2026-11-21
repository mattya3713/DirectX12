#pragma once

#include <filesystem>

#include "json/json.hpp"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/30_Dodge/DodgeRootMotion.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 戦闘パラメータの既定値と調整値.
**********************************************************************************/

struct CombatTuningData final
{
	CombatTuningData() noexcept
		: ComboRushDistance             { 2.5f }
		, HitPushDistance               { 0.15f }
		, ComboSpeedPerCombo            { 0.01f }
		, ComboSpeedMaxBonus            { 0.2f }
		, AttackBaseSpeed               { 1.6f }
		, ComboRushPhaseRatio           { 1.0f }
		, Attack0Amount                 { 25.0f }
		, Attack1Amount                 { 30.0f }
		, Attack2Amount                 { 40.0f }
		, ParryMaxWaitTime              { 1.5f }
		, DodgeDistance                 { DodgeRootMotion::Distance }
		, DodgeDuration                 { DodgeRootMotion::Duration }
		, ParryStaggerExtraDuration     { 0.5f }
		, ParryStaggerKnockBackSpeed    { 10.0f }
		, HitStopScale                  { 0.05f }
		, HitStopDuration               { 0.08f }
		, ParrySlowScale                { 0.25f }
		, ParrySlowDuration             { 0.4f }
		, JustDodgeRadius               { 2.2f }
		, Boss1Windup                   { 0.874f }
		, Boss1Active                   { 0.658f }
		, Boss1Recovery                 { 3.15f / 7.644f }
		, Boss1Amount                   { 25.0f }
		, Boss2Windup                   { 0.9f }
		, Boss2Active                   { 0.25f }
		, Boss2Recovery                 { 0.6f }
		, Boss2Amount                   { 40.0f }
		, BeamWindup                    { 1.0f }
		, BeamActive                    { 0.6f }
		, BeamRecovery                  { 3.4166667f }
		, BeamAmount                    { 15.0f }
		, JumpCrouch                    { 1.343f + (4.25f - 1.343f * 1.829f) / 1.5f }
		, JumpAirTime                   { 0.8f }
		, JumpHeight                    { 10.0f * (1.36f / 3.0f) }
		, JumpLandingActiveBefore       { (1.343f + (4.25f - 1.343f * 1.829f) / 1.5f) + 0.25f + 0.189f - 2.661f }
		, JumpLandingActiveAfter        { 0.95f / 1.5f - 0.25f - 0.189f }
		, JumpRecovery                  { 3.85f / 1.5f }
		, JumpAmount                    { 30.0f }
		, SpinWindup                    { 1.574f }
		, SpinActive                    { 2.778f }
		, SpinRecovery                  { 2.75f / 1.5f }
		, SpinAmount                    { 20.0f }
	{
	}

	// ----- Player攻撃(コンボ) -----
	float ComboRushDistance;   // 攻撃開始時の突進距離.
	float HitPushDistance;     // ヒット成立時の前進食い込み距離(最終段のみ適用、単発).
	float ComboSpeedPerCombo;  // コンボ数あたりの速度補正.
	float ComboSpeedMaxBonus;  // 速度補正の上限.
	float AttackBaseSpeed;     // 通常攻撃の再生基準倍率.
	float ComboRushPhaseRatio; // 突進を前寄せする割合.
	float Attack0Amount;       // AttackCombo_0 攻撃力.
	float Attack1Amount;       // AttackCombo_1 攻撃力.
	float Attack2Amount;       // AttackCombo_2 攻撃力.

	// ----- Player防御 -----
	float ParryMaxWaitTime; // パリィ構えの最大持続(秒).
	float DodgeDistance;    // PlayerのScale1.36での移動距離.
	float DodgeDuration;    // 回避移動時間(秒).

	// ----- パリィ成立報酬(Boss硬直延長) -----
	float ParryStaggerExtraDuration;  // パリィ成立後、Boss硬直をPlayer反応時間からさらに延長する時間(秒).
	float ParryStaggerKnockBackSpeed; // 硬直中のBossへ攻撃を命中させた時の吹き飛び初速.

	// ----- 演出(時間スケール) -----
	float HitStopScale;      // ヒットストップの時間スケール.
	float HitStopDuration;   // ヒットストップの長さ(秒).
	float ParrySlowScale;    // パリィ成立スローモーションのスケール.
	float ParrySlowDuration; // パリィ成立スローモーションの長さ(秒).

	// ----- JustDodge -----
	float JustDodgeRadius; // 回避中に敵攻撃判定がこの距離内を通るとJust成立(接触半径1.5+猶予分).

	// ----- Boss攻撃1(boss_attack1) -----
	float Boss1Windup;
	float Boss1Active;
	float Boss1Recovery;
	float Boss1Amount;

	// Boss攻撃2(boss_attack2).
	float Boss2Windup;
	float Boss2Active;
	float Boss2Recovery;
	float Boss2Amount;

	// Bossビーム(boss_beem1).
	float BeamWindup;
	float BeamActive;
	float BeamRecovery;
	float BeamAmount;

	// Boss跳躍攻撃(boss_jump_attack1).
	float JumpCrouch;
	float JumpAirTime; // 横移動の上限. クリップ終端なら先に止まる.
	float JumpHeight;
	// 旧プリセット互換用. 接地の一撃には使用しない.
	float JumpLandingActiveBefore;
	float JumpLandingActiveAfter;
	float JumpRecovery;
	float JumpAmount;

	// Boss回転攻撃(boss_spin_attack1).
	float SpinWindup;
	float SpinActive;
	float SpinRecovery;
	float SpinAmount;
};

// nlohmann相互変換(ADL. プリセットJSONの保存/読込で使用).
void from_json(const nlohmann::json& Data, CombatTuningData& Tuning);
void to_json(nlohmann::json& Data, const CombatTuningData& Tuning);

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 戦闘パラメータの管理と保存を行う.
**********************************************************************************/
class CombatTuning final
{
public:
	CombatTuning() = delete;

	// 戦闘パラメータの設定.
	static CombatTuningData& Get() noexcept;

	// 既定値へ戻す.
	static void ResetToDefaults() noexcept;

	// 調整値をエディタの範囲内に収める.
	static void ClampToValidRange(CombatTuningData& Tuning) noexcept;

	// プリセットをJSONへ保存.
	static bool Save(const std::filesystem::path& Path);
	// プリセットをJSONから読み込む.
	static bool Load(const std::filesystem::path& Path);
};
