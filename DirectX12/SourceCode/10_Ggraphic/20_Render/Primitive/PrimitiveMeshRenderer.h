#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <d3d12.h>
#include <DirectXMath.h>
#include <vector>

#include "00_Game/00_Scene/Level/LevelData.h"
#include "99_Utility/ComPtr/ComPtr.h"

class DirectX12;
struct DX12BufferUploadRequest;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/09/06.
* @brief     : プリミティブ形状を描画する.
**********************************************************************************/
class PrimitiveMeshRenderer final
{
public:
	explicit PrimitiveMeshRenderer(DirectX12& Dx12);
	~PrimitiveMeshRenderer();
	PrimitiveMeshRenderer(const PrimitiveMeshRenderer&) = delete;
	PrimitiveMeshRenderer& operator=(const PrimitiveMeshRenderer&) = delete;

	/**********************************************************
	* @brief     : 描画する形状を登録する.
	* @param[in] : Shape  形状. 範囲外は登録しない.
	* @param[in] : World  ワールド行列.
	* @param[in] : Color  描画色.
	**********************************************************/
	void RegisterPrimitive(ePrimitiveShape Shape, const DirectX::XMMATRIX& World, const DirectX::XMFLOAT4& Color);
	void Draw(const DirectX::XMMATRIX& ViewProj);

private:
	// 形状の頂点.
	struct Vertex { DirectX::XMFLOAT3 Position; };
	// 描画ごとの行列と色.
	struct ConstantData { DirectX::XMFLOAT4X4 WorldViewProj; DirectX::XMFLOAT4 Color; };
	// GPU上の形状データ.
	struct Mesh
	{
		MyComPtr<ID3D12Resource> VertexBuffer; // 頂点バッファ.
		MyComPtr<ID3D12Resource> IndexBuffer;  // インデックスバッファ.
		D3D12_VERTEX_BUFFER_VIEW VertexView{}; // 頂点ビュー.
		D3D12_INDEX_BUFFER_VIEW IndexView{};   // インデックスビュー.
		UINT IndexCount = 0;                   // インデックス数.
	};
	// 描画待ちの形状.
	struct Request
	{
		ePrimitiveShape Shape;      // 形状.
		DirectX::XMMATRIX World;     // ワールド行列.
		DirectX::XMFLOAT4 Color;     // 色.
	};

	void CreatePipeline();
	void CreateMeshes();
	/**********************************************************
	* @brief        : 形状のバッファを作成する.
	* @param[in]    : Shape          形状.
	* @param[in]    : Vertices       頂点.
	* @param[in]    : Indices        インデックス.
	* @param[in,out]: UploadRequests アップロード要求.
	**********************************************************/
	void CreateMesh(ePrimitiveShape Shape, const std::vector<Vertex>& Vertices, const std::vector<std::uint16_t>& Indices,
		std::vector<DX12BufferUploadRequest>& UploadRequests);

	static constexpr UINT MAX_INSTANCES = 256; // 同時描画数の上限.
	static constexpr UINT CONSTANT_ALIGNMENT = D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT;
	static constexpr UINT CONSTANT_STRIDE = (sizeof(ConstantData) + CONSTANT_ALIGNMENT - 1) / CONSTANT_ALIGNMENT * CONSTANT_ALIGNMENT;
	static constexpr UINT CONSTANT_BYTES_PER_PASS = MAX_INSTANCES * CONSTANT_STRIDE;

private:
	DirectX12& m_Dx12; // 描画デバイス(非所有).
	MyComPtr<ID3D12RootSignature> m_pRootSignature; // ルートシグネチャ.
	MyComPtr<ID3D12PipelineState> m_pPipelineState; // 描画パイプライン.
	std::array<Mesh, 4> m_Meshes;                   // 形状ごとのメッシュ.
	static_assert(static_cast<std::size_t>(ePrimitiveShape::_MAX) == std::tuple_size_v<decltype(m_Meshes)>);
	std::vector<Request> m_Pending;                 // 描画待ちの形状.

	// GPU実行中の値を上書きしないよう、定数バッファはインスタンスごとに分ける.
	MyComPtr<ID3D12Resource> m_pConstantBuffer; // 形状ごとの定数バッファ.
	std::uint8_t* m_pMappedConstantBuffer;      // マップ済みアドレス(非所有).
};
