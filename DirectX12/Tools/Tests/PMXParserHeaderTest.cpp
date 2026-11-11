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
	for (int variant = 0; variant < 5; ++variant) {
		file = nullptr;
		if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 29; }
		const uint8_t vertex_prefix[32]{};
		const uint8_t sdef{ 3 };
		const uint8_t bone_indices[2]{};
		const float vertex_values[11]{};
		const uint32_t empty_sections[4]{};
		bool ok = fwrite(&header, PMX::HEADER_SIZE, 1, file) == 1 &&
			fwrite(names, sizeof(names), 1, file) == 1;
		const uint32_t count = (variant >= 1 && variant <= 3) ? 1 : 0;
		ok = ok && fwrite(&count, sizeof(count), 1, file) == 1;
		if (count != 0) {
			ok = ok && fwrite(vertex_prefix, sizeof(vertex_prefix), 1, file) == 1 &&
				fwrite(&sdef, sizeof(sdef), 1, file) == 1 &&
				fwrite(bone_indices, sizeof(bone_indices), 1, file) == 1 &&
				fwrite(vertex_values, sizeof(vertex_values), 1, file) == 1;
		}
		if (variant != 1 && variant != 3) { ok = ok && fwrite(empty_sections, sizeof(empty_sections), 1, file) == 1; }
		const int result = fclose(file);
		if (!ok || result != 0) { return 30; }
		if (variant == 1 || variant == 3) {
			try { parser.Load(argv[1], model); return 31; }
			catch (const std::runtime_error&) {
				if (parser.HasUnsupportedSdef() != (variant == 3) || model.Vertices.size() != (variant == 3 ? 1u : 0u)) { return 32; }
			}
		}
		else if (!parser.Load(argv[1], model) || parser.HasUnsupportedSdef() != (variant == 2)) { return 33; }
	}
	for (uint8_t index : { uint8_t{ 0 }, uint8_t{ 1 } }) {
		file = nullptr;
		if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 34; }
		const uint8_t vertex_prefix[32]{};
		const uint8_t weight_type{};
		const uint8_t bone_index{};
		const float edge{};
		const uint32_t index_count{ 1 };
		const uint32_t empty_sections[3]{};
		const bool ok = fwrite(&header, PMX::HEADER_SIZE, 1, file) == 1 &&
			fwrite(names, sizeof(names), 1, file) == 1 &&
			fwrite(&vertex_count, sizeof(vertex_count), 1, file) == 1 &&
			fwrite(vertex_prefix, sizeof(vertex_prefix), 1, file) == 1 &&
			fwrite(&weight_type, sizeof(weight_type), 1, file) == 1 &&
			fwrite(&bone_index, sizeof(bone_index), 1, file) == 1 &&
			fwrite(&edge, sizeof(edge), 1, file) == 1 &&
			fwrite(&index_count, sizeof(index_count), 1, file) == 1 &&
			fwrite(&index, sizeof(index), 1, file) == 1 &&
			fwrite(empty_sections, sizeof(empty_sections), 1, file) == 1;
		const int result = fclose(file);
		if (!ok || result != 0) { return 35; }
		model.Indices.assign(1, 42);
		try {
			if (!parser.Load(argv[1], model)) { return 36; }
			if (index != 0 || model.Indices.size() != 1 || model.Indices[0] != 0) { return 37; }
		}
		catch (const std::runtime_error&) {
			if (index != 1 || model.Indices.size() != 1 || model.Indices[0] != 42) { return 38; }
		}
	}
	for (uint32_t second_count : { uint32_t{ 0 }, uint32_t{ 1 } }) {
		file = nullptr;
		if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 39; }
		const uint8_t vertex_prefix[32]{};
		const uint8_t byte{};
		const float edge{};
		const uint32_t zero{};
		const uint32_t one{ 1 };
		const uint32_t two{ 2 };
		const uint32_t empty_names[2]{};
		const uint8_t material_properties[65]{};
		const uint8_t material_textures[5]{};
		bool ok = fwrite(&header, PMX::HEADER_SIZE, 1, file) == 1 &&
			fwrite(names, sizeof(names), 1, file) == 1 &&
			fwrite(&one, sizeof(one), 1, file) == 1 &&
			fwrite(vertex_prefix, sizeof(vertex_prefix), 1, file) == 1 &&
			fwrite(&byte, 1, 1, file) == 1 && fwrite(&byte, 1, 1, file) == 1 &&
			fwrite(&edge, sizeof(edge), 1, file) == 1 &&
			fwrite(&one, sizeof(one), 1, file) == 1 && fwrite(&byte, 1, 1, file) == 1 &&
			fwrite(&zero, sizeof(zero), 1, file) == 1 && fwrite(&two, sizeof(two), 1, file) == 1;
		for (uint32_t count : { one, second_count }) {
			ok = ok && fwrite(empty_names, sizeof(empty_names), 1, file) == 1 &&
				fwrite(material_properties, sizeof(material_properties), 1, file) == 1 &&
				fwrite(material_textures, sizeof(material_textures), 1, file) == 1 &&
				fwrite(&zero, sizeof(zero), 1, file) == 1 && fwrite(&count, sizeof(count), 1, file) == 1;
		}
		ok = ok && fwrite(&zero, sizeof(zero), 1, file) == 1;
		const int result = fclose(file);
		if (!ok || result != 0) { return 40; }
		model.Indices.assign(1, 42);
		try {
			if (!parser.Load(argv[1], model)) { return 41; }
			if (second_count != 0 || model.Materials.size() != 2) { return 42; }
		}
		catch (const std::runtime_error&) {
			if (second_count != 1 || model.Indices.size() != 1 || model.Indices[0] != 42) { return 43; }
		}
	}
	for (uint8_t parent : { uint8_t{ 255 }, uint8_t{ 1 }, uint8_t{ 0 } }) {
		file = nullptr;
		if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 44; }
		const uint32_t empty_sections[8]{};
		const uint32_t one{ 1 };
		const uint32_t empty_names[2]{};
		const uint8_t position[12]{};
		const uint32_t deform_depth{};
		const uint16_t flags{};
		const bool ok = fwrite(&header, PMX::HEADER_SIZE, 1, file) == 1 &&
			fwrite(empty_sections, sizeof(empty_sections), 1, file) == 1 &&
			fwrite(&one, sizeof(one), 1, file) == 1 &&
			fwrite(empty_names, sizeof(empty_names), 1, file) == 1 &&
			fwrite(position, sizeof(position), 1, file) == 1 &&
			fwrite(&parent, sizeof(parent), 1, file) == 1 &&
			fwrite(&deform_depth, sizeof(deform_depth), 1, file) == 1 &&
			fwrite(&flags, sizeof(flags), 1, file) == 1 &&
			fwrite(position, sizeof(position), 1, file) == 1;
		const int result = fclose(file);
		if (!ok || result != 0) { return 45; }
		model.Indices.assign(1, 42);
		try {
			if (!parser.Load(argv[1], model)) { return 46; }
			if (parent != 255 || model.Bones.size() != 1) { return 47; }
		}
		catch (const std::runtime_error&) {
			if (parent == 255 || model.Indices.size() != 1 || model.Indices[0] != 42) { return 48; }
		}
	}
	for (uint8_t second_parent : { uint8_t{ 255 }, uint8_t{ 0 } }) {
		file = nullptr;
		if (fopen_s(&file, argv[1], "wb") != 0) { return 49; }
		const uint32_t empty_sections[8]{};
		const uint32_t bone_count{ 2 };
		const uint32_t empty_names[2]{};
		const uint8_t position[12]{};
		const uint32_t depth{};
		const uint16_t flags{};
		bool ok = fwrite(&header, PMX::HEADER_SIZE, 1, file) == 1 &&
			fwrite(empty_sections, sizeof(empty_sections), 1, file) == 1 &&
			fwrite(&bone_count, sizeof(bone_count), 1, file) == 1;
		for (uint8_t parent : { uint8_t{ 1 }, second_parent }) {
			ok = ok && fwrite(empty_names, sizeof(empty_names), 1, file) == 1 &&
				fwrite(position, sizeof(position), 1, file) == 1 &&
				fwrite(&parent, sizeof(parent), 1, file) == 1 &&
				fwrite(&depth, sizeof(depth), 1, file) == 1 &&
				fwrite(&flags, sizeof(flags), 1, file) == 1 &&
				fwrite(position, sizeof(position), 1, file) == 1;
		}
		const int result = fclose(file);
		if (!ok || result != 0) { return 50; }
		model.Indices.assign(1, 42);
		try {
			if (!parser.Load(argv[1], model)) { return 51; }
			if (second_parent != 255 || model.Bones.size() != 2) { return 52; }
		}
		catch (const std::runtime_error&) {
			if (second_parent != 0 || model.Indices.size() != 1 || model.Indices[0] != 42) { return 53; }
		}
	}
	for (int variant = 0; variant < 3; ++variant) {
		file = nullptr;
		if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 54; }
		PMX::Header current{ header };
		current.Encoding = variant == 1 ? PMX::TextEncodingType::UTF8 : PMX::TextEncodingType::UTF16;
		const uint32_t empty_sections[8]{};
		const uint32_t one{ 1 }, zero{};
		const uint8_t name16[]{ 0xbb, 0x30, 0xf3, 0x30, 0xbf, 0x30, 0xfc, 0x30 };
		const uint8_t name8[]{ 0xe3, 0x82, 0xbb, 0xe3, 0x83, 0xb3, 0xe3, 0x82, 0xbf, 0xe3, 0x83, 0xbc };
		const uint32_t length = variant == 1 ? sizeof(name8) : (variant == 2 ? 1u : sizeof(name16));
		const uint8_t* name = variant == 1 ? name8 : name16;
		const uint8_t position[12]{}, parent{ 255 };
		const uint16_t flags{};
		const bool ok = fwrite(&current, PMX::HEADER_SIZE, 1, file) == 1 &&
			fwrite(empty_sections, sizeof(empty_sections), 1, file) == 1 &&
			fwrite(&one, sizeof(one), 1, file) == 1 && fwrite(&length, sizeof(length), 1, file) == 1 &&
			fwrite(name, length, 1, file) == 1 && fwrite(&zero, sizeof(zero), 1, file) == 1 &&
			fwrite(position, sizeof(position), 1, file) == 1 && fwrite(&parent, 1, 1, file) == 1 &&
			fwrite(&zero, sizeof(zero), 1, file) == 1 && fwrite(&flags, sizeof(flags), 1, file) == 1 &&
			fwrite(position, sizeof(position), 1, file) == 1;
		const int result = fclose(file);
		if (!ok || result != 0) { return 55; }
		try {
			if (!parser.Load(argv[1], model)) { return 56; }
			if (variant == 2 || model.Bones.size() != 1 ||
				model.Bones[0].Name != "\xe3\x82\xbb\xe3\x83\xb3\xe3\x82\xbf\xe3\x83\xbc") { return 57; }
		}
		catch (const std::runtime_error&) { if (variant != 2) { return 58; } }
	}

	// ベースと乗算スフィアを別のテクスチャ番号で指定する.
	file = nullptr;
	if (fopen_s(&file, argv[1], "wb") != 0 || !file) { return 59; }
	header.Encoding = PMX::TextEncodingType::UTF8;
	const uint32_t empty_sections[6]{};
	const uint32_t zero{}, two{ 2 }, four{ 4 };
	bool ok = fwrite(&header, PMX::HEADER_SIZE, 1, file) == 1 &&
		fwrite(empty_sections, sizeof(empty_sections), 1, file) == 1 &&
		fwrite(&two, sizeof(two), 1, file) == 1;
	for (const std::string path : { std::string{ "base.png" }, std::string{ "sphere.png" } }) {
		const uint32_t length{ static_cast<uint32_t>(path.size()) };
		ok = ok && fwrite(&length, sizeof(length), 1, file) == 1 &&
			fwrite(path.data(), length, 1, file) == 1;
	}
	ok = ok && fwrite(&four, sizeof(four), 1, file) == 1;
	const uint32_t empty_names[2]{};
	const uint8_t material_properties[65]{};
	const uint8_t material_textures[][5]{
		{ 0, 1, 1, 0, 255 },
		{ 0, 1, 0, 0, 255 },
		{ 0, 255, 1, 0, 255 },
		{ 0, 1, 2, 0, 255 }
	};
	for (const auto& textures : material_textures) {
		ok = ok && fwrite(empty_names, sizeof(empty_names), 1, file) == 1 &&
			fwrite(material_properties, sizeof(material_properties), 1, file) == 1 &&
			fwrite(textures, sizeof(textures), 1, file) == 1 &&
			fwrite(&zero, sizeof(zero), 1, file) == 1 && fwrite(&zero, sizeof(zero), 1, file) == 1;
	}
	ok = ok && fwrite(&zero, sizeof(zero), 1, file) == 1;
	const int material_close = fclose(file);
	if (!ok || material_close != 0) { return 60; }
	if (!parser.Load(argv[1], model) || model.Materials.size() != four) { return 61; }
	for (size_t i{}; i < model.Materials.size(); ++i) {
		const auto& textures = model.Materials[i].Textures;
		if (textures.BaseTexture.filename() != "base.png") { return 62; }
		if (i == 0) {
			if (textures.SphereTexture.filename() != "sphere.png" || !textures.UseSphereMap) { return 63; }
		}
		else if (!textures.SphereTexture.empty() || textures.UseSphereMap) { return 64; }
	}
	return 0;
}
