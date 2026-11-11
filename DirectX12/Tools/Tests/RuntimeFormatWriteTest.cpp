#include <crtdbg.h>
#include <array>
#include <cstdlib>
#include <fstream>
#include <windows.h>

#include "../../SourceCode/10_Ggraphic/30_Asset/RuntimeFormat/RuntimeFormatIO.h"

int main()
{
	SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
	_set_error_mode(_OUT_TO_STDERR);
	_set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
	_CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);
	_CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);

	RuntimeFormat::MmatData material{};
	material.BaseColorTexturePath = "test.png";
	RuntimeFormat::MmatData read_material{};
	if (!RuntimeFormatIO::WriteMmat("material.mmat", material) ||
		!RuntimeFormatIO::ReadMmat("material.mmat", read_material) ||
		read_material.BaseColorTexturePath != material.BaseColorTexturePath) { return 1; }

	RuntimeFormat::MstcData mesh{};
	mesh.Vertices.resize(3);
	mesh.Indices = { 0, 1, 2 };
	mesh.MaterialPath = "material.mmat";
	RuntimeFormat::MstcData read_mesh{};
	if (!RuntimeFormatIO::WriteMstc("mesh.mstc", mesh) ||
		!RuntimeFormatIO::ReadMstc("mesh.mstc", read_mesh) ||
		read_mesh.Indices != mesh.Indices || read_mesh.MaterialPath != mesh.MaterialPath) { return 2; }

	RuntimeFormat::MclpData clip{};
	clip.ClipName = "test";
	clip.Duration = 1.5f;
	RuntimeFormat::MclpBoneTrack track{};
	track.BoneIndex = 2;
	track.Keyframes.push_back(RuntimeFormat::Keyframe{});
	clip.Tracks.push_back(track);
	RuntimeFormat::MclpData read_clip{};
	if (!RuntimeFormatIO::WriteMclp("clip.mclp", clip) ||
		!RuntimeFormatIO::ReadMclp("clip.mclp", read_clip) ||
		read_clip.ClipName != clip.ClipName || read_clip.Duration != clip.Duration ||
		read_clip.Tracks.size() != 1 || read_clip.Tracks[0].Keyframes.size() != 1) { return 3; }

	if (RuntimeFormatIO::WriteMmat("missing_directory/material.mmat", material)) { return 4; }
	RuntimeFormat::MsknData skin{};
	RuntimeFormat::MsknData read_skin{};
	if (!RuntimeFormatIO::WriteMskn("skin.mskn", skin) ||
		!RuntimeFormatIO::ReadMskn("skin.mskn", read_skin) ||
		read_skin.FrontCompositeOpacity != skin.FrontCompositeOpacity) { return 5; }

	RuntimeFormat::MstcData empty_mesh{};
	if (!RuntimeFormatIO::WriteMstc("empty.mstc", empty_mesh) ||
		!RuntimeFormatIO::ReadMstc("empty.mstc", read_mesh) ||
		!read_mesh.MaterialPath.empty()) { return 6; }
	RuntimeFormat::MclpData empty_clip{};
	if (!RuntimeFormatIO::WriteMclp("empty.mclp", empty_clip) ||
		!RuntimeFormatIO::ReadMclp("empty.mclp", read_clip) ||
		!read_clip.ClipName.empty()) { return 7; }

	const RuntimeFormat::MmatHeader legacy_header{ { 'M', 'M', 'A', 'T' }, 2, 0, 0, 0, 0 };
	const std::array<char, 48> legacy_values{};
	const RuntimeFormat::MmatTexturePaths legacy_paths{};
	{
		std::ofstream file{ "legacy.mmat", std::ios::binary };
		file.write(reinterpret_cast<const char*>(&legacy_header), sizeof(legacy_header));
		file.write(legacy_values.data(), legacy_values.size());
		file.write(reinterpret_cast<const char*>(&legacy_paths), sizeof(legacy_paths));
		if (!file) { return 8; }
	}
	if (!RuntimeFormatIO::ReadMmat("legacy.mmat", read_material)) { return 9; }

	for (const char* path : { "material.mmat", "mesh.mstc", "skin.mskn" }) {
		std::ofstream file{ path, std::ios::binary | std::ios::app };
		file.put('\0');
		if (!file) { return 10; }
	}
	if (RuntimeFormatIO::ReadMmat("material.mmat", read_material) ||
		RuntimeFormatIO::ReadMstc("mesh.mstc", read_mesh) ||
		RuntimeFormatIO::ReadMskn("skin.mskn", read_skin)) { return 11; }
	{
		std::fstream file{ "clip.mclp", std::ios::binary | std::ios::in | std::ios::out };
		const std::uint32_t invalid_count = 100;
		file.seekp(8);
		file.write(reinterpret_cast<const char*>(&invalid_count), sizeof(invalid_count));
		if (!file) { return 12; }
	}
	if (RuntimeFormatIO::ReadMclp("clip.mclp", read_clip)) { return 13; }

	if (!RuntimeFormatIO::WriteMmat("material.mmat", material) ||
		!RuntimeFormatIO::WriteMstc("mesh.mstc", mesh) ||
		!RuntimeFormatIO::WriteMskn("skin.mskn", skin) ||
		!RuntimeFormatIO::WriteMclp("clip.mclp", clip)) { return 14; }
	for (const char* path : { "material.mmat", "mesh.mstc", "skin.mskn", "clip.mclp" }) {
		std::fstream file{ path, std::ios::binary | std::ios::in | std::ios::out };
		file.put('X');
		if (!file) { return 15; }
	}
	if (RuntimeFormatIO::ReadMmat("material.mmat", read_material) ||
		RuntimeFormatIO::ReadMstc("mesh.mstc", read_mesh) ||
		RuntimeFormatIO::ReadMskn("skin.mskn", read_skin) ||
		RuntimeFormatIO::ReadMclp("clip.mclp", read_clip)) { return 16; }
	// 頂点数以上のインデックスを読み書きで拒否する.
	RuntimeFormat::MstcData invalid_mesh = mesh;
	invalid_mesh.Indices[0] = static_cast<std::uint16_t>(mesh.Vertices.size());
	if (RuntimeFormatIO::WriteMstc("invalid.mstc", invalid_mesh)) { return 17; }
	RuntimeFormat::MsknData indexed_skin{};
	indexed_skin.Vertices.resize(1);
	indexed_skin.Indices = { 0 };
	indexed_skin.Submeshes.resize(1);
	indexed_skin.Submeshes[0].IndexCount = 1;
	RuntimeFormat::MsknData invalid_skin = indexed_skin;
	invalid_skin.Indices[0] = 1;
	if (RuntimeFormatIO::WriteMskn("invalid.mskn", invalid_skin)) { return 18; }
	if (!RuntimeFormatIO::WriteMstc("bounds.mstc", mesh) ||
		!RuntimeFormatIO::WriteMskn("bounds.mskn", indexed_skin)) { return 19; }
	{
		std::fstream file{ "bounds.mstc", std::ios::binary | std::ios::in | std::ios::out };
		const std::uint16_t index = static_cast<std::uint16_t>(mesh.Vertices.size());
		file.seekp(sizeof(RuntimeFormat::MstcHeader) + mesh.Vertices.size() * sizeof(RuntimeFormat::StaticVertex));
		file.write(reinterpret_cast<const char*>(&index), sizeof(index));
		if (!file) { return 20; }
	}
	{
		std::fstream file{ "bounds.mskn", std::ios::binary | std::ios::in | std::ios::out };
		const std::uint32_t index = 1;
		file.seekp(sizeof(RuntimeFormat::MsknHeader) + indexed_skin.Vertices.size() * sizeof(RuntimeFormat::SkinVertex));
		file.write(reinterpret_cast<const char*>(&index), sizeof(index));
		if (!file) { return 21; }
	}
	// インデックスの検証に失敗した場合も、呼び出し元のデータは保持する.
	read_mesh.MaterialPath = "previous.mmat";
	read_skin.FrontCompositeOpacity = 0.25f;
	if (RuntimeFormatIO::ReadMstc("bounds.mstc", read_mesh) ||
		RuntimeFormatIO::ReadMskn("bounds.mskn", read_skin) ||
		read_mesh.MaterialPath != "previous.mmat" ||
		read_skin.FrontCompositeOpacity != 0.25f) { return 22; }
	// 終端のないボーン名を拒否する.
	RuntimeFormat::MsknData named_skin{};
	named_skin.Bones.resize(1);
	named_skin.Bones[0].ParentIndex = -1;
	if (!RuntimeFormatIO::WriteMskn("name.mskn", named_skin)) { return 23; }
	{
		std::fstream file{ "name.mskn", std::ios::binary | std::ios::in | std::ios::out };
		std::array<char, 64> name{};
		name.fill('A');
		file.seekp(sizeof(RuntimeFormat::MsknHeader));
		file.write(name.data(), name.size());
		if (!file) { return 24; }
	}
	if (RuntimeFormatIO::ReadMskn("name.mskn", read_skin)) { return 25; }
	return 0;
}
