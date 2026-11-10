#include <array>
#include <cmath>
#include <limits>

#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossDecision.h"

int main()
{
	const float invalid{ std::numeric_limits<float>::quiet_NaN() };
	if (!(LegacyBossDecision::Select(-1.0f, 0.5f) == BossState::eID::None)) { return 1; }
	if (!(LegacyBossDecision::Select(invalid, 0.5f) == BossState::eID::None)) { return 2; }
	if (!(LegacyBossDecision::Select(0.0f, invalid) == BossState::eID::None)) { return 3; }
	if (!(LegacyBossDecision::Select(0.0f, -0.01f) == BossState::eID::None)) { return 4; }
	if (!(LegacyBossDecision::Select(0.0f, 1.01f) == BossState::eID::None)) { return 5; }
	if (!(LegacyBossDecision::Select(0.0f, 0.0f) == BossState::eID::JumpOnly)) { return 6; }
	if (!(LegacyBossDecision::Select(0.0f, 1.0f) == BossState::eID::MoveContinue)) { return 7; }
	if (!(LegacyBossDecision::Select(LegacyBossDecision::NearRange, 1.0f) == BossState::eID::BeamAttack)) { return 8; }

	for (const float distance : { 0.0f, LegacyBossDecision::NearRange }) {
		std::array<int, LegacyBossDecision::Choices.size()> counts{};
		for (int index{ 0 }; index < 10000; ++index) {
			const float sample{ (static_cast<float>(index) + 0.5f) / 10000.0f };
			const auto selected{ LegacyBossDecision::Select(distance, sample) };
			bool found{};
			for (std::size_t choice{ 0 }; choice < counts.size(); ++choice) {
				if (selected == LegacyBossDecision::Choices[choice].State) {
					++counts[choice];
					found = true;
					break;
				}
			}
			if (!found) { return 9; }
		}
		double total{};
		for (const auto& choice : LegacyBossDecision::Choices) {
			total += distance < LegacyBossDecision::NearRange ? choice.NearWeight : choice.MidWeight;
		}
		for (std::size_t choice{ 0 }; choice < counts.size(); ++choice) {
			const auto& entry{ LegacyBossDecision::Choices[choice] };
			const float weight{ distance < LegacyBossDecision::NearRange ? entry.NearWeight : entry.MidWeight };
			const double expected{ 10000.0 * weight / total };
			if (!(std::fabs(counts[choice] - expected) < 2.0)) { return 10; }
		}
	}
	return 0;
}
