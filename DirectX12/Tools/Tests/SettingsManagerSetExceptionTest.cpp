#include <stdexcept>
#include "99_Utility/Settings/SettingsManager.h"

struct FailingValue {};
void to_json(nlohmann::json&, const FailingValue&) { throw std::runtime_error("injected"); }

int main()
{
	SettingsManager settings{};
	settings.Set("existing", 42);
	try { settings.Set("new", FailingValue{}); return 1; }
	catch (const std::runtime_error&) {}
	if (settings.Contains("new")) { return 2; }
	try { settings.Set("existing", FailingValue{}); return 3; }
	catch (const std::runtime_error&) {}
	if (settings.Get("existing", -1) != 42) { return 4; }
	settings.Set("new", 7);
	if (settings.Get("new", -1) != 7) { return 5; }
	return 0;
}
