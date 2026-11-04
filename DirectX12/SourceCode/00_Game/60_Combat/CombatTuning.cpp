#include "CombatTuning.h"

#include <cmath>
#include <fstream>

#include "json/json.hpp"

namespace {

	// 既定値(旧ハードコード値と同一. ResetToDefaultsで復元される).
	const CombatTuningData& Defaults() noexcept
	{
		static const CombatTuningData defaults{};
		return defaults;
	}

} // namespace

// 戦闘パラメータの取得.
CombatTuningData& CombatTuning::Get() noexcept
{
	static CombatTuningData tuning{};
	return tuning;
}

// 既定値へ戻す.
void CombatTuning::ResetToDefaults() noexcept
{
	Get() = Defaults();
}

// フィールドをエディタの範囲内に収める.
namespace {

	// NaNを既定値へ戻し、上下限に収める.
	void ClampField(float& Value, float Min, float Max, float Default) noexcept
	{
		if (std::isnan(Value)) { Value = Default; return; }
		if (Value < Min) { Value = Min; }
		if (Value > Max) { Value = Max; }
	}

	// 非有限は既定へ、範囲外は上下限へ(比較用の2項目).
	void ClampFieldOrDefault(float& Value, float Min, float Max, float Default) noexcept
	{
		if (!std::isfinite(Value)) { Value = Default; return; }
		if (Value < Min) { Value = Min; }
		if (Value > Max) { Value = Max; }
	}

}

// 各調整値を範囲内に収める.
void CombatTuning::ClampToValidRange(CombatTuningData& Tuning) noexcept
{
	ClampField(Tuning.ComboRushDistance,  0.0f, 10.0f, Defaults().ComboRushDistance);
	ClampField(Tuning.HitPushDistance,    0.0f, 3.0f, Defaults().HitPushDistance);
	ClampField(Tuning.ComboSpeedPerCombo, 0.0f, 0.2f, Defaults().ComboSpeedPerCombo);
	ClampField(Tuning.ComboSpeedMaxBonus, 0.0f, 1.0f, Defaults().ComboSpeedMaxBonus);
	ClampFieldOrDefault(Tuning.AttackBaseSpeed, 0.5f, 2.5f, Defaults().AttackBaseSpeed);
	ClampFieldOrDefault(Tuning.ComboRushPhaseRatio, 0.1f, 1.0f, Defaults().ComboRushPhaseRatio);
	ClampField(Tuning.Attack0Amount,      0.0f, 200.0f, Defaults().Attack0Amount);
	ClampField(Tuning.Attack1Amount,      0.0f, 200.0f, Defaults().Attack1Amount);
	ClampField(Tuning.Attack2Amount,      0.0f, 200.0f, Defaults().Attack2Amount);

	ClampField(Tuning.ParryMaxWaitTime, 0.0f, 5.0f, Defaults().ParryMaxWaitTime);
	ClampField(Tuning.DodgeDistance,    1.0f, 50.0f, Defaults().DodgeDistance);
	ClampField(Tuning.DodgeDuration,    0.05f, 5.0f, Defaults().DodgeDuration);

	ClampField(Tuning.ParryStaggerExtraDuration,  0.0f, 2.0f, Defaults().ParryStaggerExtraDuration);
	ClampField(Tuning.ParryStaggerKnockBackSpeed, 0.0f, 50.0f, Defaults().ParryStaggerKnockBackSpeed);

	ClampField(Tuning.HitStopScale,        0.0f, 1.0f, Defaults().HitStopScale);
	ClampField(Tuning.HitStopDuration,     0.0f, 0.5f, Defaults().HitStopDuration);
	ClampField(Tuning.ParrySlowScale,      0.0f, 1.0f, Defaults().ParrySlowScale);
	ClampField(Tuning.ParrySlowDuration,   0.0f, 2.0f, Defaults().ParrySlowDuration);
	ClampField(Tuning.JustDodgeRadius,     0.0f, 5.0f, Defaults().JustDodgeRadius);

	ClampField(Tuning.Boss1Windup,   0.0f, 5.0f, Defaults().Boss1Windup);
	ClampField(Tuning.Boss1Active,   0.0f, 3.0f, Defaults().Boss1Active);
	ClampField(Tuning.Boss1Recovery, 0.0f, 5.0f, Defaults().Boss1Recovery);
	ClampField(Tuning.Boss1Amount,   0.0f, 200.0f, Defaults().Boss1Amount);

	ClampField(Tuning.Boss2Windup,   0.0f, 5.0f, Defaults().Boss2Windup);
	ClampField(Tuning.Boss2Active,   0.0f, 3.0f, Defaults().Boss2Active);
	ClampField(Tuning.Boss2Recovery, 0.0f, 5.0f, Defaults().Boss2Recovery);
	ClampField(Tuning.Boss2Amount,   0.0f, 200.0f, Defaults().Boss2Amount);

	ClampField(Tuning.BeamWindup,    0.0f, 5.0f, Defaults().BeamWindup);
	ClampField(Tuning.BeamActive,    0.0f, 3.0f, Defaults().BeamActive);
	ClampField(Tuning.BeamRecovery,  0.0f, 5.0f, Defaults().BeamRecovery);
	ClampField(Tuning.BeamAmount,    0.0f, 200.0f, Defaults().BeamAmount);

	ClampField(Tuning.JumpCrouch,              0.0f, 3.0f, Defaults().JumpCrouch);
	ClampField(Tuning.JumpAirTime,             0.1f, 3.0f, Defaults().JumpAirTime);
	ClampField(Tuning.JumpHeight,              0.1f, 10.0f, Defaults().JumpHeight);
	ClampField(Tuning.JumpLandingActiveBefore, 0.0f, 1.0f, Defaults().JumpLandingActiveBefore);
	ClampField(Tuning.JumpLandingActiveAfter,  0.0f, 1.0f, Defaults().JumpLandingActiveAfter);
	ClampField(Tuning.JumpRecovery,            0.0f, 3.0f, Defaults().JumpRecovery);
	ClampField(Tuning.JumpAmount,              0.0f, 200.0f, Defaults().JumpAmount);

	ClampField(Tuning.SpinWindup,   0.0f, 5.0f, Defaults().SpinWindup);
	ClampField(Tuning.SpinActive,   0.0f, 3.0f, Defaults().SpinActive);
	ClampField(Tuning.SpinRecovery, 0.0f, 5.0f, Defaults().SpinRecovery);
	ClampField(Tuning.SpinAmount,   0.0f, 200.0f, Defaults().SpinAmount);
}

// 欠損した項目は既定値を使って読み込む.
void from_json(const nlohmann::json& Data, CombatTuningData& Tuning)
{
	Tuning.ComboRushDistance  = Data.value("ComboRushDistance",  Defaults().ComboRushDistance);
	Tuning.HitPushDistance    = Data.value("HitPushDistance",    Defaults().HitPushDistance);
	Tuning.ComboSpeedPerCombo = Data.value("ComboSpeedPerCombo", Defaults().ComboSpeedPerCombo);
	Tuning.ComboSpeedMaxBonus = Data.value("ComboSpeedMaxBonus", Defaults().ComboSpeedMaxBonus);
	Tuning.AttackBaseSpeed     = Data.value("AttackBaseSpeed", Defaults().AttackBaseSpeed);
	Tuning.ComboRushPhaseRatio = Data.value("ComboRushPhaseRatio", Defaults().ComboRushPhaseRatio);
	Tuning.Attack0Amount      = Data.value("Attack0Amount",      Defaults().Attack0Amount);
	Tuning.Attack1Amount      = Data.value("Attack1Amount",      Defaults().Attack1Amount);
	Tuning.Attack2Amount      = Data.value("Attack2Amount",      Defaults().Attack2Amount);
	Tuning.ParryMaxWaitTime   = Data.value("ParryMaxWaitTime",   Defaults().ParryMaxWaitTime);
	Tuning.DodgeDistance      = Data.value("DodgeDistance",      Defaults().DodgeDistance);
	Tuning.DodgeDuration      = Data.value("DodgeDuration",      Defaults().DodgeDuration);
	Tuning.ParryStaggerExtraDuration  = Data.value("ParryStaggerExtraDuration",  Defaults().ParryStaggerExtraDuration);
	Tuning.ParryStaggerKnockBackSpeed = Data.value("ParryStaggerKnockBackSpeed", Defaults().ParryStaggerKnockBackSpeed);
	Tuning.HitStopScale       = Data.value("HitStopScale",       Defaults().HitStopScale);
	Tuning.HitStopDuration    = Data.value("HitStopDuration",    Defaults().HitStopDuration);
	Tuning.ParrySlowScale     = Data.value("ParrySlowScale",     Defaults().ParrySlowScale);
	Tuning.ParrySlowDuration  = Data.value("ParrySlowDuration",  Defaults().ParrySlowDuration);
	Tuning.JustDodgeRadius    = Data.value("JustDodgeRadius",    Defaults().JustDodgeRadius);
	Tuning.Boss1Windup        = Data.value("Boss1Windup",        Defaults().Boss1Windup);
	Tuning.Boss1Active        = Data.value("Boss1Active",        Defaults().Boss1Active);
	Tuning.Boss1Recovery      = Data.value("Boss1Recovery",      Defaults().Boss1Recovery);
	Tuning.Boss1Amount        = Data.value("Boss1Amount",        Defaults().Boss1Amount);
	Tuning.Boss2Windup        = Data.value("Boss2Windup",        Defaults().Boss2Windup);
	Tuning.Boss2Active        = Data.value("Boss2Active",        Defaults().Boss2Active);
	Tuning.Boss2Recovery      = Data.value("Boss2Recovery",      Defaults().Boss2Recovery);
	Tuning.Boss2Amount        = Data.value("Boss2Amount",        Defaults().Boss2Amount);
	Tuning.BeamWindup         = Data.value("BeamWindup",         Defaults().BeamWindup);
	Tuning.BeamActive         = Data.value("BeamActive",         Defaults().BeamActive);
	Tuning.BeamRecovery       = Data.value("BeamRecovery",       Defaults().BeamRecovery);
	Tuning.BeamAmount         = Data.value("BeamAmount",         Defaults().BeamAmount);
	Tuning.JumpCrouch              = Data.value("JumpCrouch",              Defaults().JumpCrouch);
	Tuning.JumpAirTime             = Data.value("JumpAirTime",             Defaults().JumpAirTime);
	Tuning.JumpHeight              = Data.value("JumpHeight",              Defaults().JumpHeight);
	Tuning.JumpLandingActiveBefore = Data.value("JumpLandingActiveBefore", Defaults().JumpLandingActiveBefore);
	Tuning.JumpLandingActiveAfter  = Data.value("JumpLandingActiveAfter",  Defaults().JumpLandingActiveAfter);
	Tuning.JumpRecovery            = Data.value("JumpRecovery",            Defaults().JumpRecovery);
	Tuning.JumpAmount              = Data.value("JumpAmount",              Defaults().JumpAmount);
	Tuning.SpinWindup         = Data.value("SpinWindup",         Defaults().SpinWindup);
	Tuning.SpinActive         = Data.value("SpinActive",         Defaults().SpinActive);
	Tuning.SpinRecovery       = Data.value("SpinRecovery",       Defaults().SpinRecovery);
	Tuning.SpinAmount         = Data.value("SpinAmount",         Defaults().SpinAmount);
}

// 調整値をJSONに書き出す.
void to_json(nlohmann::json& Data, const CombatTuningData& Tuning)
{
	Data["ComboRushDistance"]  = Tuning.ComboRushDistance;
	Data["HitPushDistance"]    = Tuning.HitPushDistance;
	Data["ComboSpeedPerCombo"] = Tuning.ComboSpeedPerCombo;
	Data["ComboSpeedMaxBonus"] = Tuning.ComboSpeedMaxBonus;
	Data["AttackBaseSpeed"]     = Tuning.AttackBaseSpeed;
	Data["ComboRushPhaseRatio"] = Tuning.ComboRushPhaseRatio;
	Data["Attack0Amount"]      = Tuning.Attack0Amount;
	Data["Attack1Amount"]      = Tuning.Attack1Amount;
	Data["Attack2Amount"]      = Tuning.Attack2Amount;
	Data["ParryMaxWaitTime"]   = Tuning.ParryMaxWaitTime;
	Data["DodgeDistance"]      = Tuning.DodgeDistance;
	Data["DodgeDuration"]      = Tuning.DodgeDuration;
	Data["ParryStaggerExtraDuration"]  = Tuning.ParryStaggerExtraDuration;
	Data["ParryStaggerKnockBackSpeed"] = Tuning.ParryStaggerKnockBackSpeed;
	Data["HitStopScale"]       = Tuning.HitStopScale;
	Data["HitStopDuration"]    = Tuning.HitStopDuration;
	Data["ParrySlowScale"]     = Tuning.ParrySlowScale;
	Data["ParrySlowDuration"]  = Tuning.ParrySlowDuration;
	Data["JustDodgeRadius"]    = Tuning.JustDodgeRadius;
	Data["Boss1Windup"]        = Tuning.Boss1Windup;
	Data["Boss1Active"]        = Tuning.Boss1Active;
	Data["Boss1Recovery"]      = Tuning.Boss1Recovery;
	Data["Boss1Amount"]        = Tuning.Boss1Amount;
	Data["Boss2Windup"]        = Tuning.Boss2Windup;
	Data["Boss2Active"]        = Tuning.Boss2Active;
	Data["Boss2Recovery"]      = Tuning.Boss2Recovery;
	Data["Boss2Amount"]        = Tuning.Boss2Amount;
	Data["BeamWindup"]         = Tuning.BeamWindup;
	Data["BeamActive"]         = Tuning.BeamActive;
	Data["BeamRecovery"]       = Tuning.BeamRecovery;
	Data["BeamAmount"]         = Tuning.BeamAmount;
	Data["JumpCrouch"]              = Tuning.JumpCrouch;
	Data["JumpAirTime"]             = Tuning.JumpAirTime;
	Data["JumpHeight"]              = Tuning.JumpHeight;
	Data["JumpLandingActiveBefore"] = Tuning.JumpLandingActiveBefore;
	Data["JumpLandingActiveAfter"]  = Tuning.JumpLandingActiveAfter;
	Data["JumpRecovery"]            = Tuning.JumpRecovery;
	Data["JumpAmount"]              = Tuning.JumpAmount;
	Data["SpinWindup"]         = Tuning.SpinWindup;
	Data["SpinActive"]         = Tuning.SpinActive;
	Data["SpinRecovery"]       = Tuning.SpinRecovery;
	Data["SpinAmount"]         = Tuning.SpinAmount;
}

// プリセットを保存.
bool CombatTuning::Save(const std::filesystem::path& Path)
{
	nlohmann::json data = Get();
	std::ofstream file(Path);
	if (!file) { return false; }
	file << data.dump(2);
	file.close();
	return !file.fail();
}

// プリセットを読み込む.
bool CombatTuning::Load(const std::filesystem::path& Path)
{
	std::ifstream file(Path);
	if (!file) { return false; }

	try {
		nlohmann::json data{};
		file >> data;
		CombatTuningData loaded{};
		from_json(data, loaded); // 欠損キーは既定値で補完される.
		ClampToValidRange(loaded); // 不正値・極端値は妥当範囲へクランプ(手編集JSON対策).
		Get() = loaded;
		return true;
	}
	catch (const nlohmann::json::exception&) {
		return false; // 不正JSON時は現行値を壊さない.
	}
}
