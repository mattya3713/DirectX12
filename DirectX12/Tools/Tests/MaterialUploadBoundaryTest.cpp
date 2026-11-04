#include <windows.h>
#include <crtdbg.h>
#include <cstdlib>
#include <cstring>
#include <new>
#include <type_traits>

#include "10_Ggraphic/30_Asset/Parser/MaterialUpload.h"

static_assert(std::is_trivially_copyable_v<Model::MaterialForHLSL>);

// 保護ページに触れた場合は失敗として返す.
bool TryUpload(void* pDestination, const Model::MaterialForHLSL& Material)
{
	__try {
		Model::WriteMaterialBuffer(pDestination, Material);
		return true;
	}
	__except (EXCEPTION_EXECUTE_HANDLER) {
		return false;
	}
}

int main()
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	_set_error_mode(_OUT_TO_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);

	SYSTEM_INFO info{};
	GetSystemInfo(&info);
	const SIZE_T page_size = info.dwPageSize;
	if (page_size < Model::GPU_MATERIAL_SIZE || page_size < sizeof(Model::MaterialForHLSL)) { return 1; }
	unsigned char* p_memory = static_cast<unsigned char*>(VirtualAlloc(nullptr, page_size * 4, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE));
	if (!p_memory) { return 2; }
	DWORD old_protection{};
	if (!VirtualProtect(p_memory + page_size, page_size, PAGE_NOACCESS, &old_protection) ||
		!VirtualProtect(p_memory + page_size * 3, page_size, PAGE_NOACCESS, &old_protection)) {
		VirtualFree(p_memory, 0, MEM_RELEASE);
		return 3;
	}

	auto* p_material = new (p_memory + page_size - sizeof(Model::MaterialForHLSL)) Model::MaterialForHLSL{};
	std::memset(p_material, 0x5a, sizeof(*p_material));
	unsigned char* p_destination = p_memory + page_size * 3 - Model::GPU_MATERIAL_SIZE;
	bool ok = TryUpload(p_destination, *p_material);
	if (ok) {
		ok = std::memcmp(p_destination, p_material, sizeof(*p_material)) == 0;
		for (size_t i = sizeof(*p_material); ok && i < Model::GPU_MATERIAL_SIZE; ++i) {
			ok = p_destination[i] == 0;
		}
	}
	VirtualFree(p_memory, 0, MEM_RELEASE);
	return ok ? 0 : 4;
}
