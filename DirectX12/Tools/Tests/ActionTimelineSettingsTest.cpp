#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/ActionTimelineSettings.h"

// 通常回避の既定値をゲームの設定と同じにする.
CombatTuningData& CombatTuning::Get() noexcept
{
	static CombatTuningData data{};
	return data;
}

int main()
{
	namespace Settings = ActionTimelineSettings;
	const auto defaults = Settings::ReadDodge({});
	if (defaults.Duration != DodgeRootMotion::Duration || defaults.Distance != DodgeRootMotion::Distance ||
		defaults.Speed != DodgeRootMotion::AnimationDuration / DodgeRootMotion::Duration ||
		!Settings::IsInvincible(defaults, 0.0f) || Settings::IsInvincible(defaults, defaults.Duration)) { return 1; }
	const auto candidate = Settings::ReadDodge({
		{"AnimationClip", "test_clip"}, {"Duration", 1.0f}, {"Distance", 4.0f}, {"UseDodgeCurve", false},
		{"InvincibleStart", 0.25f}, {"InvincibleEnd", 0.75f}, {"AnimationSpeed", 2.0f}, {"EntryBlend", 0.05f}});
	if (candidate.Clip != "test_clip" || candidate.Speed != 2.0f || candidate.Blend != 0.05f ||
		Settings::DodgeDistanceAt(candidate, 0.5f) != 2.0f || Settings::DodgeDistanceAt(candidate, 2.0f) != 4.0f) { return 2; }
	if (Settings::IsInvincible(candidate, 0.24f) || !Settings::IsInvincible(candidate, 0.25f) ||
		!Settings::IsInvincible(candidate, 0.74f) || Settings::IsInvincible(candidate, 0.75f)) { return 3; }
	const auto invalid = Settings::ReadDodge({{"Duration", 0}, {"InvincibleStart", -1}, {"Distance", "bad"}});
	if (invalid.Duration != defaults.Duration || invalid.Distance != defaults.Distance ||
		invalid.InvincibleStart != defaults.InvincibleStart) { return 4; }
	if (Settings::AttackRushRatio(0.25f, 1.0f, 1.0f) != 0.25f ||
		Settings::AttackRushRatio(0.25f, 1.0f, 0.5f) != 0.875f) { return 5; }
	struct Segment { DirectX::XMFLOAT3 Start, End; float Radius; };
	Segment shape{{0,0,0}, {2,0,0}, 0.25f};
	Settings::AdjustSword(shape, 2.0f, 0.5f);
	if (shape.Start.x != 1.0f || shape.End.x != 3.0f || shape.Radius != 0.5f) { return 6; }
	return 0;
}
