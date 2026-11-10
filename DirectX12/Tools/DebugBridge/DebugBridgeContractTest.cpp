// DebugBridge契約テスト(C++側. samples/配下の共有サンプルJSONを検証する).
// ビルド例(DirectX12ディレクトリから):
//   cl /nologo /EHsc /std:c++20 /W4 /I Data\Library ^
//     tools\DebugBridge\DebugBridgeContractTest.cpp
// 実行: tools\DebugBridge\DebugBridgeContractTest.exe [samplesディレクトリ]
//
// プロトコル原本: docs/debug_bridge_protocol.md (v1)

#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <system_error>
#include <vector>

#include "json/json.hpp"

namespace {

	using nlohmann::json;

	struct ValidationResult
	{
		bool Ok = true;
		std::string Field;      // 失敗フィールド(空=全体).
		std::string Message;    // 失敗理由.
	};

	void Fail(ValidationResult& Result, const std::string& Field, const std::string& Message)
	{
		if (!Result.Ok) { return; }
		Result.Ok = false;
		Result.Field = Field;
		Result.Message = Message;
	}

	// エンベロープ共通+種別ごとの必須フィールドを検証する(docs §3, §5, §6).
	ValidationResult ValidateEnvelope(const json& Message)
	{
		ValidationResult result{};

		if (!Message.is_object()) { Fail(result, "", "message must be object"); return result; }

		if (!Message.contains("protocolVersion")) { Fail(result, "protocolVersion", "missing"); return result; }
		if (!Message["protocolVersion"].is_number_integer()) { Fail(result, "protocolVersion", "must be integer"); return result; }
		if (Message["protocolVersion"] != 1) {
			Fail(result, "protocolVersion",
				"major mismatch: expected 1, got " + Message["protocolVersion"].dump());
			return result;
		}

		if (!Message.contains("type") || !Message["type"].is_string()) { Fail(result, "type", "must be string"); return result; }
		const std::string type{ Message.value("type", "") };
		if (type != "request" && type != "response" && type != "event") {
			Fail(result, "type", "must be request/response/event, got: " + type);
			return result;
		}

		// idはrequest/responseでのみ必須(eventでは省略可: docs §3.1).
		if (type != "event")
		{
			if (!Message.contains("id") || !Message["id"].is_string() || Message["id"].get<std::string>().empty()) {
				Fail(result, "id", "request/response requires non-empty string id");
				return result;
			}
		}

		if (type == "request")
		{
			if (!Message.contains("command") || !Message["command"].is_string()) { Fail(result, "command", "request requires string command"); return result; }
			const std::string command{ Message["command"].get<std::string>() };
			if (command.find('.') == std::string::npos && command != "ping" && command != "handshake") {
				Fail(result, "command", "expected '<domain>.<action>' or reserved name: " + command);
			}
		}
		else if (type == "response")
		{
			if (!Message.contains("ok") || !Message["ok"].is_boolean()) { Fail(result, "ok", "response requires boolean ok"); return result; }
			const bool ok{ Message["ok"].get<bool>() };
			if (!ok) {
				if (!Message.contains("error") || !Message["error"].is_object()) { Fail(result, "error", "object required when ok=false"); return result; }
				if (!Message["error"].contains("code") || !Message["error"]["code"].is_string() || Message["error"]["code"].get<std::string>().empty()) {
					Fail(result, "error.code", "required when ok=false");
				}
				if (!Message["error"].contains("message") || !Message["error"]["message"].is_string()) { Fail(result, "error.message", "string required when ok=false"); }
			}
		}
		else // event
		{
			if (!Message.contains("event") || !Message["event"].is_string() || Message["event"].get<std::string>().empty()) {
				Fail(result, "event", "event message requires event name");
			}
		}

		return result;
	}

} // namespace

int main(int ArgumentCount, char** p_Arguments)
{
	std::string samples_dir{ "tools/DebugBridge/samples" };
	if (ArgumentCount > 1) { samples_dir = p_Arguments[1]; }

	int failures{ 0 };
	int passed{ 0 };
	std::error_code error{};
	std::filesystem::directory_iterator entries(samples_dir, error);
	if (error) {
		std::cerr << "[FAIL] samples directory: " << error.message() << std::endl;
		return 1;
	}

	for (const auto& entry : entries)
	{
		if (entry.path().extension() != ".json") { continue; }

		std::ifstream file{ entry.path() };
		if (!file.is_open()) {
			std::cout << "[FAIL] " << entry.path().filename().string() << ": cannot open file" << std::endl;
			++failures;
			continue;
		}

		json message = json::parse(file, nullptr, /*allow_exceptions=*/false);
		if (message.is_discarded())
		{
			std::cout << "[FAIL] " << entry.path().filename().string()
				<< ": field '(parse)' - invalid JSON" << std::endl;
			++failures;
			continue;
		}

		const ValidationResult result{ ValidateEnvelope(message) };
		if (result.Ok)
		{
			++passed;
			std::cout << "[PASS] " << entry.path().filename().string() << std::endl;
		}
		else
		{
			++failures;
			std::cout << "[FAIL] " << entry.path().filename().string()
				<< ": field '" << result.Field << "' - " << result.Message << std::endl;
		}
	}

	if (passed == 0 && failures == 0) {
		std::cout << "[FAIL] no JSON samples found" << std::endl;
		return 1;
	}

	std::cout << "\nC++ contract test: " << passed << " passed, " << failures << " failed" << std::endl;
	return failures == 0 ? 0 : 1;
}
