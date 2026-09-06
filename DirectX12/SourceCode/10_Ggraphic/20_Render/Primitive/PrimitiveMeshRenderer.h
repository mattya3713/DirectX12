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

class PrimitiveMeshRenderer final
{
public:
	explicit PrimitiveMeshRenderer(DirectX12& Dx12);
	~PrimitiveMeshRenderer();
	PrimitiveMeshRenderer(const PrimitiveMeshRenderer&) = delete;
	PrimitiveMeshRenderer& operator=(const PrimitiveMeshRenderer&) = delete;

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
	void CreateMesh(ePrimitiveShape Shape, const std::vector<Vertex>& Vertices, const std::vector<std::uint16_t>& Indices,
		std::vector<DX12BufferUploadRequest>& UploadRequests);

	DirectX12& m_Dx12;
	MyComPtr<ID3D12RootSignature> m_pRootSignature;
	MyComPtr<ID3D12PipelineState> m_pPipelineState;
	std::array<Mesh, 4> m_Meshes;
	std::vector<Request> m_Pending;

	// 登録数(最大kMaxInstances)ぶんの定数バッファを256バイト境界で並べて確保する.
	// 1個の定数バッファをDraw()のループ内で使い回すと、コマンドリスト記録はGPU実行より
	// 先に全て終わってしまうため、GPU実行時には最後に書き込んだ内容しか残らず
	// 全インスタンスが最後の1個と同じTransform/Colorで描画される不具合になる
	// (DebugColliderRenderer.cppの同種コメント参照).
	static constexpr UINT kMaxInstances = 256;
	MyComPtr<ID3D12Resource> m_pConstantBuffer;
	std::uint8_t* m_pMappedConstantBuffer = nullptr;
	UINT m_ConstantStride = 0; // 1インスタンス分のアラインメント済みバイト数(256の倍数).
};
