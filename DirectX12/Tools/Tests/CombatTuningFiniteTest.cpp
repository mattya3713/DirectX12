#include <cmath>
#include <limits>
#include "00_Game/60_Combat/CombatTuning.h"

int main()
{
    const CombatTuningData defaults{};
    CombatTuningData values{};
    float CombatTuningData::* fields[]{
		&CombatTuningData::ComboRushDistance,
		&CombatTuningData::HitPushDistance,
		&CombatTuningData::ComboSpeedPerCombo,
		&CombatTuningData::ComboSpeedMaxBonus,
		&CombatTuningData::AttackBaseSpeed,
		&CombatTuningData::ComboRushPhaseRatio,
		&CombatTuningData::Attack0Amount,
		&CombatTuningData::Attack1Amount,
		&CombatTuningData::Attack2Amount,
		&CombatTuningData::ParryMaxWaitTime,
		&CombatTuningData::DodgeDistance,
		&CombatTuningData::DodgeDuration,
		&CombatTuningData::ParryStaggerExtraDuration,
		&CombatTuningData::ParryStaggerKnockBackSpeed,
		&CombatTuningData::HitStopScale,
		&CombatTuningData::HitStopDuration,
		&CombatTuningData::ParrySlowScale,
		&CombatTuningData::ParrySlowDuration,
		&CombatTuningData::JustDodgeRadius,
		&CombatTuningData::Boss1Windup,
		&CombatTuningData::Boss1Active,
		&CombatTuningData::Boss1Recovery,
		&CombatTuningData::Boss1Amount,
		&CombatTuningData::Boss2Windup,
		&CombatTuningData::Boss2Active,
		&CombatTuningData::Boss2Recovery,
		&CombatTuningData::Boss2Amount,
		&CombatTuningData::BeamWindup,
		&CombatTuningData::BeamActive,
		&CombatTuningData::BeamRecovery,
		&CombatTuningData::BeamAmount,
		&CombatTuningData::JumpCrouch,
		&CombatTuningData::JumpAirTime,
		&CombatTuningData::JumpHeight,
		&CombatTuningData::JumpLandingActiveBefore,
		&CombatTuningData::JumpLandingActiveAfter,
		&CombatTuningData::JumpRecovery,
		&CombatTuningData::JumpAmount,
		&CombatTuningData::SpinWindup,
		&CombatTuningData::SpinActive,
		&CombatTuningData::SpinRecovery,
		&CombatTuningData::SpinAmount,
    };
    for (float invalid : { (std::numeric_limits<float>::quiet_NaN)(), (std::numeric_limits<float>::infinity)(), -(std::numeric_limits<float>::infinity)() }) {
        for (auto field : fields) { values.*field = invalid; }
        CombatTuning::ClampToValidRange(values);
        for (auto field : fields) { if (!std::isfinite(values.*field) || values.*field != defaults.*field) { return 1; } }
    }
    values.Boss2Windup = -1.0f;
    values.DodgeDistance = 1000.0f;
    values.HitStopScale = 0.25f;
    CombatTuning::ClampToValidRange(values);
    if (values.Boss2Windup != 0.0f || values.DodgeDistance != 50.0f || values.HitStopScale != 0.25f) { return 2; }
    values.Boss2Windup = (std::numeric_limits<float>::infinity)();
    values.DodgeDistance = -(std::numeric_limits<float>::infinity)();
    CombatTuning::ClampToValidRange(values);
    if (values.Boss2Windup != defaults.Boss2Windup || values.DodgeDistance != defaults.DodgeDistance) { return 3; }
    values.JustDodgeRadius = -1.0f;
    CombatTuning::ClampToValidRange(values);
    if (values.JustDodgeRadius != 0.0f) { return 4; }
    values.JustDodgeRadius = 6.0f;
    CombatTuning::ClampToValidRange(values);
    if (values.JustDodgeRadius != 5.0f) { return 5; }

    // 各調整値がJSONへの保存と読み込みで失われないことを確認する.
    float next = 1.0f;
    for (auto field : fields) { values.*field = next; next += 0.125f; }
    const nlohmann::json serialized = values;
    if (serialized.size() != sizeof(fields) / sizeof(fields[0])) { return 8; }
    const CombatTuningData restored = serialized.get<CombatTuningData>();
    for (auto field : fields) { if (restored.*field != values.*field) { return 6; } }

    // 空のJSONでは各項目に既定値が使われる.
    const CombatTuningData missing = nlohmann::json::object().get<CombatTuningData>();
    for (auto field : fields) { if (missing.*field != defaults.*field) { return 7; } }
    return 0;
}
