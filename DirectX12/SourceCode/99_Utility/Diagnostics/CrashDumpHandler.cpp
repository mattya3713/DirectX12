#include "CrashDumpHandler.h"

#include <Windows.h>
#include <DbgHelp.h>
#include <exception>
#include <cstdlib>
#include <cstdio>
#include <ctime>

#pragma comment(lib, "Dbghelp.lib")

namespace {

	// タイムスタンプ付きのダンプファイルを書き出す(ExceptionPointersはSEH例外時のみ非null).
	void WriteDumpFile(EXCEPTION_POINTERS* ExceptionPointers)
	{
		CreateDirectoryA("Dumps", nullptr);

		time_t now{ time(nullptr) };
		tm local_time{};
		localtime_s(&local_time, &now);

		char base_name[224]{};
		sprintf_s(base_name, "Dumps\\crash_%04d%02d%02d_%02d%02d%02d",
			local_time.tm_year + 1900, local_time.tm_mon + 1, local_time.tm_mday,
			local_time.tm_hour, local_time.tm_min, local_time.tm_sec);

		// 同じ時刻のダンプを上書きしない.
		HANDLE file{ INVALID_HANDLE_VALUE };
		for (unsigned int index{ 0 }; index < 1000; ++index)
		{
			char file_name[256]{};
			if (index == 0) { sprintf_s(file_name, "%s.dmp", base_name); }
			else { sprintf_s(file_name, "%s_%03u.dmp", base_name, index); }
			file = CreateFileA(file_name, GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
			if (file != INVALID_HANDLE_VALUE) { break; }
			const DWORD error{ GetLastError() };
			if (error != ERROR_FILE_EXISTS && error != ERROR_ALREADY_EXISTS) { return; }
		}
		if (file == INVALID_HANDLE_VALUE) { return; }

		MINIDUMP_EXCEPTION_INFORMATION dump_info{};
		dump_info.ThreadId = GetCurrentThreadId();
		dump_info.ExceptionPointers = ExceptionPointers;
		dump_info.ClientPointers = FALSE;

		MiniDumpWriteDump(
			GetCurrentProcess(), GetCurrentProcessId(), file,
			MiniDumpWithDataSegs,
			ExceptionPointers ? &dump_info : nullptr,
			nullptr, nullptr);

		CloseHandle(file);
	}

	// SEH例外(アクセス違反等)の未処理ハンドラー.
	LONG WINAPI UnhandledExceptionHandler(EXCEPTION_POINTERS* ExceptionPointers)
	{
		WriteDumpFile(ExceptionPointers);
		return EXCEPTION_EXECUTE_HANDLER;
	}

	// std::terminateによる終了時のハンドラー.
	void TerminateHandler()
	{
		WriteDumpFile(nullptr);
		std::abort();
	}

} // namespace

namespace Diagnostics {

void InstallCrashDumpHandler()
{
	SetUnhandledExceptionFilter(UnhandledExceptionHandler);
	std::set_terminate(TerminateHandler);
}

} // namespace Diagnostics
