#include "99_Utility/DebugBridge/DebugBridgeRegistry.h"

#if _DEBUG
int main()
{
    DebugBridgeRegistry registry{};
    registry.Register("second", "second command", [](const nlohmann::json& input) {
        return nlohmann::json{{ "value", input.at("value") }};
    });
    registry.Register("first", "first command", [](const nlohmann::json&) {
        return nlohmann::json{{ "ok", true }};
    });
    if (!registry.Contains("first") || registry.Contains("missing")) { return 1; }
    const auto entries{ registry.GetEntries() };
    if (entries.size() != 2 || entries[0].Name != "first" || entries[1].Description != "second command") { return 2; }
    if (registry.Execute("second", {{ "value", 42 }}).at("value") != 42) { return 3; }
    try { registry.Execute("missing", {}); return 4; }
    catch (const DebugBridgeError& error)
    {
        if (error.Code() != "E_UNKNOWN_COMMAND") { return 5; }
    }
    return 0;
}
#else
int main() { return 0; }
#endif