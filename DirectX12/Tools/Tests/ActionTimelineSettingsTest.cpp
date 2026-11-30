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

	// 3段目の1ミリ秒判定窓を壊さない最小値と、ステート定義一覧を確認する.
	if (Settings::MIN_COLLIDER_WINDOW_DURATION != 0.001f) { return 7; }
	const auto* cp_attack0 = Settings::FindStateDescriptor(PlayerState::eID::AttackCombo_0);
	const auto* cp_attack1 = Settings::FindStateDescriptorByPath("Data/Json/Player/AttackCombo/AttackCombo_1.json");
	const auto* cp_attack2 = Settings::FindStateDescriptorByPath("AttackCombo_2.json");
	const auto* cp_dodge   = Settings::FindStateDescriptor(PlayerState::eID::DodgeExecute);
	const auto* cp_idle    = Settings::FindStateDescriptor(PlayerState::eID::Idle);
	const auto* cp_parry   = Settings::FindStateDescriptor(PlayerState::eID::Parry);
	if (!cp_attack0 || !cp_attack0->IsEditable() ||
		!cp_attack0->HasCapability(Settings::StateCapability::SwordWindows) ||
		cp_attack0->HasCapability(Settings::StateCapability::Invincibility)) { return 8; }
	if (!cp_attack1 || cp_attack1->StateId != PlayerState::eID::AttackCombo_1 ||
		!cp_attack2 || cp_attack2->StateId != PlayerState::eID::AttackCombo_2) { return 9; }
	if (!cp_dodge || !cp_dodge->IsEditable() ||
		!cp_dodge->HasCapability(Settings::StateCapability::Invincibility) ||
		cp_dodge->HasCapability(Settings::StateCapability::SwordWindows)) { return 10; }
	if (!cp_idle || cp_idle->IsEditable() || !cp_parry || cp_parry->IsEditable()) { return 11; }

	// 左右個別の剣判定設定と旧キー互換を確認する.
	const auto legacy_sword = Settings::ReadSwordConfig({{"SwordRadiusScale", 1.5f}, {"SwordShift", -0.25f}});
	if (legacy_sword.RightRadiusScale != 1.5f || legacy_sword.LeftRadiusScale != 1.5f ||
		legacy_sword.RightShift != -0.25f || legacy_sword.LeftShift != -0.25f) { return 12; }
	Settings::SwordConfig split_sword{};
	split_sword.RightRadiusScale = 2.0f;
	split_sword.RightShift       = 0.25f;
	split_sword.LeftRadiusScale  = 0.5f;
	split_sword.LeftShift        = -0.5f;
	nlohmann::json sword_json    = {{"SwordRadiusScale", 1.2f}, {"SwordShift", 0.1f}, {"KeepKey", 42}};
	Settings::WriteSwordConfig(sword_json, split_sword);
	if (sword_json.contains("SwordRadiusScale") || sword_json.contains("SwordShift") ||
		sword_json["KeepKey"] != 42) { return 13; }
	const auto roundtrip_sword = Settings::ReadSwordConfig(sword_json);
	if (!(roundtrip_sword == split_sword)) { return 14; }

	// 基準再生倍率と戦闘中のコンボ補正速度の関係を確認する(既定0.01/hitでは2hit=+2%).
	if (std::abs(Settings::CalcCombatPlaybackSpeed(5.0f, 0) - 5.0f) > 1e-4f ||
		std::abs(Settings::CalcCombatPlaybackSpeed(4.0f, 2) - 4.08f) > 1e-4f) { return 15; }
	return 0;
}
