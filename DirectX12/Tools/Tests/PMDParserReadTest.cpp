#include "10_Ggraphic/30_Asset/Parser/PMDParser.h"

#include <cstdio>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <stdexcept>
#include <type_traits>

static_assert(std::is_nothrow_move_assignable_v<Model::ModelData>);

int main(int argc, char** argv)
{
	if (argc != 2) { return 1; }
	const PMD::Header default_header{};
	const PMD::Material default_material{};
	const PMD::Bone default_bone{};
	const PMD::Vertex default_vertex{};
	if (default_header.Version != 0.0f || default_material.Alpha != 1.0f ||
		default_bone.ParentNo != 0 || default_vertex.BoneWeight != 0) { return 23; }
	FILE* file{};
	if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 2; }
	const char signature[3]{ 'P', 'm', 'd' };
	if (fwrite(signature, sizeof(signature), 1, file) != 1 || fclose(file) != 0) { return 3; }
	PMDParser parser{};
	Model::ModelData model{};
	model.Indices.push_back(42);
	try {
		parser.Load(argv[1], model);
		return 4;
	}
	catch (const std::runtime_error&) {
		if (model.Indices.size() != 1 || model.Indices[0] != 42) { return 5; }
	}
	file = nullptr;
	if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 6; }
	const PMD::Header header{};
	const uint32_t zero{};
	const uint16_t zero_bones{};
	if (fwrite(signature, sizeof(signature), 1, file) != 1 ||
		fwrite(&header, sizeof(header), 1, file) != 1 ||
		fwrite(&zero, sizeof(zero), 1, file) != 1 ||
		fwrite(&zero, sizeof(zero), 1, file) != 1 ||
		fwrite(&zero, sizeof(zero), 1, file) != 1 ||
		fwrite(&zero_bones, sizeof(zero_bones), 1, file) != 1 || fclose(file) != 0) { return 7; }
	if (!parser.Load(argv[1], model) || !model.Indices.empty() || !model.Vertices.empty()) { return 8; }
	file = nullptr;
	if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 9; }
	const uint32_t one{ 1 };
	if (fwrite(signature, sizeof(signature), 1, file) != 1 ||
		fwrite(&header, sizeof(header), 1, file) != 1 ||
		fwrite(&one, sizeof(one), 1, file) != 1 || fclose(file) != 0) { return 10; }
	model.Indices.push_back(99);
	try {
		parser.Load(argv[1], model);
		return 11;
	}
	catch (const std::runtime_error&) {
		if (model.Indices.size() != 1 || model.Indices[0] != 99) { return 12; }
	}
	file = nullptr;
	if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 13; }
	PMD::Bone bone{};
	std::memset(bone.BoneName, 'B', sizeof(bone.BoneName));
	bone.ParentNo = 0x4242;
	bone.NextNo = 0x4242;
	bone.TypeNo = 0x42;
	bone.IKBoneNo = 0x4242;
	const uint16_t one_bone{ 1 };
	if (fwrite(signature, sizeof(signature), 1, file) != 1 ||
		fwrite(&header, sizeof(header), 1, file) != 1 ||
		fwrite(&zero, sizeof(zero), 1, file) != 1 ||
		fwrite(&zero, sizeof(zero), 1, file) != 1 ||
		fwrite(&zero, sizeof(zero), 1, file) != 1 ||
		fwrite(&one_bone, sizeof(one_bone), 1, file) != 1 ||
		fwrite(&bone, sizeof(bone), 1, file) != 1 || fclose(file) != 0) { return 14; }
	if (!parser.Load(argv[1], model) || model.Bones.size() != 1 ||
		model.Bones[0].Name != std::string(20, 'B')) { return 15; }
	file = nullptr;
	if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 16; }
	PMD::Material material{};
	std::memset(material.TexFilePath, 'T', sizeof(material.TexFilePath));
	if (fwrite(signature, sizeof(signature), 1, file) != 1 ||
		fwrite(&header, sizeof(header), 1, file) != 1 ||
		fwrite(&zero, sizeof(zero), 1, file) != 1 ||
		fwrite(&zero, sizeof(zero), 1, file) != 1 ||
		fwrite(&one, sizeof(one), 1, file) != 1 ||
		fwrite(&material, sizeof(material), 1, file) != 1 ||
		fwrite(&zero_bones, sizeof(zero_bones), 1, file) != 1 || fclose(file) != 0) { return 17; }
	if (!parser.Load(argv[1], model) || model.Materials.size() != 1 ||
		model.Materials[0].Textures.BaseTexture.filename().string() != std::string(20, 'T')) { return 18; }
	for (int section = 0; section < 4; ++section) {
		file = nullptr;
		if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 19; }
		const uint32_t large{ section == 2 ? 0x7fffffffu : (std::numeric_limits<uint32_t>::max)() };
		const uint16_t large_bones{ (std::numeric_limits<uint16_t>::max)() };
		bool written = fwrite(signature, sizeof(signature), 1, file) == 1 && fwrite(&header, sizeof(header), 1, file) == 1;
		for (int i = 0; i < section && written; ++i) { written = fwrite(&zero, sizeof(zero), 1, file) == 1; }
		if (written && section < 3) { written = fwrite(&large, sizeof(large), 1, file) == 1; }
		if (written && section == 3) { written = fwrite(&large_bones, sizeof(large_bones), 1, file) == 1; }
		const int close_result = fclose(file);
		if (!written || close_result != 0) { return 20; }
		try {
			parser.Load(argv[1], model);
			return 21;
		}
		catch (const std::runtime_error&) {
			if (model.Materials.size() != 1 ||
				model.Materials[0].Textures.BaseTexture.filename().string() != std::string(20, 'T')) { return 22; }
		}
	}
	file = nullptr;
	if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 24; }
	const PMD::Vertex vertex{};
	const uint16_t invalid_index{ 1 };
	if (fwrite(signature, sizeof(signature), 1, file) != 1 ||
		fwrite(&header, sizeof(header), 1, file) != 1 ||
		fwrite(&one, sizeof(one), 1, file) != 1 ||
		fwrite(&vertex, sizeof(vertex), 1, file) != 1 ||
		fwrite(&one, sizeof(one), 1, file) != 1 ||
		fwrite(&invalid_index, sizeof(invalid_index), 1, file) != 1 ||
		fwrite(&zero, sizeof(zero), 1, file) != 1 ||
		fwrite(&zero_bones, sizeof(zero_bones), 1, file) != 1 || fclose(file) != 0) { return 25; }
	try {
		parser.Load(argv[1], model);
		return 26;
	}
	catch (const std::runtime_error&) {
		if (model.Materials.size() != 1) { return 27; }
	}
	file = nullptr;
	if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 28; }
	const uint32_t three{ 3 };
	const uint16_t valid_indices[3]{};
	if (fwrite(signature, sizeof(signature), 1, file) != 1 ||
		fwrite(&header, sizeof(header), 1, file) != 1 ||
		fwrite(&one, sizeof(one), 1, file) != 1 ||
		fwrite(&vertex, sizeof(vertex), 1, file) != 1 ||
		fwrite(&three, sizeof(three), 1, file) != 1 ||
		fwrite(valid_indices, sizeof(valid_indices), 1, file) != 1 ||
		fwrite(&zero, sizeof(zero), 1, file) != 1 ||
		fwrite(&zero_bones, sizeof(zero_bones), 1, file) != 1 || fclose(file) != 0) { return 29; }
	if (!parser.Load(argv[1], model) || model.Indices.size() != 3 || model.Indices[0] != 0) { return 30; }
	for (bool invalid : { true, false }) {
		file = nullptr;
		if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 31; }
		PMD::Material range_material{};
		range_material.ToonIdx = 255;
		range_material.IndicesNum = 2;
		PMD::Material second_material{};
		second_material.ToonIdx = 255;
		second_material.IndicesNum = invalid ? 2u : 1u;
		const uint32_t two{ 2 };
		if (fwrite(signature, sizeof(signature), 1, file) != 1 ||
			fwrite(&header, sizeof(header), 1, file) != 1 ||
			fwrite(&one, sizeof(one), 1, file) != 1 ||
			fwrite(&vertex, sizeof(vertex), 1, file) != 1 ||
			fwrite(&three, sizeof(three), 1, file) != 1 ||
			fwrite(valid_indices, sizeof(valid_indices), 1, file) != 1 ||
			fwrite(&two, sizeof(two), 1, file) != 1 ||
			fwrite(&range_material, sizeof(range_material), 1, file) != 1 ||
			fwrite(&second_material, sizeof(second_material), 1, file) != 1 ||
			fwrite(&zero_bones, sizeof(zero_bones), 1, file) != 1 || fclose(file) != 0) { return 32; }
		try {
			if (!parser.Load(argv[1], model)) { return 33; }
			if (invalid) { return 34; }
			if (model.Materials.size() != 2 || model.Materials[0].NumFaceCount != 2 ||
				model.Materials[1].NumFaceCount != 1) { return 35; }
		}
		catch (const std::runtime_error&) {
			if (!invalid || model.Indices.size() != 3) { return 36; }
		}
	}
	return 0;
}
