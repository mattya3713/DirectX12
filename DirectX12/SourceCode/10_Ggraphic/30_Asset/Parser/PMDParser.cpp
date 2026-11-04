#include "PMDParser.h"
#include "99_Utility/String/FilePath/FilePath.h"

#include <algorithm>
#include <cstring>
#include <memory>
#include <stdexcept>

namespace {
	/**********************************************************
	* @brief     : 要素を確保する前にファイルの残量を確認する.
	* @param[in] : pFile 読込中のファイル.
	* @param[in] : Size  要素1件のバイト数.
	* @param[in] : Count 要素数.
	**********************************************************/
	void CheckAvailable(FILE* pFile, size_t Size, size_t Count)
	{
		if (Count == 0) { return; }
		const auto position = _ftelli64(pFile);
		if (position < 0 || _fseeki64(pFile, 0, SEEK_END) != 0) {
			throw std::runtime_error("Cannot inspect PMD file size");
		}
		const auto end = _ftelli64(pFile);
		if (end < position || _fseeki64(pFile, position, SEEK_SET) != 0) {
			throw std::runtime_error("Cannot inspect PMD file size");
		}
		const auto remaining = static_cast<unsigned long long>(end - position);
		if (Count > remaining / Size) { throw std::runtime_error("Truncated PMD file"); }
	}

	/**********************************************************
	* @brief      : 指定した要素数を読み込む.
	* @param[out] : pData 読込先.
	* @param[in]  : Size  要素1件のバイト数.
	* @param[in]  : Count 要素数.
	* @param[in]  : pFile 読込中のファイル.
	**********************************************************/
	void ReadExact(void* pData, size_t Size, size_t Count, FILE* pFile)
	{
		if (Count != 0 && std::fread(pData, Size, Count, pFile) != Count) {
			throw std::runtime_error("Truncated PMD file");
		}
	}
}

// PMDファイルを読み込み、Model::ModelDataへ変換する.
bool PMDParser::Load(const std::string& FilePath, Model::ModelData& OutData)
{
	// ヘッダー読み込み用のシグネチャ.
	char signature[3]{};
	PMD::Header header = {};

	FILE* fp = nullptr;
	auto err = fopen_s(&fp, FilePath.c_str(), "rb");
	if (err != 0 || !fp) {
		throw std::runtime_error(FilePath + "ファイルを開くことができませんでした。");
	}
	std::unique_ptr<FILE, decltype(&std::fclose)> file{ fp, &std::fclose };

	// ヘッダー情報を読み込む.
	ReadExact(signature, sizeof(signature), 1, file.get());
	if (std::memcmp(signature, "Pmd", sizeof(signature)) != 0) {
		throw std::runtime_error("Invalid PMD signature");
	}
	ReadExact(&header, sizeof(header), 1, file.get());
	Model::ModelData loaded_data{};

	// 頂点データ読み込み.
	ReadVertices(file.get(), loaded_data);

	// インデックスデータ読み込み.
	ReadFaces(file.get(), loaded_data);

	// マテリアルデータ読み込み.
	ReadMaterials(file.get(), FilePath, loaded_data);

	// ボーンデータ読み込み.
	ReadBones(file.get(), loaded_data);

	OutData = std::move(loaded_data);
	return true;
}

// 頂点を読み込む.
void PMDParser::ReadVertices(FILE* fp, Model::ModelData& OutData)
{
	uint32_t vert_num = 0;
	ReadExact(&vert_num, sizeof(vert_num), 1, fp);
	CheckAvailable(fp, sizeof(PMD::Vertex), vert_num);

	std::vector<PMD::Vertex> pmd_vertices(vert_num);
	ReadExact(pmd_vertices.data(), sizeof(PMD::Vertex), pmd_vertices.size(), fp);

	OutData.Vertices.resize(vert_num);
	for (uint32_t i = 0; i < vert_num; ++i) {
		const PMD::Vertex& src = pmd_vertices[i];
		Model::Vertex& dst = OutData.Vertices[i];

		dst.Position = src.Pos;
		dst.Normal = src.Normal;
		dst.UV = src.UV;

		// PMDは2ボーンまでのウェイトのみ(共通レイアウトの残り2枠は既定値のまま).
		dst.BoneIndices[0] = src.BoneNo[0];
		dst.BoneIndices[1] = src.BoneNo[1];
		dst.BoneWeights[0] = src.BoneWeight / 100.0f; // BoneWeightは0～100の百分率.
		dst.BoneWeights[1] = 1.0f - dst.BoneWeights[0];

		dst.Edge = src.EdgeFlg ? 1.0f : 0.0f;
	}
}

// 面のインデックスを読み込む.
void PMDParser::ReadFaces(FILE* fp, Model::ModelData& OutData)
{
	uint32_t indices_num = 0;
	ReadExact(&indices_num, sizeof(indices_num), 1, fp);
	CheckAvailable(fp, sizeof(uint16_t), indices_num);

	std::vector<uint16_t> indices(indices_num);
	ReadExact(indices.data(), sizeof(uint16_t), indices.size(), fp);

	OutData.Indices.resize(indices_num);
	for (uint32_t i = 0; i < indices_num; ++i) {
		if (indices[i] >= OutData.Vertices.size()) { throw std::runtime_error("Invalid PMD vertex index"); }
		OutData.Indices[i] = indices[i];
	}
}

// 材質を読み込む.
void PMDParser::ReadMaterials(FILE* fp, const std::string& FilePath, Model::ModelData& OutData)
{
	int material_num = 0;
	ReadExact(&material_num, sizeof(material_num), 1, fp);
	if (material_num < 0) { throw std::runtime_error("Invalid PMD material count"); }
	CheckAvailable(fp, sizeof(PMD::Material), static_cast<size_t>(material_num));

	std::vector<PMD::Material> pmd_materials(material_num);
	ReadExact(pmd_materials.data(), sizeof(PMD::Material), pmd_materials.size(), fp);

	OutData.Materials.resize(material_num);
	size_t index_offset{};
	for (int i = 0; i < material_num; ++i) {
		const PMD::Material& src = pmd_materials[i];
		if (src.IndicesNum > OutData.Indices.size() - index_offset) {
			throw std::runtime_error("Invalid PMD material index range");
		}
		index_offset += src.IndicesNum;
		Model::Material& material = OutData.Materials[i];

		material.Diffuse = DirectX::XMFLOAT4(src.Diffuse.x, src.Diffuse.y, src.Diffuse.z, src.Alpha);
		material.Specular = src.Specular;
		material.SpecularPower = src.Specularity;
		material.Ambient = src.Ambient;
		material.NumFaceCount = src.IndicesNum;

		// Idxが255ならトゥーンなし。この場合、元実装に合わせテクスチャ解決自体を行わない.
		if (src.ToonIdx == 255) { continue; }

		char toon_file_path[32];
		sprintf_s(toon_file_path, "Data/Image/toon/toon%02d.bmp", src.ToonIdx + 1);
		material.Textures.ToonTexture = toon_file_path;
		material.Textures.UseToonMap = true;

		const char* p_tex_end = std::find(src.TexFilePath, src.TexFilePath + sizeof(src.TexFilePath), '\0');
		if (p_tex_end == src.TexFilePath) { continue; }

		// ベーステクスチャパスの分解(*区切りで sph/spa と併記されている場合がある).
		std::string tex_file_name{ src.TexFilePath, p_tex_end };
		std::string sph_file_name = "";
		std::string spa_file_name = "";

		if (std::count(tex_file_name.begin(), tex_file_name.end(), '*') > 0) {
			auto name_pair = MyFilePath::SplitFileName(tex_file_name);
			if (MyFilePath::GetExtension(name_pair.first) == "sph") {
				tex_file_name = name_pair.second;
				sph_file_name = name_pair.first;
			}
			else if (MyFilePath::GetExtension(name_pair.first) == "spa") {
				tex_file_name = name_pair.second;
				spa_file_name = name_pair.first;
			}
			else {
				tex_file_name = name_pair.first;
				if (MyFilePath::GetExtension(name_pair.second) == "sph") {
					sph_file_name = name_pair.second;
				}
				else if (MyFilePath::GetExtension(name_pair.second) == "spa") {
					spa_file_name = name_pair.second;
				}
			}
		}
		else {
			if (MyFilePath::GetExtension(tex_file_name) == "sph") {
				sph_file_name = tex_file_name;
				tex_file_name = "";
			}
			else if (MyFilePath::GetExtension(tex_file_name) == "spa") {
				spa_file_name = tex_file_name;
				tex_file_name = "";
			}
		}

		if (!tex_file_name.empty()) {
			material.Textures.BaseTexture = MyFilePath::GetTexPath(FilePath, tex_file_name.c_str());
		}
		if (!sph_file_name.empty()) {
			material.Textures.SphereTexture = MyFilePath::GetTexPath(FilePath, sph_file_name.c_str());
		}
		if (!spa_file_name.empty()) {
			material.Textures.SphereAddTexture = MyFilePath::GetTexPath(FilePath, spa_file_name.c_str());
		}
	}
}

// ボーンを読み込む.
void PMDParser::ReadBones(FILE* fp, Model::ModelData& OutData)
{
	unsigned short bone_num = 0;
	ReadExact(&bone_num, sizeof(bone_num), 1, fp);
	CheckAvailable(fp, sizeof(PMD::Bone), bone_num);

	std::vector<PMD::Bone> pmd_bones(bone_num);
	ReadExact(pmd_bones.data(), sizeof(PMD::Bone), bone_num, fp);

	OutData.Bones.resize(bone_num);
	for (size_t i = 0; i < pmd_bones.size(); ++i) {
		const PMD::Bone& src = pmd_bones[i];
		Model::Bone& bone = OutData.Bones[i];

		const auto* p_name = reinterpret_cast<const char*>(src.BoneName);
		const char* p_name_end = std::find(p_name, p_name + sizeof(src.BoneName), '\0');
		bone.Name.assign(p_name, p_name_end);
		bone.Position = src.Pos;
		bone.ParentBoneIndex = src.ParentNo;
	}
}
