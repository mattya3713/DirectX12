#include "PMXParser.h"
#include "99_Utility/String/FilePath/FilePath.h"
#include "99_Utility/String/String.h"

#include <iterator>
#include <limits>
#include <memory>
#include <stdexcept>
#include <utility>

namespace {
	void CheckAvailable(FILE* pFile, size_t Size, size_t Count)
	{
		if (Count == 0) { return; }
		const auto position = _ftelli64(pFile);
		if (position < 0 || _fseeki64(pFile, 0, SEEK_END) != 0) {
			throw std::runtime_error("Cannot inspect PMX file size");
		}
		const auto end = _ftelli64(pFile);
		if (end < position || _fseeki64(pFile, position, SEEK_SET) != 0) {
			throw std::runtime_error("Cannot inspect PMX file size");
		}
		const auto remaining = static_cast<unsigned long long>(end - position);
		if (Count > remaining / Size) { throw std::runtime_error("Truncated PMX file"); }
	}

	void SkipBytes(FILE* pFile, uint32_t Count)
	{
		CheckAvailable(pFile, 1, Count);
		if (_fseeki64(pFile, Count, SEEK_CUR) != 0) { throw std::runtime_error("Cannot skip PMX data"); }
	}

	void ReadExact(void* pData, size_t Size, size_t Count, FILE* pFile)
	{
		if (Count != 0 && std::fread(pData, Size, Count, pFile) != Count) {
			throw std::runtime_error("Truncated PMX file");
		}
	}
}

// 初期化.
PMXParser::PMXParser() noexcept
	: m_HasUnsupportedSdef{ false }
{
}

// PMXファイルを読み込み、Model::ModelDataへ変換する.
bool PMXParser::Load(const std::string& FilePath, Model::ModelData& OutData)
{
	FILE* fp = nullptr;
	auto err = fopen_s(&fp, FilePath.c_str(), "rb");
	if (err != 0 || !fp) {
		throw std::runtime_error(FilePath + "ファイルを開くことができませんでした。");
	}
	std::unique_ptr<FILE, decltype(&std::fclose)> file{ fp, &std::fclose };

	PMX::Header header{};
	ReadHeader(fp, header);
	Model::ModelData loaded_data{};
	bool has_sdef{};

	// モデル情報を読み込む(内容はスキップ).
	ReadModelInfo(fp, header);

	// 頂点データ読み込み.
	ReadVertices(fp, header, loaded_data, has_sdef);

	// インデックスデータ読み込み.
	ReadFaces(fp, header, loaded_data);

	// テクスチャパス読み込み.
	std::vector<std::string> texture_paths;
	ReadTextures(fp, header, texture_paths);

	// 読み込んだテクスチャパスを、モデルファイルからの相対パスに解決.
	std::string model_dir_path = "";
	size_t last_slash = FilePath.find_last_of("/\\");
	if (last_slash != std::string::npos) {
		model_dir_path = FilePath.substr(0, last_slash + 1);
	}
	for (auto& tex_path : texture_paths) {
		tex_path = MyFilePath::GetTexPath(model_dir_path, tex_path.c_str());
		MyFilePath::ReplaceSlashWithBackslash(&tex_path);
	}

	// マテリアルデータ読み込み.
	ReadMaterials(fp, header, texture_paths, loaded_data);

	// ボーンデータ読み込み.
	ReadBones(fp, header, loaded_data);

	OutData = std::move(loaded_data);
	m_HasUnsupportedSdef = has_sdef;
	return true;
}

// PMXヘッダー読み込み.
void PMXParser::ReadHeader(FILE* fp, PMX::Header& OutHeader)
{
	if (std::fread(&OutHeader, PMX::HEADER_SIZE, 1, fp) != 1) {
		throw std::runtime_error("Truncated PMX header");
	}

	// PMXファイルかどうかの判定.
	if (OutHeader.Signature != PMX::SIGNATURE) {
		throw std::runtime_error("This File is not PMX.");
	}
	if (OutHeader.AdditionalUV > std::size(Model::Vertex{}.AdditionalUV)) {
		throw std::runtime_error("Invalid PMX additional UV count");
	}
	const uint8_t index_sizes[]{ OutHeader.VertexIndexSize, OutHeader.TextureIndexSize,
		OutHeader.MaterialIndexSize, OutHeader.BoneIndexSize, OutHeader.MorphIndexSize,
		OutHeader.RigidBodyIndexSize };
	for (uint8_t size : index_sizes) {
		if (size != 1 && size != 2 && size != 4) {
			throw std::runtime_error("Invalid PMX index size");
		}
	}
}

// モデル情報を読み飛ばす.
void PMXParser::ReadModelInfo(FILE* fp, const PMX::Header& Header)
{
	// モデル名(日本語).
	uint32_t name_length = {};
	ReadExact(&name_length, sizeof(name_length), 1, fp);
	SkipBytes(fp, name_length);

	// モデル名(英語).
	uint32_t name_english_length = {};
	ReadExact(&name_english_length, sizeof(name_english_length), 1, fp);
	SkipBytes(fp, name_english_length);

	// モデルコメント(日本語).
	uint32_t comment_length = {};
	ReadExact(&comment_length, sizeof(comment_length), 1, fp);
	SkipBytes(fp, comment_length);

	// モデルコメント(英語).
	uint32_t comment_english_length = {};
	ReadExact(&comment_english_length, sizeof(comment_english_length), 1, fp);
	SkipBytes(fp, comment_english_length);
}

// 頂点の読み込み.
void PMXParser::ReadVertices(FILE* fp, const PMX::Header& Header, Model::ModelData& OutData, bool& OutHasSdef)
{
	uint32_t vertices_num;
	ReadExact(&vertices_num, sizeof(vertices_num), 1, fp);
	// 追加UVなし・BDEF1・1バイトのボーン番号が最短.
	constexpr size_t MIN_VERTEX_BYTES = sizeof(DirectX::XMFLOAT3) * 2 + sizeof(DirectX::XMFLOAT2) +
		sizeof(uint8_t) * 2 + sizeof(float);
	CheckAvailable(fp, MIN_VERTEX_BYTES, vertices_num);
	OutData.Vertices.resize(vertices_num);

	for (uint32_t i = 0; i < vertices_num; ++i) {
		ReadExact(&OutData.Vertices[i].Position, sizeof(DirectX::XMFLOAT3), 1, fp);
		ReadExact(&OutData.Vertices[i].Normal, sizeof(DirectX::XMFLOAT3), 1, fp);
		ReadExact(&OutData.Vertices[i].UV, sizeof(DirectX::XMFLOAT2), 1, fp);

		if (Header.AdditionalUV > 0) {
			ReadExact(&OutData.Vertices[i].AdditionalUV[0], sizeof(DirectX::XMFLOAT4) * static_cast<size_t>(Header.AdditionalUV), 1, fp);
		}

		uint8_t weight_type;
		ReadExact(&weight_type, sizeof(uint8_t), 1, fp);

		for (int j = 0; j < 4; ++j) { // 念のため初期化しておく.
			OutData.Vertices[i].BoneIndices[j] = 0;
			OutData.Vertices[i].BoneWeights[j] = 0.0f;
		}

		switch (weight_type) {
			case 0: // BDEF1
				OutData.Vertices[i].BoneIndices[0] = ReadAndCastSignedIndices(fp, Header.BoneIndexSize);
				OutData.Vertices[i].BoneWeights[0] = 1.0f;
				break;
			case 1: // BDEF2
				OutData.Vertices[i].BoneIndices[0] = ReadAndCastSignedIndices(fp, Header.BoneIndexSize);
				OutData.Vertices[i].BoneIndices[1] = ReadAndCastSignedIndices(fp, Header.BoneIndexSize);
				ReadExact(&OutData.Vertices[i].BoneWeights[0], sizeof(float), 1, fp);
				OutData.Vertices[i].BoneWeights[1] = 1.0f - OutData.Vertices[i].BoneWeights[0];
				break;
			case 2: // BDEF4
				OutData.Vertices[i].BoneIndices[0] = ReadAndCastSignedIndices(fp, Header.BoneIndexSize);
				OutData.Vertices[i].BoneIndices[1] = ReadAndCastSignedIndices(fp, Header.BoneIndexSize);
				OutData.Vertices[i].BoneIndices[2] = ReadAndCastSignedIndices(fp, Header.BoneIndexSize);
				OutData.Vertices[i].BoneIndices[3] = ReadAndCastSignedIndices(fp, Header.BoneIndexSize);
				ReadExact(&OutData.Vertices[i].BoneWeights[0], sizeof(float), 1, fp);
				ReadExact(&OutData.Vertices[i].BoneWeights[1], sizeof(float), 1, fp);
				ReadExact(&OutData.Vertices[i].BoneWeights[2], sizeof(float), 1, fp);
				ReadExact(&OutData.Vertices[i].BoneWeights[3], sizeof(float), 1, fp);
				break;
			case 3: // SDEF
				OutHasSdef = true;
				OutData.Vertices[i].BoneIndices[0] = ReadAndCastSignedIndices(fp, Header.BoneIndexSize);
				OutData.Vertices[i].BoneIndices[1] = ReadAndCastSignedIndices(fp, Header.BoneIndexSize);
				ReadExact(&OutData.Vertices[i].BoneWeights[0], sizeof(float), 1, fp);
				ReadExact(&OutData.Vertices[i].SDEF_C, sizeof(DirectX::XMFLOAT3), 1, fp);
				ReadExact(&OutData.Vertices[i].SDEF_R0, sizeof(DirectX::XMFLOAT3), 1, fp);
				ReadExact(&OutData.Vertices[i].SDEF_R1, sizeof(DirectX::XMFLOAT3), 1, fp);
				OutData.Vertices[i].BoneWeights[1] = 1.0f - OutData.Vertices[i].BoneWeights[0];
				break;
			default:
				throw std::runtime_error("Unknown WeightType.");
		}
		ReadExact(&OutData.Vertices[i].Edge, sizeof(float), 1, fp);
	}
}

// 面の読み込み.
void PMXParser::ReadFaces(FILE* fp, const PMX::Header& Header, Model::ModelData& OutData)
{
	uint32_t indices_num;
	ReadExact(&indices_num, sizeof(indices_num), 1, fp);
	CheckAvailable(fp, Header.VertexIndexSize, indices_num);
	OutData.Indices.resize(indices_num);

	for (uint32_t i = 0; i < indices_num; ++i) {
		OutData.Indices[i] = ReadAndCastIndices(fp, Header.VertexIndexSize);
		if (OutData.Indices[i] >= OutData.Vertices.size()) {
			throw std::runtime_error("PMX vertex index out of range");
		}
	}
}

// テクスチャの読み込み.
void PMXParser::ReadTextures(FILE* fp, const PMX::Header& Header, std::vector<std::string>& OutTexturePaths)
{
	uint32_t textures_num;
	ReadExact(&textures_num, sizeof(uint32_t), 1, fp);
	CheckAvailable(fp, sizeof(uint32_t), textures_num);
	OutTexturePaths.resize(textures_num);

	for (uint32_t i = 0; i < textures_num; ++i) {
		ReadString(fp, OutTexturePaths[i], Header.Encoding);
	}
}

// 材質のテクスチャパスを解決.
void PMXParser::ResolveMaterialTextures(
	uint32_t TextureIndex, uint32_t SphereTextureIndex, uint8_t SphereMode,
	const std::vector<std::string>& TexturePaths,
	std::string& OutBasePath, std::string& OutSpherePath)
{
	OutBasePath = "";
	OutSpherePath = "";

	if (TextureIndex < TexturePaths.size()) {
		OutBasePath = TexturePaths[TextureIndex];
	}

	// 乗算用の番号があれば、ベースと別に解決する.
	if (SphereMode == 1 && SphereTextureIndex < TexturePaths.size()) {
		OutSpherePath = TexturePaths[SphereTextureIndex];
		return;
	}

	if (SphereMode > 0) {
		// スフィアマップは通常、ベーステクスチャのファイル名と*区切りで併記されている場合がある(例: base.bmp*base.sph).
		auto name_pair = MyFilePath::SplitFileName(OutBasePath);
		std::string ext1 = MyFilePath::GetExtension(name_pair.first);
		std::string ext2 = MyFilePath::GetExtension(name_pair.second);

		if (ext1 == "sph" || ext1 == "spa") {
			OutSpherePath = name_pair.first;
			OutBasePath = name_pair.second;
		}
		else if (ext2 == "sph" || ext2 == "spa") {
			OutSpherePath = name_pair.second;
			OutBasePath = name_pair.first;
		}
	}
	else {
		// スフィアマップが独立している場合や、ベーステクスチャに.sph拡張子が付いている場合.
		std::string ext = MyFilePath::GetExtension(OutBasePath);
		if (ext == "sph" || ext == "spa") {
			OutSpherePath = OutBasePath;
			OutBasePath = ""; // ベーステクスチャはなし.
		}
	}
}

// 材質の読み込み.
void PMXParser::ReadMaterials(FILE* fp, const PMX::Header& Header, const std::vector<std::string>& TexturePaths, Model::ModelData& OutData)
{
	uint32_t material_num;
	ReadExact(&material_num, sizeof(material_num), 1, fp);
	CheckAvailable(fp, 1, material_num);
	OutData.Materials.resize(material_num);
	size_t index_offset{};

	for (uint32_t i = 0; i < material_num; ++i) {
		Model::Material& material = OutData.Materials[i];

		std::string name, english_name;
		ReadString(fp, name, Header.Encoding);
		ReadString(fp, english_name, Header.Encoding);
		material.Name = name;

		ReadExact(&material.Diffuse, sizeof(DirectX::XMFLOAT4), 1, fp);
		ReadExact(&material.Specular, sizeof(DirectX::XMFLOAT3), 1, fp);
		ReadExact(&material.SpecularPower, sizeof(float), 1, fp);
		ReadExact(&material.Ambient, sizeof(DirectX::XMFLOAT3), 1, fp);

		uint8_t draw_mode = 0;
		ReadExact(&draw_mode, sizeof(uint8_t), 1, fp);

		DirectX::XMFLOAT4 edge_color = {};
		float edge_size = 0.0f;
		ReadExact(&edge_color, sizeof(DirectX::XMFLOAT4), 1, fp);
		ReadExact(&edge_size, sizeof(float), 1, fp);

		uint32_t texture_index = ReadAndCastSignedIndices(fp, Header.TextureIndexSize);
		uint32_t sphere_texture_index = ReadAndCastSignedIndices(fp, Header.TextureIndexSize);

		uint8_t sphere_mode = 0;
		uint8_t toon_flag = 0;
		ReadExact(&sphere_mode, sizeof(uint8_t), 1, fp);
		ReadExact(&toon_flag, sizeof(uint8_t), 1, fp);

		uint32_t toon_texture_index = 0;
		if (toon_flag == 0) { // モデル固有のトゥーン.
			toon_texture_index = ReadAndCastSignedIndices(fp, Header.TextureIndexSize);
		}
		else { // 共通トゥーン(PMXファイル内のindexは1?10).
			uint8_t common_toon_index = 0;
			ReadExact(&common_toon_index, sizeof(uint8_t), 1, fp);
			toon_texture_index = common_toon_index;
		}

		std::string memo;
		ReadString(fp, memo, Header.Encoding);
		ReadExact(&material.NumFaceCount, sizeof(uint32_t), 1, fp);
		if (material.NumFaceCount > OutData.Indices.size() - index_offset) {
			throw std::runtime_error("PMX material index range out of bounds");
		}
		index_offset += material.NumFaceCount;

		// ベーステクスチャ/スフィアテクスチャのパス解決.
		std::string base_texture_path, sphere_texture_path;
		ResolveMaterialTextures(texture_index, sphere_texture_index, sphere_mode, TexturePaths,
			base_texture_path, sphere_texture_path);
		material.Textures.BaseTexture = base_texture_path;
		material.Textures.SphereTexture = sphere_texture_path;
		material.Textures.UseSphereMap = !sphere_texture_path.empty() && (sphere_mode == 0 || sphere_mode == 1);

		// トゥーンテクスチャのパス解決.
		if (toon_flag) { // 共通トゥーン.
			char buffer[32];
			sprintf_s(buffer, sizeof(buffer), PMX::COMMON_TOON_PATH, static_cast<int>(toon_texture_index) + 1);
			material.Textures.ToonTexture = buffer;
		}
		else if (toon_texture_index < TexturePaths.size()) { // モデル固有トゥーン.
			material.Textures.ToonTexture = TexturePaths[toon_texture_index];
		}
		material.Textures.UseToonMap = !material.Textures.ToonTexture.empty();
		// それ以外(モデル固有トゥーンのインデックスが無効)はToonTextureを空のままにし、
		// Actor側でレンダラーのデフォルト(黒テクスチャ)を使う.
	}
}

// ボーンの読み込み.
void PMXParser::ReadBones(FILE* fp, const PMX::Header& Header, Model::ModelData& OutData)
{
	uint32_t bone_num;
	ReadExact(&bone_num, sizeof(bone_num), 1, fp);
	CheckAvailable(fp, 1, bone_num);
	OutData.Bones.resize(bone_num);

	for (uint32_t i = 0; i < bone_num; ++i) {
		Model::Bone& bone = OutData.Bones[i];

		std::string english_name;
		ReadString(fp, bone.Name, Header.Encoding, true);
		ReadString(fp, english_name, Header.Encoding);

		ReadExact(&bone.Position, sizeof(DirectX::XMFLOAT3), 1, fp);
		bone.ParentBoneIndex = ReadAndCastSignedIndices(fp, Header.BoneIndexSize);
		if (bone.ParentBoneIndex != Model::Bone::NoParentIndex &&
			(bone.ParentBoneIndex >= bone_num || bone.ParentBoneIndex == i)) {
			throw std::runtime_error("Invalid PMX parent bone index");
		}

		uint32_t deform_depth = 0;
		ReadExact(&deform_depth, sizeof(uint32_t), 1, fp);

		uint16_t bone_flag = 0;
		ReadExact(&bone_flag, sizeof(uint16_t), 1, fp);

		// 以下、ゲームでは未使用のためファイルカーソルを進めるためだけに読み込む.
		if (!(bone_flag & PMX::BoneFlags::TargetShowMode)) {
			DirectX::XMFLOAT3 position_offset = {};
			ReadExact(&position_offset, sizeof(DirectX::XMFLOAT3), 1, fp);
		}
		else {
			ReadAndCastSignedIndices(fp, Header.BoneIndexSize); // LinkBoneIndex.
		}

		if ((bone_flag & PMX::BoneFlags::AppendRotate) || (bone_flag & PMX::BoneFlags::AppendTranslate)) {
			ReadAndCastSignedIndices(fp, Header.BoneIndexSize); // AppendBoneIndex.
			float append_weight = 0.0f;
			ReadExact(&append_weight, sizeof(float), 1, fp);
		}

		if (bone_flag & PMX::BoneFlags::FixedAxis) {
			DirectX::XMFLOAT3 fixed_axis = {};
			ReadExact(&fixed_axis, sizeof(DirectX::XMFLOAT3), 1, fp);
		}

		if (bone_flag & PMX::BoneFlags::LocalAxis) {
			DirectX::XMFLOAT3 local_x_axis = {}, local_z_axis = {};
			ReadExact(&local_x_axis, sizeof(DirectX::XMFLOAT3), 1, fp);
			ReadExact(&local_z_axis, sizeof(DirectX::XMFLOAT3), 1, fp);
		}

		if (bone_flag & PMX::BoneFlags::DeformOuterParent) {
			uint32_t key_value = 0;
			ReadExact(&key_value, sizeof(uint32_t), 1, fp);
		}

		if (bone_flag & PMX::BoneFlags::IK) {
			ReadAndCastSignedIndices(fp, Header.BoneIndexSize); // IKTargetBoneIndex.
			uint32_t ik_iteration_count = 0;
			float ik_limit = 0.0f;
			ReadExact(&ik_iteration_count, sizeof(uint32_t), 1, fp);
			ReadExact(&ik_limit, sizeof(float), 1, fp);

			uint32_t link_count = 0;
			ReadExact(&link_count, sizeof(uint32_t), 1, fp);
			for (uint32_t link = 0; link < link_count; ++link) {
				ReadAndCastSignedIndices(fp, Header.BoneIndexSize); // IKBoneIndex.
				uint8_t enable_limit = 0;
				ReadExact(&enable_limit, sizeof(uint8_t), 1, fp);
				if (enable_limit != 0) {
					DirectX::XMFLOAT3 limit_min = {}, limit_max = {};
					ReadExact(&limit_min, sizeof(DirectX::XMFLOAT3), 1, fp);
					ReadExact(&limit_max, sizeof(DirectX::XMFLOAT3), 1, fp);
				}
			}
		}
	}

	// 親をたどり、ボーン階層の循環を検出する.
	std::vector<uint8_t> visited(bone_num, 0);
	for (uint32_t i = 0; i < bone_num; ++i) {
		uint32_t current{ i };
		while (current != Model::Bone::NoParentIndex && visited[current] == 0) {
			visited[current] = 1;
			current = OutData.Bones[current].ParentBoneIndex;
		}
		if (current != Model::Bone::NoParentIndex && visited[current] == 1) {
			throw std::runtime_error("Cyclic PMX bone hierarchy");
		}
		current = i;
		while (current != Model::Bone::NoParentIndex && visited[current] == 1) {
			visited[current] = 2;
			current = OutData.Bones[current].ParentBoneIndex;
		}
	}
}

// PMXバイナリからインデックスを読み込み、uint32_tに変換して返す.
uint32_t PMXParser::ReadAndCastIndices(FILE* fp, uint8_t IndexSize)
{
	uint32_t value = 0;
	if (IndexSize == 1) {
		uint8_t val; ReadExact(&val, sizeof(uint8_t), 1, fp); value = val;
	}
	else if (IndexSize == 2) {
		uint16_t val; ReadExact(&val, sizeof(uint16_t), 1, fp); value = val;
	}
	else if (IndexSize == 4) {
		ReadExact(&value, sizeof(uint32_t), 1, fp);
	}
	else {
		throw std::runtime_error("Unknown index size.");
	}
	return value;
}

// 符号ありインデックスの読み込み.
uint32_t PMXParser::ReadAndCastSignedIndices(FILE* fp, uint8_t IndexSize)
{
	int32_t value = 0;
	if (IndexSize == 1) {
		int8_t val; ReadExact(&val, sizeof(int8_t), 1, fp); value = val;
	}
	else if (IndexSize == 2) {
		int16_t val; ReadExact(&val, sizeof(int16_t), 1, fp); value = val;
	}
	else if (IndexSize == 4) {
		ReadExact(&value, sizeof(int32_t), 1, fp);
	}
	else {
		throw std::runtime_error("Unknown index size.");
	}
	return static_cast<uint32_t>(value);
}

// 文字列の読み込み.
void PMXParser::ReadString(FILE* fp, std::string& OutString, PMX::TextEncodingType EncodingType, bool BoneName)
{
	uint32_t len;
	ReadExact(&len, sizeof(uint32_t), 1, fp);
	CheckAvailable(fp, 1, len);
	std::vector<uint8_t> buffer(len);
	if (len > 0) {
		ReadExact(buffer.data(), sizeof(uint8_t), len, fp);
	}

	if (buffer.empty()) {
		OutString = "";
		return;
	}

	// UTF16.
	if (EncodingType == PMX::TextEncodingType::UTF16) {
		if (BoneName && (len % sizeof(char16_t) != 0 || len / sizeof(char16_t) > static_cast<size_t>((std::numeric_limits<int>::max)()))) {
			throw std::runtime_error("Invalid PMX bone name length");
		}
		std::u16string utf16_source(reinterpret_cast<const char16_t*>(buffer.data()), len / sizeof(char16_t));
		if (BoneName) {
			const auto* wide = reinterpret_cast<const wchar_t*>(utf16_source.data());
			const int count = static_cast<int>(utf16_source.size());
			const int bytes = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, count, nullptr, 0, nullptr, nullptr);
			if (bytes <= 0) { throw std::runtime_error("Invalid PMX bone name"); }
			OutString.resize(static_cast<size_t>(bytes));
			if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide, count, OutString.data(), bytes, nullptr, nullptr) != bytes) {
				throw std::runtime_error("Cannot convert PMX bone name");
			}
		}
		else { OutString = MyString::UTF16ToUTF8(utf16_source); }
	}
	// UTF8.
	else {
		OutString.assign(reinterpret_cast<char*>(buffer.data()), len);
	}
}
