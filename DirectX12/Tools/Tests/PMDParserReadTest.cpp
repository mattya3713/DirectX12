#include "10_Ggraphic/30_Asset/Parser/PMDParser.h"

#include <cstdio>
#include <stdexcept>
#include <type_traits>

static_assert(std::is_nothrow_move_assignable_v<Model::ModelData>);

int main(int argc, char** argv)
{
	if (argc != 2) { return 1; }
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
	return 0;
}
