#include <crtdbg.h>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <windows.h>

#include "../../SourceCode/99_Utility/Debug/PlaytestRecorderCsv.h"

int main()
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	_set_error_mode(_OUT_TO_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);

	const std::vector<std::string> lines{ "header", "1,2,3" };
	std::string first_path{};
	std::FILE* p_first = PlaytestRecorderCsv::OpenUnique("recorder_test", first_path);
	if (!p_first || !PlaytestRecorderCsv::WriteLines(p_first, lines) || std::fclose(p_first) != 0) { return 1; }

	std::string second_path{};
	std::FILE* p_second = PlaytestRecorderCsv::OpenUnique("recorder_test", second_path);
	if (!p_second || first_path == second_path || std::fclose(p_second) != 0) { return 2; }
	std::ifstream original{ first_path };
	const std::string contents{ std::istreambuf_iterator<char>{ original }, std::istreambuf_iterator<char>{} };
	if (contents != "header\n1,2,3\n") { return 3; }

	std::FILE* p_read_only{};
	if (fopen_s(&p_read_only, first_path.c_str(), "r") != 0) { return 4; }
	const bool written = PlaytestRecorderCsv::WriteLines(p_read_only, lines);
	std::fclose(p_read_only);
	if (written) { return 5; }
	std::string invalid_path{};
	if (PlaytestRecorderCsv::OpenUnique("missing_directory/recorder_test", invalid_path)) { return 6; }
	return 0;
}
