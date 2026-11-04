#include <DirectXMath.h>
#include <cstdint>
#include <fstream>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>
#include "10_Ggraphic/90_Legacy/PMX/VMD/VMDLoader.h"

int main(int argc, char** argv)
{
	if (argc != 2) { return 1; }
	std::ofstream file{ argv[1], std::ios::binary };
	if (!file) { return 2; }
	char header[50]{};
	for (int i = 0; i < 30; ++i) { header[i] = 'H'; }
	for (int i = 30; i < 50; ++i) { header[i] = 'M'; }
	const uint32_t one{ 1 };
	const char bone_name[15]{ 'a','b','c','d','e','f','g','h','i','j','k','l','m','n','o' };
	const char morph_name[15]{ 'A','B','C','D','E','F','G','H','I','J','K','L','M','N','O' };
	const char bone_data[96]{};
	const char morph_data[8]{};
	file.write(header, sizeof(header));
	file.write(reinterpret_cast<const char*>(&one), sizeof(one));
	file.write(bone_name, sizeof(bone_name));
	file.write(bone_data, sizeof(bone_data));
	file.write(reinterpret_cast<const char*>(&one), sizeof(one));
	file.write(morph_name, sizeof(morph_name));
	file.write(morph_data, sizeof(morph_data));
	file.close();
	if (!file) { return 3; }
	const VMD::MotionData motion{ VMDLoader::Load(argv[1]) };
	if (motion.BoneKeyFrames.count("abcdefghijklmno") != 1) { return 4; }
	if (motion.MorphKeyFrames.count("ABCDEFGHIJKLMNO") != 1) { return 5; }
	if (std::string(motion.BoneKeyFrames.at("abcdefghijklmno")[0].BoneName) != "abcdefghijklmno") { return 6; }
	if (std::string(motion.MorphKeyFrames.at("ABCDEFGHIJKLMNO")[0].MorphName) != "ABCDEFGHIJKLMNO") { return 7; }
	if (std::string(motion.header.VMDHeader) != std::string(30, 'H')) { return 8; }
	if (std::string(motion.header.ModelName) != std::string(20, 'M')) { return 9; }
	std::ifstream input{ argv[1], std::ios::binary };
	const std::vector<char> bytes{ std::istreambuf_iterator<char>{ input }, std::istreambuf_iterator<char>{} };
	input.close();
	for (std::size_t length = 0; length < bytes.size(); ++length) {
		std::ofstream truncated{ argv[1], std::ios::binary | std::ios::trunc };
		truncated.write(bytes.data(), static_cast<std::streamsize>(length));
		truncated.close();
		if (!truncated) { return 10; }
		try { VMDLoader::Load(argv[1]); return 11; }
		catch (const std::runtime_error&) {}
	}
	for (bool invalid : { false, true }) {
		auto encoded = bytes;
		const unsigned char name[]{ 0x83, 0x5a, 0x83, 0x93, 0x83, 0x5e, 0x81, 0x5b };
		for (std::size_t i = 0; i < 15; ++i) { encoded[54 + i] = 0; }
		for (std::size_t i = 0; i < sizeof(name); ++i) { encoded[54 + i] = static_cast<char>(name[i]); }
		if (invalid) { encoded[54] = static_cast<char>(0x81); encoded[55] = 0; }
		std::ofstream output{ argv[1], std::ios::binary | std::ios::trunc };
		output.write(encoded.data(), static_cast<std::streamsize>(encoded.size()));
		output.close();
		if (!output) { return 12; }
		try {
			const auto decoded = VMDLoader::Load(argv[1]);
			if (invalid || decoded.BoneKeyFrames.count("\xe3\x82\xbb\xe3\x83\xb3\xe3\x82\xbf\xe3\x83\xbc") != 1) { return 13; }
		}
		catch (const std::runtime_error&) { if (!invalid) { return 14; } }
	}
	return 0;
}
