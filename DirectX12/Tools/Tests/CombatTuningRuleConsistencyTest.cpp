#include <cmath>
#include <limits>
#include "99_Utility/Debug/Imgui/CombatTuningEditor.h"

int main()
{
	bool valid{ true };
	std::size_t tested{};
	CombatTuningRules::ForEachRule([&](const CombatTuningFieldRule& rule) {
		for (float value : { rule.Min - 1.0f, rule.Min, (rule.Min + rule.Max) * 0.5f,
			rule.Max, rule.Max + 1.0f, (std::numeric_limits<float>::quiet_NaN)(),
			(std::numeric_limits<float>::infinity)(), -(std::numeric_limits<float>::infinity)() }) {
			CombatTuningData editor{}, loader{};
			editor.*rule.Field = value;
			loader.*rule.Field = value;
			CombatTuningRules::Sanitize(editor);
			CombatTuning::ClampToValidRange(loader);
			if (!std::isfinite(editor.*rule.Field) || editor.*rule.Field != loader.*rule.Field) { valid = false; }
		}
		++tested;
	});
	return valid && tested > 0 ? 0 : 1;
}
