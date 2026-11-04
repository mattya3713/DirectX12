#pragma once

#include<d3d12.h>
#include<DirectXMath.h>
#include<vector>
#include<string>
#include<cstdint>
#include <filesystem>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/03.
* @brief     : モデルフォーマットを問わない、ゲームが実際に使うモデルデータ.
**********************************************************************************/

namespace Model {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/03.
	* @brief     : GPUへ転送する共通頂点データ.
	**********************************************************************************/
	struct Vertex
	{
		DirectX::XMFLOAT3 Position {}; // 頂点位置.
		DirectX::XMFLOAT3 Normal {};   // 法線.
		DirectX::XMFLOAT2 UV {};       // テクスチャ座標.

		DirectX::XMFLOAT4 AdditionalUV[4] {}; // 追加UV.

		uint32_t BoneIndices[4] {};			// 影響を受けるボーンのインデックス (最大4).
		float BoneWeights[4] { 1.0f };		// 各ボーンのウェイト (合計で1.0fになるように正規化).

		DirectX::XMFLOAT3 SDEF_C {};  // SDEF中心.
		DirectX::XMFLOAT3 SDEF_R0 {}; // SDEF制御点0.
		DirectX::XMFLOAT3 SDEF_R1 {}; // SDEF制御点1.
		float Edge{};                 // 輪郭の倍率.
	};

	static constexpr size_t GPU_VERTEX_SIZE = sizeof(Vertex);
	static constexpr size_t GPU_INDEX_SIZE  = sizeof(uint32_t);

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/03.
	* @brief     : マテリアルが参照するアプリ相対のテクスチャパス.
	**********************************************************************************/
	struct MaterialTextures
	{
		std::filesystem::path BaseTexture{};
		std::filesystem::path SphereTexture{};	// 乗算スフィアマップ(PMXのSphereMode=1、PMDの.sph).
		std::filesystem::path SphereAddTexture{};	// 加算スフィアマップ(PMDの.spaのみ。PMXでは未使用).
		std::filesystem::path ToonTexture{};
		bool UseSphereMap = false;
		bool UseToonMap = false;
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/03.
	* @brief     : 描画用マテリアルデータ.
	**********************************************************************************/
	struct Material
	{
		std::string        Name{};
		DirectX::XMFLOAT4  Diffuse{};
		DirectX::XMFLOAT3  Specular{};
		float              SpecularPower{};
		DirectX::XMFLOAT3  Ambient{};
		uint32_t           NumFaceCount{};	// このマテリアルが描画するインデックス数.
		MaterialTextures   Textures{};
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/03.
	* @brief     : GPUの定数バッファへ転送するマテリアルデータ.
	**********************************************************************************/
	struct MaterialForHLSL
	{
		DirectX::XMFLOAT4 Diffuse{};
		DirectX::XMFLOAT3 Specular{};
		float             SpecularPower{};
		DirectX::XMFLOAT3 Ambient{};
		float             UseSphereMap{};
		float             UseToonMap{};
	};

	static constexpr size_t GPU_MATERIAL_SIZE = (sizeof(MaterialForHLSL) + 255) & ~255;

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/03.
	* @brief     : ボーン階層データ.
	**********************************************************************************/
	struct Bone
	{
		// 「親なし」を表すセンチネル値。PMXの符号ありIndex(-1=指定なし)を符号拡張した値と一致させる.
		static constexpr uint32_t NoParentIndex = 0xFFFFFFFFU;

		std::string        Name{};
		DirectX::XMFLOAT3  Position{};		// ワールド空間での初期位置.
		uint32_t           ParentBoneIndex{ NoParentIndex };
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/03.
	* @brief     : 描画に使うモデルデータ一式.
	**********************************************************************************/
	struct ModelData
	{
		std::vector<Vertex>   Vertices;
		std::vector<uint32_t> Indices;
		std::vector<Material> Materials;
		std::vector<Bone>     Bones;
	};

} // namespace Model
