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
	std::error_code error{};
	if (std::filesystem::exists(cache, error) || error) { return 10; }
	DirectX::TexMetadata metadata{};
	DirectX::ScratchImage image{};
	if (CookedTextureCache::TryLoad(source.c_str(), cache.c_str(), metadata, image)) { return 3; }
	if (!CookedTextureCache::Prepare(source.c_str(), cache.c_str())) { std::fprintf(stderr, "Prepare failed\n"); return 4; }
	if (!CookedTextureCache::TryLoad(source.c_str(), cache.c_str(), metadata, image) ||
		metadata.width == 0 || metadata.height == 0 || image.GetPixelsSize() == 0) { return 5; }

	// 元画像の変更で古いキャッシュが使われないことを確認する.
	const std::filesystem::path copied_source{ cache / L"source-copy.png" };
	if (!std::filesystem::copy_file(source, copied_source, error) || error ||
		!CookedTextureCache::TryLoad(copied_source.c_str(), cache.c_str(), metadata, image)) { return 18; }
	{
		std::ofstream changed{ copied_source, std::ios::binary | std::ios::app };
		if (!changed) { return 19; }
		changed.put('X');
		if (!changed) { return 20; }
	}
	if (CookedTextureCache::TryLoad(copied_source.c_str(), cache.c_str(), metadata, image)) { return 21; }
	std::filesystem::path cache_file{};
	for (const auto& entry : std::filesystem::directory_iterator{ cache })
	{
		if (entry.path().extension() == L".stex") { cache_file = entry.path(); break; }
	}
	if (cache_file.empty()) { return 6; }
	const std::wstring filename{ cache_file.filename().wstring() };
	if (filename.size() != 73 || filename.substr(64) != L".wic.stex") { return 22; }
	for (size_t i{ 0 }; i < 64; ++i) {
		if (!((filename[i] >= L'0' && filename[i] <= L'9') ||
			(filename[i] >= L'a' && filename[i] <= L'f'))) { return 23; }
	}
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
	if (!CookedTextureCache::Prepare(source.c_str(), cache.c_str())) { return 14; }
	{
		std::fstream damaged{ cache_file, std::ios::binary | std::ios::in | std::ios::out };
		if (!damaged) { return 15; }
		damaged.seekg(-1, std::ios::end);
		char byte{};
		damaged.get(byte);
		damaged.seekp(-1, std::ios::end);
		damaged.put(static_cast<char>(byte ^ 1));
		if (!damaged) { return 16; }
	}
	if (CookedTextureCache::TryLoad(source.c_str(), cache.c_str(), metadata, image) ||
		metadata.width != old_width || image.GetPixelsSize() != old_size) { return 17; }
	// 保存先をディレクトリにして、最後の置き換えだけを失敗させる.
	if (!std::filesystem::remove(cache_file, error) || error ||
		!std::filesystem::create_directory(cache_file, error) || error) { return 11; }
	if (CookedTextureCache::Prepare(source.c_str(), cache.c_str())) { return 12; }
	for (const auto& entry : std::filesystem::directory_iterator{ cache })
	{
		if (entry.path().extension() == L".tmp") { return 13; }
	}
	// 同じ画像をTGAにして、TGA用のキャッシュも確認する.
	const std::filesystem::path tga_source{ cache / L"source.tga" };
	if (FAILED(DirectX::SaveToTGAFile(*image.GetImages(), DirectX::TGA_FLAGS_NONE, tga_source.c_str()))) { return 24; }
	if (!CookedTextureCache::Prepare(tga_source.c_str(), cache.c_str())) { return 25; }
	DirectX::TexMetadata tga_metadata{};
	DirectX::ScratchImage tga_image{};
	if (!CookedTextureCache::TryLoad(tga_source.c_str(), cache.c_str(), tga_metadata, tga_image) ||
		tga_metadata.width != old_width || tga_image.GetPixelsSize() == 0) { return 26; }
	bool found_tga_cache{ false };
	for (const auto& entry : std::filesystem::directory_iterator{ cache })
	{
		const std::wstring name{ entry.path().filename().wstring() };
		if (entry.is_regular_file() && name.size() == 73 && name.substr(64) == L".tga.stex") { found_tga_cache = true; }
	}
	if (!found_tga_cache) { return 27; }
	CoUninitialize();
	return 0;
}