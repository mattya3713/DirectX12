#pragma once

#include <array>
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
	struct Vertex { DirectX::XMFLOAT3 Position; };
	struct ConstantData { DirectX::XMFLOAT4X4 WorldViewProj; DirectX::XMFLOAT4 Color; };
	struct Mesh
	{
		MyComPtr<ID3D12Resource> VertexBuffer;
		MyComPtr<ID3D12Resource> IndexBuffer;
		D3D12_VERTEX_BUFFER_VIEW VertexView{};
		D3D12_INDEX_BUFFER_VIEW IndexView{};
		UINT IndexCount = 0;
	};
	struct Request
	{
		ePrimitiveShape Shape;
		DirectX::XMMATRIX World;
		DirectX::XMFLOAT4 Color;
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

	DirectX12& m_Dx12;
	MyComPtr<ID3D12RootSignature> m_pRootSignature;
	MyComPtr<ID3D12PipelineState> m_pPipelineState;
	std::array<Mesh, 4> m_Meshes;
	std::vector<Request> m_Pending;

	// GPU実行中の値を上書きしないよう、定数バッファはインスタンスごとに分ける.
	static constexpr UINT kMaxInstances = 256;
	MyComPtr<ID3D12Resource> m_pConstantBuffer;
	std::uint8_t* m_pMappedConstantBuffer;
	UINT m_ConstantStride; // 1インスタンス分のアラインメント済みバイト数(256の倍数).
};
