#include "10_Ggraphic/30_Asset/RuntimeFormat/RuntimeConverter.cpp"

#include <cstring>
#include <fstream>
#include <string>

namespace {
	template <typename T>
	void Write(std::ofstream& File, const T& Value)
	{
		File.write(reinterpret_cast<const char*>(&Value), sizeof(Value));
	}

	void WriteString(std::ofstream& File, const std::string& Value)
	{
		Write(File, static_cast<std::uint32_t>(Value.size()));
		File.write(Value.data(), static_cast<std::streamsize>(Value.size()));
	}

	// 変換に必要な頂点・材質・ボーンを1つずつ持つPMXを作る.
	bool WritePmx(const std::filesystem::path& Path, const std::string& BoneName)
	{
		std::ofstream file(Path, std::ios::binary);
		if (!file) { return false; }
		file.write("PMX ", 4);
		Write(file, 2.0f);
		const std::uint8_t header[]{ 8, 1, 0, 1, 1, 1, 1, 1, 1 };
		file.write(reinterpret_cast<const char*>(header), sizeof(header));
		for (int index = 0; index < 4; ++index) { WriteString(file, ""); }

		Write(file, std::uint32_t{ 1 });
		const float vertex[]{ 0, 0, 0, 0, 1, 0, 0, 0 };
		file.write(reinterpret_cast<const char*>(vertex), sizeof(vertex));
		Write(file, std::uint8_t{ 0 }); // BDEF1.
		Write(file, std::uint8_t{ 0 }); // ボーン番号.
		Write(file, 1.0f);
		Write(file, std::uint32_t{ 3 });
		const std::uint8_t indices[]{ 0, 0, 0 };
		file.write(reinterpret_cast<const char*>(indices), sizeof(indices));
		Write(file, std::uint32_t{ 0 }); // テクスチャ数.

		Write(file, std::uint32_t{ 1 }); // 材質数.
		WriteString(file, "");
		WriteString(file, "");
		const float material[]{ 1, 1, 1, 1, 0, 0, 0, 1, 0, 0, 0 };
		file.write(reinterpret_cast<const char*>(material), sizeof(material));
		Write(file, std::uint8_t{ 0 }); // 描画フラグ.
		const float edge[]{ 0, 0, 0, 0, 0 };
		file.write(reinterpret_cast<const char*>(edge), sizeof(edge));
		const std::uint8_t textures[]{ 255, 255, 0, 0, 255 };
		file.write(reinterpret_cast<const char*>(textures), sizeof(textures));
		WriteString(file, "");
		Write(file, std::uint32_t{ 3 });

		Write(file, std::uint32_t{ 1 }); // ボーン数.
		WriteString(file, BoneName);
		WriteString(file, "");
		const float position[]{ 0, 0, 0 };
		file.write(reinterpret_cast<const char*>(position), sizeof(position));
		Write(file, std::uint8_t{ 255 }); // 親なし.
		Write(file, std::uint32_t{ 0 });
		Write(file, std::uint16_t{ 0 });
		file.write(reinterpret_cast<const char*>(position), sizeof(position));
		return static_cast<bool>(file);
	}
}

int main()
{
	Model::ModelData model{};
	model.Bones.emplace_back();
	model.Bones[0].Name.assign(63, 'a');
	RuntimeFormat::SkinBone bone{};
	if (!MakePmxBone(model, 0, bone)) { return 1; }
	if (std::string(bone.Name) != model.Bones[0].Name) { return 2; }

	model.Bones[0].Name.assign(64, 'b');
	if (MakePmxBone(model, 0, bone)) { return 3; }
	if (bone.Name[0] != 'a') { return 4; }

	model.Bones[0].Name.clear();
	for (int index = 0; index < 32; ++index) { model.Bones[0].Name += "\xC3\xA9"; }
	if (MakePmxBone(model, 0, bone)) { return 5; }

	// 変換の入口から書き出し・読み戻しまで確認する.
	const std::filesystem::path short_path{ "short_bone.pmx" };
	const std::filesystem::path long_path{ "long_bone.pmx" };
	if (!WritePmx(short_path, std::string(63, 'a')) || !WritePmx(long_path, std::string(64, 'b'))) { return 6; }
	const auto short_result{ RuntimeConverter::ConvertPmx(short_path, {}, "short_output") };
	if (!short_result.Success) { return 7; }
	RuntimeFormat::MsknData loaded{};
	if (!RuntimeFormatIO::ReadMskn("short_output/short_bone.mskn", loaded) || loaded.Bones.size() != 1 ||
		std::string(loaded.Bones[0].Name) != std::string(63, 'a')) { return 8; }
	const auto long_result{ RuntimeConverter::ConvertPmx(long_path, {}, "long_output") };
	if (long_result.Success || long_result.Error != "PMXのボーン名が固定長上限を超えています。") { return 9; }
	return 0;
}
