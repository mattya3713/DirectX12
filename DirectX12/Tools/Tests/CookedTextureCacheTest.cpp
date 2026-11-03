#include "10_Ggraphic/10_Device/DirectX/CookedTextureCache.h"

#include <cstdio>
#include <filesystem>
#include <fstream>

int wmain(int argc, wchar_t** argv)
{
	if (argc != 3) { return 1; }
	const HRESULT com_result{ CoInitializeEx(nullptr, COINIT_MULTITHREADED) };
	if (FAILED(com_result)) { return 2; }
	const std::filesystem::path source{ argv[1] };
	const std::filesystem::path cache{ argv[2] };
	DirectX::TexMetadata metadata{};
	DirectX::ScratchImage image{};
	if (CookedTextureCache::TryLoad(source.c_str(), cache.c_str(), metadata, image)) { return 3; }
	if (!CookedTextureCache::Prepare(source.c_str(), cache.c_str())) { std::fprintf(stderr, "Prepare failed\n"); return 4; }
	if (!CookedTextureCache::TryLoad(source.c_str(), cache.c_str(), metadata, image) ||
		metadata.width == 0 || metadata.height == 0 || image.GetPixelsSize() == 0) { return 5; }

	std::filesystem::path cache_file{};
	for (const auto& entry : std::filesystem::directory_iterator{ cache })
	{
		if (entry.path().extension() == L".stex") { cache_file = entry.path(); break; }
	}
	if (cache_file.empty()) { return 6; }
	{
		std::fstream damaged{ cache_file, std::ios::binary | std::ios::in | std::ios::out };
		if (!damaged) { return 7; }
		damaged.put('X');
		if (!damaged) { return 8; }
	}
	const size_t old_width{ metadata.width };
	const size_t old_size{ image.GetPixelsSize() };
	if (CookedTextureCache::TryLoad(source.c_str(), cache.c_str(), metadata, image) ||
		metadata.width != old_width || image.GetPixelsSize() != old_size) { return 9; }
	CoUninitialize();
	return 0;
}