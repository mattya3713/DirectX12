#include <crtdbg.h>
#include <cstdlib>
#include <sstream>
#include <streambuf>
#include <windows.h>

#include "../../SourceCode/99_Utility/Debug/PlaytestRecorderCsv.h"

class FailingBuffer final : public std::streambuf
{
protected:
	std::streamsize xsputn(const char*, std::streamsize) override { return 0; }
	int_type overflow(int_type) override { return traits_type::eof(); }
};

int main()
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	_set_error_mode(_OUT_TO_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);

	const std::vector<std::string> lines{ "header", "1,2,3" };
	std::ostringstream output{};
	if (!PlaytestRecorderCsv::WriteLines(output, lines) || output.str() != "header\n1,2,3\n") { return 1; }

	FailingBuffer failing_buffer{};
	std::ostream failing_output{ &failing_buffer };
	if (PlaytestRecorderCsv::WriteLines(failing_output, lines)) { return 2; }
	return 0;
}
