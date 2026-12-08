#include "MmdlResource.h"
#include "10_Ggraphic/30_Asset/Texture/CpuTextureData.h"
#include "10_Ggraphic/30_Asset/RuntimeFormat/RuntimeFormatIO.h"
#include "MotionDatabase.h"
#include "StopSoleSelection.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
#include <objbase.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <new>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <DirectXMath.h>

namespace {
	constexpr std::uint32_t MCLP_TICKS_PER_SECOND = 4800;

	// 秒を従来と同じ精度でティックに変換する.
	std::optional<std::uint32_t> TryConvertMclpTime(float Seconds) noexcept
	{
		const float ticks = Seconds * static_cast<float>(MCLP_TICKS_PER_SECOND);
		if (!std::isfinite(ticks) || ticks < 0.0f ||
			static_cast<double>(ticks) > (std::numeric_limits<std::uint32_t>::max)()) {
			return std::nullopt;
		}
		return static_cast<std::uint32_t>(ticks);
	}
}

// MCLPを実行時のボーン番号とティックへ変換する.
bool MmdlResource::TryConvertAnimationClip(const RuntimeFormat::MclpData& Data,
	std::size_t BoneCount, XSkeleton::AnimationClip& OutClip)
{
	const auto duration{ TryConvertMclpTime(Data.Duration) };
	if (!duration) { return false; }

	XSkeleton::AnimationClip clip{};
	clip.Name = Data.ClipName;
	clip.MaxTime = *duration;
	for (const auto& track : Data.Tracks)
	{
		if (track.BoneIndex >= BoneCount) { return false; }
		XSkeleton::BoneAnimation animation{};
		animation.BoneIndex = static_cast<std::int32_t>(track.BoneIndex);
		for (const auto& key : track.Keyframes)
		{
			const auto time{ TryConvertMclpTime(key.Time) };
			if (!time) { return false; }
			animation.PositionKeys.push_back({ *time, key.Position });
			animation.RotationKeys.push_back({ *time, key.Rotation });
			animation.ScaleKeys.push_back({ *time, key.Scale });
		}
		clip.BoneAnimations.push_back(std::move(animation));
	}
	OutClip = std::move(clip);
	return true;
}

// 初期化.
MmdlResource::MmdlResource(const std::filesystem::path& FilePath)
	: m_FilePath                  { FilePath }
	, m_ModelData                 {}
	, m_Skeleton                  {}
	, m_LocalHeight               { 0.0f }
	, m_SkinSubmeshRoles          {}
	, m_FrontCompositeOpacity     { 1.0f }
	, m_FrontCompositeMaxDistance { 0.0f }
	, m_pVertexBuffer             {}
	, m_pIndexBuffer              {}
	, m_pMaterialBuffer           {}
	, m_pBaseTextureResources     {}
	, m_pToonTextureResources     {}
	, m_pSphereTextureResources   {}
	, m_PreparedTextures          {}
	, m_spMotionDatabase          {}
	, m_MotionDatabaseError       {}
	, m_StopSoleVertices          {}
	, m_StopSoleAnkle             { -1, -1 }
	, m_StopSoleToe               { -1, -1 }
	, m_StopSoleValid             { false }
	, m_IsCpuReady                { false }
	, m_CpuMutex                  {}
{
}

// CPUデータの公開.
void MmdlResource::StoreCpuData(Model::ModelData ModelData, XSkeleton::SkeletalData Skeleton,
	float LocalHeight, std::vector<RuntimeFormat::SkinSubmeshRole> SubmeshRoles,
	float FrontCompositeOpacity, float FrontCompositeMaxDistance)
{
	std::lock_guard<std::mutex> lock{ m_CpuMutex };
	if (m_IsCpuReady.load(std::memory_order_acquire)) { return; }
	if (ModelData.Vertices.empty())
	{
		throw std::invalid_argument("空の頂点データは公開できない: " + m_FilePath.string());
	}
	MmdlResource pending{ m_FilePath };
	pending.m_ModelData = std::move(ModelData);
	pending.m_Skeleton = std::move(Skeleton);
	pending.m_LocalHeight = LocalHeight;
	pending.m_SkinSubmeshRoles = std::move(SubmeshRoles);
	pending.m_FrontCompositeOpacity = FrontCompositeOpacity;
	pending.m_FrontCompositeMaxDistance = FrontCompositeMaxDistance;
	pending.PrepareMotionDatabase();
	pending.PrepareStopSoleSelection();
	PublishCpuData(pending);
}

// 準備済みCPUデータの引き渡し.
void MmdlResource::PublishCpuData(MmdlResource& Source) noexcept
{
	static_assert(std::is_nothrow_move_assignable<Model::ModelData>::value, "ModelDataのmoveは失敗しない想定.");
	static_assert(std::is_nothrow_move_assignable<XSkeleton::SkeletalData>::value, "SkeletalDataのmoveは失敗しない想定.");
	static_assert(std::is_nothrow_move_assignable<std::vector<RuntimeFormat::SkinSubmeshRole>>::value, "役割配列のmoveは失敗しない想定.");
	static_assert(std::is_nothrow_move_assignable<std::string>::value, "エラー文のmoveは失敗しない想定.");
	static_assert(std::is_nothrow_move_assignable<std::shared_ptr<const MotionDatabase>>::value, "DB共有所有権のmoveは失敗しない想定.");
	static_assert(std::is_nothrow_move_assignable<std::vector<int>>::value, "靴底頂点のmoveは失敗しない想定.");
	m_ModelData = std::move(Source.m_ModelData);
	m_Skeleton = std::move(Source.m_Skeleton);
	m_LocalHeight = Source.m_LocalHeight;
	m_SkinSubmeshRoles = std::move(Source.m_SkinSubmeshRoles);
	m_FrontCompositeOpacity = Source.m_FrontCompositeOpacity;
	m_FrontCompositeMaxDistance = Source.m_FrontCompositeMaxDistance;
	m_spMotionDatabase = std::move(Source.m_spMotionDatabase);
	m_MotionDatabaseError = std::move(Source.m_MotionDatabaseError);
	m_StopSoleVertices[0] = std::move(Source.m_StopSoleVertices[0]);
	m_StopSoleVertices[1] = std::move(Source.m_StopSoleVertices[1]);
	m_StopSoleAnkle[0] = Source.m_StopSoleAnkle[0];
	m_StopSoleAnkle[1] = Source.m_StopSoleAnkle[1];
	m_StopSoleToe[0] = Source.m_StopSoleToe[0];
	m_StopSoleToe[1] = Source.m_StopSoleToe[1];
	m_StopSoleValid = Source.m_StopSoleValid;
	m_IsCpuReady.store(true, std::memory_order_release);
}

// GPUリソースの共有.
void MmdlResource::StoreGpuResources(MyComPtr<ID3D12Resource> VertexBuffer, MyComPtr<ID3D12Resource> IndexBuffer,
	MyComPtr<ID3D12Resource> MaterialBuffer, std::vector<MyComPtr<ID3D12Resource>> BaseTextureResources,
	std::vector<MyComPtr<ID3D12Resource>> ToonTextureResources,
	std::vector<MyComPtr<ID3D12Resource>> SphereTextureResources)
{
	if (m_pVertexBuffer || m_pIndexBuffer || m_pMaterialBuffer) { return; }
	m_pVertexBuffer = std::move(VertexBuffer);
	m_pIndexBuffer = std::move(IndexBuffer);
	m_pMaterialBuffer = std::move(MaterialBuffer);
	m_pBaseTextureResources = std::move(BaseTextureResources);
	m_pToonTextureResources = std::move(ToonTextureResources);
	m_pSphereTextureResources = std::move(SphereTextureResources);
	// 先読み画像は使い終えたので解放する.
	m_PreparedTextures.clear();
}

// モデルファイルの読み込み.
void MmdlResource::LoadFromFiles()
{
	std::lock_guard<std::mutex> lock{ m_CpuMutex };
	if (m_IsCpuReady.load(std::memory_order_acquire)) { return; }
	MmdlResource pending{ m_FilePath };
	pending.LoadCpuDataFromFiles();
	pending.PrepareStopSoleSelection();
	PublishCpuData(pending);
}

// CPUデータの読み込み.
void MmdlResource::LoadCpuDataFromFiles()
{
	RuntimeFormat::MsknData mskn{};
	if (!RuntimeFormatIO::ReadMskn(m_FilePath, mskn))
	{
		throw std::runtime_error("MSKNの読み込みに失敗しました: " + m_FilePath.string());
	}
	if (mskn.Vertices.empty() || mskn.Indices.empty() || mskn.Bones.empty() || mskn.Submeshes.empty())
	{
		throw std::runtime_error("MSKNのメッシュ構成が空です: " + m_FilePath.string());
	}
	for (std::size_t bone_index = 0; bone_index < mskn.Bones.size(); ++bone_index)
	{
		const std::int32_t parent_index = mskn.Bones[bone_index].ParentIndex;
		if (parent_index != -1 && (parent_index < 0 || static_cast<std::size_t>(parent_index) >= bone_index))
		{
			throw std::runtime_error("MSKNのボーン親順序が不正です: " + m_FilePath.string());
		}
	}
	float min_y = mskn.Vertices.front().Position.y;
	float max_y = min_y;
	for (const RuntimeFormat::SkinVertex& vertex : mskn.Vertices)
	{
		min_y = std::min(min_y, vertex.Position.y);
		max_y = std::max(max_y, vertex.Position.y);
	}
	m_LocalHeight = max_y - min_y;
	for (const std::uint32_t index : mskn.Indices)
	{
		if (index >= mskn.Vertices.size())
		{
			throw std::runtime_error("MSKNが範囲外の頂点インデックスを含みます: " + m_FilePath.string());
		}
	}
	for (const RuntimeFormat::SkinVertex& vertex : mskn.Vertices)
	{
		for (std::size_t influence = 0; influence < 4; ++influence)
		{
			if (static_cast<std::size_t>(vertex.BoneIndices[influence]) >= mskn.SkinSlots.size())
			{
				throw std::runtime_error("MSKNが範囲外のSkinSlotを参照しています: " + m_FilePath.string());
			}
		}
	}
	m_ModelData.Vertices.resize(mskn.Vertices.size());
	for (std::size_t i = 0; i < mskn.Vertices.size(); ++i)
	{
		const RuntimeFormat::SkinVertex& source = mskn.Vertices[i];
		Model::Vertex& destination = m_ModelData.Vertices[i];
		destination.Position = source.Position;
		destination.Normal = source.Normal;
		destination.UV = source.UV;
		for (std::size_t influence = 0; influence < 4; ++influence)
		{
			destination.BoneIndices[influence] = source.BoneIndices[influence];
			destination.BoneWeights[influence] = source.BoneWeights[influence];
		}
	}
	m_ModelData.Indices.assign(mskn.Indices.begin(), mskn.Indices.end());

	for (const RuntimeFormat::SkinBone& source : mskn.Bones)
	{
		Model::Bone bone{};
		bone.Name = source.Name;
		bone.ParentBoneIndex = source.ParentIndex < 0 ? Model::Bone::NoParentIndex : static_cast<std::uint32_t>(source.ParentIndex);
		bone.Position = source.BindPosition;
		m_ModelData.Bones.push_back(std::move(bone));
		XSkeleton::Bone skeleton_bone{};
		skeleton_bone.Name = source.Name;
		skeleton_bone.ParentIndex = source.ParentIndex;
		DirectX::XMStoreFloat4x4(&skeleton_bone.LocalBindMatrix,
			DirectX::XMMatrixAffineTransformation(DirectX::XMLoadFloat3(&source.BindScale), DirectX::XMVectorZero(),
				DirectX::XMLoadFloat4(&source.BindRotation), DirectX::XMLoadFloat3(&source.BindPosition)));
		m_Skeleton.Bones.push_back(std::move(skeleton_bone));
	}
	for (const RuntimeFormat::SkinSlot& source : mskn.SkinSlots)
	{
		XSkeleton::SkinSlot slot{};
		slot.BoneIndex = source.BoneIndex;
		slot.OffsetMatrix = source.OffsetMatrix;
		m_Skeleton.SkinSlots.push_back(std::move(slot));
	}

	const std::filesystem::path material_directory = m_FilePath.parent_path().parent_path() / "mmat";
	m_FrontCompositeOpacity = mskn.FrontCompositeOpacity;
	m_FrontCompositeMaxDistance = mskn.FrontCompositeMaxDistance;
	for (const RuntimeFormat::SkinSubmesh& source : mskn.Submeshes)
	{
		m_SkinSubmeshRoles.push_back(source.Role);
		const std::filesystem::path material_path = material_directory / source.MaterialPath;
		RuntimeFormat::MmatData runtime_material{};
		if (!RuntimeFormatIO::ReadMmat(material_path, runtime_material))
		{
			throw std::runtime_error("MMATの読み込みに失敗しました: " + material_path.string());
		}
		Model::Material material{};
		material.Diffuse = runtime_material.Diffuse;
		material.Specular = runtime_material.Specular;
		material.SpecularPower = runtime_material.SpecularPower;
		material.Ambient = runtime_material.Ambient;
		material.NumFaceCount = source.IndexCount;
		material.Textures.BaseTexture = runtime_material.BaseColorTexturePath;
		material.Textures.ToonTexture = runtime_material.ToonTexturePath;
		material.Textures.UseToonMap = false;
		material.Textures.SphereTexture = runtime_material.SphereTexturePath;
		material.Textures.UseSphereMap = runtime_material.UseSphereMap;
		m_ModelData.Materials.push_back(std::move(material));
	}

	const std::filesystem::path clip_directory = m_FilePath.parent_path().parent_path() / "mstc";
	if (std::filesystem::exists(clip_directory))
	{
		const std::string model_prefix = m_FilePath.stem().string() + "__";
		for (const std::filesystem::directory_entry& entry : std::filesystem::directory_iterator(clip_directory))
		{
			const std::string file_stem = entry.path().stem().string();
			if (!entry.is_regular_file() || entry.path().extension() != ".mclp" || file_stem.rfind(model_prefix, 0) != 0) { continue; }
			RuntimeFormat::MclpData runtime_clip{};
			if (!RuntimeFormatIO::ReadMclp(entry.path(), runtime_clip))
			{
				throw std::runtime_error("MCLPの読み込みに失敗しました: " + entry.path().string());
			}
			XSkeleton::AnimationClip clip{};
			if (TryConvertAnimationClip(runtime_clip, mskn.Bones.size(), clip)) {
				m_Skeleton.Clips.push_back(std::move(clip));
			}
		}
	}
	// クリップが無いモデルはバインドポーズで描画する(VMDなしPMXを許可する).
	m_Skeleton.TicksPerSecond = MCLP_TICKS_PER_SECOND;
	PrepareMotionDatabase();
}

namespace {

	// S_FALSEでも、この呼び出し分のCoUninitializeが必要.
	class ScopedComApartment final
	{
	public:
		ScopedComApartment() noexcept
			: m_Result{ ::CoInitializeEx(nullptr, COINIT_MULTITHREADED) }
			, m_IsInitialized{ m_Result == S_OK || m_Result == S_FALSE }
		{
		}

		~ScopedComApartment() noexcept
		{
			if (m_IsInitialized) { ::CoUninitialize(); }
		}

		ScopedComApartment(const ScopedComApartment&) = delete;
		ScopedComApartment& operator=(const ScopedComApartment&) = delete;

		bool IsReady() const noexcept { return m_IsInitialized; }

	private:
		HRESULT m_Result;
		bool    m_IsInitialized;
	};

	// 明示0で従来のActor側選別へ戻す.
	bool IsStopSoleCpuPrepareEnabled()
	{
		static const bool s_Enabled = []() -> bool {
			char value[2]{};
			const DWORD length = GetEnvironmentVariableA("SENZAN_SOLE_CPU_PREPARE_COMPARE", value, sizeof(value));
			if (length == 0) { return true; }
			if (length == 1 && value[0] == '1') { return true; }
			if (length == 1 && value[0] == '0') { return false; }
			OutputDebugStringA("SENZAN_SOLE_CPU_PREPARE_COMPARE is invalid; using 0.\n");
			return false;
		}();
		return s_Enabled;
	}

	std::string GetLowerExtension(const std::string& Path)
	{
		const std::size_t dot = Path.find_last_of('.');
		if (dot == std::string::npos) { return std::string(); }
		std::string extension = Path.substr(dot + 1);
		for (char& character : extension)
		{
			if (character >= 'A' && character <= 'Z') { character = static_cast<char>(character - 'A' + 'a'); }
		}
		return extension;
	}

	bool IsWicExtension(const std::string& Extension)
	{
		return Extension == "bmp" || Extension == "png" || Extension == "jpg" ||
			Extension == "sph" || Extension == "spa";
	}

} // namespace

// テクスチャの先読み.
void MmdlResource::PrepareTextures()
{
	ScopedComApartment apartment;
	// 先読みできなくても、メイン側の通常ロードは残す.
	if (!apartment.IsReady()) { return; }

	std::vector<std::string> attempted{};
	const auto prepare = [this, &attempted](const std::filesystem::path& TexturePath)
	{
		try
		{
			// 失敗した画像も、この先読み中は同じパスを試さない.
			const std::string key = TexturePath.string();
			if (key.empty() || std::find(attempted.begin(), attempted.end(), key) != attempted.end()) { return; }
			attempted.push_back(key);

			const std::string extension = GetLowerExtension(key);
			const bool is_wic = IsWicExtension(extension);
			if (!is_wic && extension != "tga" && extension != "dds") { return; }

			const std::wstring w_path = TexturePath.wstring();
			DirectX::TexMetadata metadata{};
			DirectX::ScratchImage image{};
			HRESULT result = E_FAIL;
			if (is_wic)
			{
				result = DirectX::LoadFromWICFile(w_path.c_str(), DirectX::WIC_FLAGS_NONE, &metadata, image);
			}
			else if (extension == "tga")
			{
				result = DirectX::LoadFromTGAFile(w_path.c_str(), &metadata, image);
			}
			else
			{
				result = DirectX::LoadFromDDSFile(w_path.c_str(), DirectX::DDS_FLAGS_NONE, &metadata, image);
			}
			if (FAILED(result)) { return; }
			if (image.GetImage(0, 0, 0) == nullptr) { return; }
			m_PreparedTextures.emplace(key, std::make_shared<CpuTextureData>(metadata, std::move(image)));
		}
		catch (...)
		{
			// 先読み失敗は通常ロードへ回す.
		}
	};

	for (const Model::Material& material : m_ModelData.Materials)
	{
		prepare(material.Textures.BaseTexture);
		prepare(material.Textures.ToonTexture);
		prepare(material.Textures.SphereTexture);
	}
}

// 先読みしたテクスチャの検索.
const CpuTextureData* MmdlResource::FindPreparedTexture(const std::string& Path) const noexcept
{
	const auto found = m_PreparedTextures.find(Path);
	return found != m_PreparedTextures.end() ? found->second.get() : nullptr;
}

// モーションデータベースの準備.
void MmdlResource::PrepareMotionDatabase()
{
	m_spMotionDatabase.reset();
	m_MotionDatabaseError.clear();
	if (m_Skeleton.FindBoneIndex("player_Wast") < 0 ||
		m_Skeleton.FindBoneIndex("player_Foot_L") < 0 ||
		m_Skeleton.FindBoneIndex("player_Foot_R") < 0) { return; }
	try
	{
		std::shared_ptr<MotionDatabase> database = std::make_shared<MotionDatabase>();
		database->Load("Data/Json/Debug/PlayerMotionDatabase.json");
		m_spMotionDatabase = database;
	}
	catch (const std::exception& error)
	{
		m_MotionDatabaseError = error.what();
	}
}

// 準備済みの靴底頂点を検索.
const std::vector<int>* MmdlResource::FindPreparedStopSoleVertices(int Side, int Ankle, int Toe) const noexcept
{
	// 公開前の配列は読まない.
	if (!HasCpuData()) { return nullptr; }
	if (Side < 0 || Side > 1) { return nullptr; }
	if (!m_StopSoleValid) { return nullptr; }
	if (m_StopSoleAnkle[Side] != Ankle || m_StopSoleToe[Side] != Toe) { return nullptr; }
	return &m_StopSoleVertices[Side];
}

// 靴底頂点の選択.
void MmdlResource::PrepareStopSoleSelection() noexcept
{
	if (!IsStopSoleCpuPrepareEnabled()) { return; }
	m_StopSoleVertices[0].clear();
	m_StopSoleVertices[1].clear();
	m_StopSoleValid = false;
	const size_t bone_count = m_Skeleton.Bones.size();
	const size_t slot_count = m_Skeleton.SkinSlots.size();
	if (bone_count == 0 || slot_count == 0) { return; }
	for (size_t i = 0; i < bone_count; ++i)
	{
		const int32_t parent = m_Skeleton.Bones[i].ParentIndex;
		if (parent < -1 || (parent >= 0 && static_cast<size_t>(parent) >= i)) { return; }
	}
	// noexcept区間なので、骨名検索で一時stringを確保しない.
	const auto find_bone = [this](const char* Name) noexcept -> int32_t {
		for (size_t i = 0; i < m_Skeleton.Bones.size(); ++i)
		{
			if (m_Skeleton.Bones[i].Name == Name) { return static_cast<int32_t>(i); }
		}
		return -1;
	};
	const int32_t upper[2] = {find_bone("player_UpperLeg_L"), find_bone("player_UpperLeg_R")};
	const int32_t lower[2] = {find_bone("player_Foreleg_L"), find_bone("player_Foreleg_R")};
	const int32_t ankle[2] = {find_bone("player_Foot_L"), find_bone("player_Foot_R")};
	const int32_t toe[2] = {find_bone("player_Toe_L"), find_bone("player_Toe_R")};
	for (int side = 0; side < 2; ++side)
	{
		if (upper[side] < 0 || lower[side] < 0 || ankle[side] < 0 || toe[side] < 0) { return; }
		if (static_cast<size_t>(upper[side]) >= bone_count || static_cast<size_t>(lower[side]) >= bone_count ||
			static_cast<size_t>(ankle[side]) >= bone_count || static_cast<size_t>(toe[side]) >= bone_count) { return; }
		if (m_Skeleton.Bones[static_cast<size_t>(lower[side])].ParentIndex != upper[side] ||
			m_Skeleton.Bones[static_cast<size_t>(ankle[side])].ParentIndex != lower[side] ||
			m_Skeleton.Bones[static_cast<size_t>(toe[side])].ParentIndex != ankle[side]) { return; }
	}
	const auto discard = [this]() noexcept {
		m_StopSoleVertices[0].clear();
		m_StopSoleVertices[1].clear();
		m_StopSoleValid = false;
		OutputDebugStringA("Stop sole CPU preparation failed; legacy selection stays.\n");
	};
	try
	{
		std::vector<int> vertices[2];
		if (!StopSoleSelection::Build(m_ModelData, m_Skeleton,
			ankle[0], toe[0], ankle[1], toe[1], vertices)) { return; }
		m_StopSoleVertices[0] = std::move(vertices[0]);
		m_StopSoleVertices[1] = std::move(vertices[1]);
		m_StopSoleAnkle[0] = ankle[0];
		m_StopSoleAnkle[1] = ankle[1];
		m_StopSoleToe[0] = toe[0];
		m_StopSoleToe[1] = toe[1];
		m_StopSoleValid = true;
	}
	catch (const std::bad_alloc&) { discard(); }
	catch (const std::length_error&) { discard(); }
}
