#include "10_Ggraphic/30_Asset/Parser/PMXParser.h"

#include <cstdio>
#include <stdexcept>
#include <limits>
#include <type_traits>

static_assert(std::is_nothrow_move_assignable_v<Model::ModelData>);

int main(int argc, char** argv)
{
	if (argc != 2) { return 1; }
	for (unsigned char uv_count : { static_cast<unsigned char>(5), static_cast<unsigned char>(4) }) {
		FILE* file{};
		if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 2; }
		PMX::Header header{};
		header.Signature = PMX::SIGNATURE;
		header.Version = 2.0f;
		header.NextDataSize = 8;
		header.AdditionalUV = uv_count;
		header.VertexIndexSize = 1;
		header.TextureIndexSize = 1;
		header.MaterialIndexSize = 1;
		header.BoneIndexSize = 1;
		header.MorphIndexSize = 1;
		header.RigidBodyIndexSize = 1;
		const uint32_t zeros[9]{};
		const bool written = fwrite(&header, PMX::HEADER_SIZE, 1, file) == 1 &&
			fwrite(zeros, sizeof(zeros), 1, file) == 1;
		const int close_result = fclose(file);
		if (!written || close_result != 0) { return 3; }
		PMXParser parser{};
		Model::ModelData model{};
		model.Indices.push_back(42);
		try {
			if (!parser.Load(argv[1], model)) { return 4; }
			if (uv_count == 5) { return 5; }
		}
		catch (const std::runtime_error&) {
			if (uv_count != 5 || model.Indices.size() != 1 || model.Indices[0] != 42) { return 6; }
		}
	}
	FILE* file{};
	if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 7; }
	const bool written = fwrite(PMX::SIGNATURE.data(), PMX::SIGNATURE.size(), 1, file) == 1;
	const int close_result = fclose(file);
	if (!written || close_result != 0) { return 8; }
	PMXParser parser{};
	Model::ModelData model{};
	model.Indices.push_back(42);
	try {
		parser.Load(argv[1], model);
		return 9;
	}
	catch (const std::runtime_error&) {
		if (model.Indices.size() != 1 || model.Indices[0] != 42) { return 10; }
	}
	file = nullptr;
	if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 11; }
	PMX::Header header{};
	header.Signature = PMX::SIGNATURE;
	header.Version = 2.0f;
	header.NextDataSize = 8;
	header.VertexIndexSize = 1;
	header.TextureIndexSize = 1;
	header.MaterialIndexSize = 1;
	header.BoneIndexSize = 1;
	header.MorphIndexSize = 1;
	header.RigidBodyIndexSize = 1;
	const uint32_t names[4]{};
	const uint32_t vertex_count{ 1 };
	const bool body_written = fwrite(&header, PMX::HEADER_SIZE, 1, file) == 1 &&
		fwrite(names, sizeof(names), 1, file) == 1 &&
		fwrite(&vertex_count, sizeof(vertex_count), 1, file) == 1;
	const int body_close = fclose(file);
	if (!body_written || body_close != 0) { return 12; }
	try {
		parser.Load(argv[1], model);
		return 13;
	}
	catch (const std::runtime_error&) {
		if (model.Indices.size() != 1 || model.Indices[0] != 42) { return 14; }
	}
	for (int section = -1; section < 5; ++section) {
		file = nullptr;
		if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 15; }
		const uint32_t zero{};
		const uint32_t large{ (std::numeric_limits<uint32_t>::max)() };
		bool valid_write = fwrite(&header, PMX::HEADER_SIZE, 1, file) == 1;
		if (section >= 0 && valid_write) { valid_write = fwrite(names, sizeof(names), 1, file) == 1; }
		for (int i = 0; i < section && valid_write; ++i) {
			valid_write = fwrite(&zero, sizeof(zero), 1, file) == 1;
		}
		if (valid_write) { valid_write = fwrite(&large, sizeof(large), 1, file) == 1; }
		const int result = fclose(file);
		if (!valid_write || result != 0) { return 16; }
		try {
			parser.Load(argv[1], model);
			return 17;
		}
		catch (const std::runtime_error&) {
			if (model.Indices.size() != 1 || model.Indices[0] != 42) { return 18; }
		}
	}
	file = nullptr;
	if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 19; }
	const uint32_t prefix[]{ 0, 0, 1, (std::numeric_limits<uint32_t>::max)() };
	const bool string_written = fwrite(&header, PMX::HEADER_SIZE, 1, file) == 1 &&
		fwrite(names, sizeof(names), 1, file) == 1 && fwrite(prefix, sizeof(prefix), 1, file) == 1;
	const int string_close = fclose(file);
	if (!string_written || string_close != 0) { return 20; }
	try {
		parser.Load(argv[1], model);
		return 21;
	}
	catch (const std::runtime_error&) {
		if (model.Indices.size() != 1 || model.Indices[0] != 42) { return 22; }
	}
	uint8_t PMX::Header::* index_fields[]{ &PMX::Header::VertexIndexSize, &PMX::Header::TextureIndexSize,
		&PMX::Header::MaterialIndexSize, &PMX::Header::BoneIndexSize,
		&PMX::Header::MorphIndexSize, &PMX::Header::RigidBodyIndexSize };
	for (auto field : index_fields) {
		for (uint8_t width : { uint8_t{ 3 }, uint8_t{ 1 }, uint8_t{ 2 }, uint8_t{ 4 } }) {
			PMX::Header current{ header };
			current.*field = width;
			file = nullptr;
			if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 23; }
			const uint32_t zeros[9]{};
			const bool index_written = fwrite(&current, PMX::HEADER_SIZE, 1, file) == 1 &&
				fwrite(zeros, sizeof(zeros), 1, file) == 1;
			const int index_close = fclose(file);
			if (!index_written || index_close != 0) { return 24; }
			model.Indices.assign(1, 42);
			try {
				if (!parser.Load(argv[1], model)) { return 25; }
				if (width == 3) { return 26; }
				if (!model.Indices.empty()) { return 27; }
			}
			catch (const std::runtime_error&) {
				if (width != 3 || model.Indices.size() != 1 || model.Indices[0] != 42) { return 28; }
			}
		}
	}
	return 0;
}
