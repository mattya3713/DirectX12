#include "99_Utility/Debug/Log/DebugLog.h"

#include <iostream>
#include <sstream>
#include <string>

int main()
{
	std::ostringstream output{};
	std::ostringstream errors{};
	std::streambuf* p_output{ std::cout.rdbuf(output.rdbuf()) };
	std::streambuf* p_errors{ std::cerr.rdbuf(errors.rdbuf()) };
	int result{ 0 };
	{
		DebugLog log{};
		log.LogInfo("first");
		log.LogWarning("warning");
		log.LogError("error");
		if (log.GetEntries().size() != 3 || log.GetEntries()[1].Level != LogLevel::Warning) { result = 1; }
		if (output.str() != "[INFO] first\n[WARNING] warning\n" || errors.str() != "[ERROR] error\n") { result = 2; }
		log.Clear();
		for (int i{ 0 }; i < 501; ++i) { log.LogInfo(std::to_string(i)); }
		if (log.GetEntries().size() != 500 || log.GetEntries().front().Message != "1" || log.GetEntries().back().Message != "500") { result = 3; }
		log.Clear();
		if (!log.GetEntries().empty()) { result = 4; }
	}
	std::cout.rdbuf(p_output);
	std::cerr.rdbuf(p_errors);
	return result;
}