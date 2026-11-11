#include "PrimitiveMeshRenderer.h"

#include <cassert>
#include <cmath>
#include <d3dcompiler.h>
#include <tchar.h>
#include <stdexcept>

#include "d3dx12.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"

namespace
{
	constexpr UINT kPrimitivePassCount = 2;
	int MeshIndex(ePrimitiveShape Shape) noexcept { return static_cast<int>(Shape); }
	/**********************************************************
	* @brief        : 四角形を2つの三角形として追加する.
	* @param[in,out]: Indices インデックスの追加先.
	* @param[in]    : A       1番目の頂点.
	* @param[in]    : B       2番目の頂点.
	* @param[in]    : C       3番目の頂点.
	* @param[in]    : D       4番目の頂点.
	**********************************************************/
	void AddQuad(std::vector<std::uint16_t>& Indices, std::uint16_t A, std::uint16_t B, std::uint16_t C, std::uint16_t D)
	{
		Indices.insert(Indices.end(), { A, B, C, A, C, D });
	}
}

// 初期化.
PrimitiveMeshRenderer::PrimitiveMeshRenderer(DirectX12& Dx12)
	: m_Dx12                  { Dx12 }
	, m_pRootSignature        {}
	, m_pPipelineState        {}
	, m_Meshes                {}
	, m_Pending               {}
	, m_pConstantBuffer       {}
	, m_pMappedConstantBuffer { nullptr }
	, m_ConstantStride        { 0 }
{
	CreatePipeline();
	CreateMeshes();
	m_ConstantStride = (sizeof(ConstantData) + 255u) & ~255u;
	DXGI_SWAP_CHAIN_DESC1 swap_chain_desc{};
	if (FAILED(m_Dx12.GetSwapChain()->GetDesc1(&swap_chain_desc)) || swap_chain_desc.BufferCount == 0) {
		throw std::runtime_error("Primitive constant buffer: swapchain description unavailable");
	}
	const UINT buffer_size = m_ConstantStride * kMaxInstances * swap_chain_desc.BufferCount * kPrimitivePassCount;
	const D3D12_HEAP_PROPERTIES heap = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);
	const D3D12_RESOURCE_DESC desc = CD3DX12_RESOURCE_DESC::Buffer(buffer_size);
	MyAssert::IsFailed(_T("PrimitiveMeshRendererの定数バッファ作成"), &ID3D12Device::CreateCommittedResource,
		m_Dx12.GetDevice(), &heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
		IID_PPV_ARGS(m_pConstantBuffer.ReleaseAndGetAddressOf()));
	MyAssert::IsFailed(_T("PrimitiveMeshRendererの定数バッファをマップ"), &ID3D12Resource::Map,
		m_pConstantBuffer.Get(), 0, nullptr, reinterpret_cast<void**>(&m_pMappedConstantBuffer));
}

// 解放.
PrimitiveMeshRenderer::~PrimitiveMeshRenderer()
{
	if (m_pMappedConstantBuffer != nullptr && m_pConstantBuffer != nullptr) { m_pConstantBuffer->Unmap(0, nullptr); }
}

// 描画パイプラインを作成する.
void PrimitiveMeshRenderer::CreatePipeline()
{
	MyComPtr<ID3DBlob> vs;
	MyComPtr<ID3DBlob> ps;
#if _DEBUG
	MyComPtr<ID3DBlob> errors;
	HRESULT result = D3DCompileFromFile(L"Data\\Shader\\Primitive\\PrimitiveVertex.hlsl", nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
		"main", "vs_5_0", D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION, 0, vs.ReleaseAndGetAddressOf(), errors.ReleaseAndGetAddressOf());
	MyAssert::ErrorBlob(result, errors.Detach());
	result = D3DCompileFromFile(L"Data\\Shader\\Primitive\\PrimitiveColorPixel.hlsl", nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
		"main", "ps_5_0", D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION, 0, ps.ReleaseAndGetAddressOf(), errors.ReleaseAndGetAddressOf());
	MyAssert::ErrorBlob(result, errors.Detach());
#else
	MyAssert::IsFailed(_T("PrimitiveMeshRendererの頂点シェーダー読み込み"), D3DReadFileToBlob,
		L"Data\\Shader\\Primitive\\PrimitiveVertex.cso", vs.ReleaseAndGetAddressOf());
	MyAssert::IsFailed(_T("PrimitiveMeshRendererのピクセルシェーダー読み込み"), D3DReadFileToBlob,
		L"Data\\Shader\\Primitive\\PrimitiveColorPixel.cso", ps.ReleaseAndGetAddressOf());
#endif
	CD3DX12_ROOT_PARAMETER parameter;
	parameter.InitAsConstantBufferView(0);
	const CD3DX12_ROOT_SIGNATURE_DESC root_desc{ 1, &parameter, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT };
	MyComPtr<ID3DBlob> root_blob;
	MyComPtr<ID3DBlob> root_error;
	MyAssert::IsFailed(_T("PrimitiveMeshRendererのルートシグネチャ作成"), &D3D12SerializeRootSignature,
		&root_desc, D3D_ROOT_SIGNATURE_VERSION_1, root_blob.ReleaseAndGetAddressOf(), root_error.ReleaseAndGetAddressOf());
	MyAssert::IsFailed(_T("PrimitiveMeshRendererのルートシグネチャ作成"), &ID3D12Device::CreateRootSignature,
		m_Dx12.GetDevice(), 0, root_blob->GetBufferPointer(), root_blob->GetBufferSize(), IID_PPV_ARGS(m_pRootSignature.ReleaseAndGetAddressOf()));
	const D3D12_INPUT_ELEMENT_DESC layout[] = { { "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 } };
	D3D12_GRAPHICS_PIPELINE_STATE_DESC pipeline{};
	pipeline.pRootSignature = m_pRootSignature.Get();
	pipeline.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
	pipeline.PS = CD3DX12_SHADER_BYTECODE(ps.Get());
	pipeline.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
	pipeline.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	pipeline.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	// 面の向きに関係なく描画する.
	pipeline.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	pipeline.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	pipeline.InputLayout = { layout, _countof(layout) };
	pipeline.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	pipeline.NumRenderTargets = 1;
	pipeline.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
	pipeline.DSVFormat = DXGI_FORMAT_D32_FLOAT;
	pipeline.SampleDesc.Count = 1;
	MyAssert::IsFailed(_T("PrimitiveMeshRendererのパイプライン作成"), &ID3D12Device::CreateGraphicsPipelineState,
		m_Dx12.GetDevice(), &pipeline, IID_PPV_ARGS(m_pPipelineState.ReleaseAndGetAddressOf()));
}

// バッファを作成し、まとめて転送するための要求を追加する.
void PrimitiveMeshRenderer::CreateMesh(ePrimitiveShape Shape, const std::vector<Vertex>& Vertices, const std::vector<std::uint16_t>& Indices,
	std::vector<DX12BufferUploadRequest>& UploadRequests)
{
	Mesh& mesh = m_Meshes[MeshIndex(Shape)];
	const D3D12_HEAP_PROPERTIES heap = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_DEFAULT);
	const D3D12_RESOURCE_DESC vertex_desc = CD3DX12_RESOURCE_DESC::Buffer(static_cast<UINT64>(Vertices.size() * sizeof(Vertex)));
	MyAssert::IsFailed(_T("プリミティブ頂点バッファ作成"), &ID3D12Device::CreateCommittedResource, m_Dx12.GetDevice(), &heap,
		D3D12_HEAP_FLAG_NONE, &vertex_desc, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(mesh.VertexBuffer.ReleaseAndGetAddressOf()));
	const D3D12_RESOURCE_DESC index_desc = CD3DX12_RESOURCE_DESC::Buffer(static_cast<UINT64>(Indices.size() * sizeof(std::uint16_t)));
	MyAssert::IsFailed(_T("プリミティブインデックスバッファ作成"), &ID3D12Device::CreateCommittedResource, m_Dx12.GetDevice(), &heap,
		D3D12_HEAP_FLAG_NONE, &index_desc, D3D12_RESOURCE_STATE_COMMON, nullptr, IID_PPV_ARGS(mesh.IndexBuffer.ReleaseAndGetAddressOf()));

	UploadRequests.push_back({ mesh.VertexBuffer.Get(), Vertices.data(), Vertices.size() * sizeof(Vertex), D3D12_RESOURCE_STATE_VERTEX_AND_CONSTANT_BUFFER });
	UploadRequests.push_back({ mesh.IndexBuffer.Get(), Indices.data(), Indices.size() * sizeof(std::uint16_t), D3D12_RESOURCE_STATE_INDEX_BUFFER });

	mesh.VertexView = { mesh.VertexBuffer->GetGPUVirtualAddress(), static_cast<UINT>(Vertices.size() * sizeof(Vertex)), sizeof(Vertex) };
	mesh.IndexView = { mesh.IndexBuffer->GetGPUVirtualAddress(), static_cast<UINT>(Indices.size() * sizeof(std::uint16_t)), DXGI_FORMAT_R16_UINT };
	mesh.IndexCount = static_cast<UINT>(Indices.size());
}

// 各形状のメッシュを作成する.
void PrimitiveMeshRenderer::CreateMeshes()
{
	// 転送要求が参照する頂点・インデックスは、転送完了まで保持する.
	const std::vector<Vertex> box_vertices =
		{ {{-.5f,-.5f,-.5f}}, {{-.5f,.5f,-.5f}}, {{.5f,.5f,-.5f}}, {{.5f,-.5f,-.5f}}, {{-.5f,-.5f,.5f}}, {{.5f,-.5f,.5f}}, {{.5f,.5f,.5f}}, {{-.5f,.5f,.5f}} };
	const std::vector<std::uint16_t> box_indices =
		{ 0,1,2,0,2,3, 4,5,6,4,6,7, 0,4,7,0,7,1, 3,2,6,3,6,5, 1,7,6,1,6,2, 0,3,5,0,5,4 };
	const std::vector<Vertex> plane_vertices = { {{-.5f,0,-.5f}}, {{.5f,0,-.5f}}, {{.5f,0,.5f}}, {{-.5f,0,.5f}} };
	const std::vector<std::uint16_t> plane_indices = { 0,1,2,0,2,3 };

	constexpr int SECTORS = 16;
	constexpr int SPHERE_BANDS = 8;

	// 緯度ごとに頂点を並べ、最後の区画を先頭につなぐ.
	std::vector<Vertex> sphere_vertices{};
	std::vector<std::uint16_t> sphere_indices{};
	for (int band = 0; band <= SPHERE_BANDS; ++band) {
		const float latitude = DirectX::XM_PI * static_cast<float>(band) / static_cast<float>(SPHERE_BANDS);
		for (int sector = 0; sector < SECTORS; ++sector) {
			const float angle = DirectX::XM_2PI * static_cast<float>(sector) / static_cast<float>(SECTORS);
			sphere_vertices.push_back({ {
				0.5f * std::sinf(latitude) * std::cosf(angle),
				0.5f * std::cosf(latitude),
				0.5f * std::sinf(latitude) * std::sinf(angle)
			} });
		}
	}
	for (int band = 0; band < SPHERE_BANDS; ++band) {
		for (int sector = 0; sector < SECTORS; ++sector) {
			const int current = band * SECTORS + sector;
			const int next = band * SECTORS + (sector + 1) % SECTORS;
			AddQuad(sphere_indices, static_cast<std::uint16_t>(current), static_cast<std::uint16_t>(current + SECTORS),
				static_cast<std::uint16_t>(next + SECTORS), static_cast<std::uint16_t>(next));
		}
	}

	// 底と天面の円周を並べ、末尾に両面の中心を追加する.
	std::vector<Vertex> cylinder_vertices{};
	std::vector<std::uint16_t> cylinder_indices{};
	for (const float height : { -0.5f, 0.5f }) {
		for (int sector = 0; sector < SECTORS; ++sector) {
			const float angle = DirectX::XM_2PI * static_cast<float>(sector) / static_cast<float>(SECTORS);
			cylinder_vertices.push_back({ { 0.5f * std::cosf(angle), height, 0.5f * std::sinf(angle) } });
		}
	}
	constexpr std::uint16_t BOTTOM_CENTER = SECTORS * 2;
	constexpr std::uint16_t TOP_CENTER = BOTTOM_CENTER + 1;
	cylinder_vertices.push_back({ { 0, -0.5f, 0 } });
	cylinder_vertices.push_back({ { 0,  0.5f, 0 } });

	// 区画ごとに側面と上下の面を追加する.
	for (int sector = 0; sector < SECTORS; ++sector) {
		const auto current = static_cast<std::uint16_t>(sector);
		const auto next = static_cast<std::uint16_t>((sector + 1) % SECTORS);
		const auto top_current = static_cast<std::uint16_t>(SECTORS + current);
		const auto top_next = static_cast<std::uint16_t>(SECTORS + next);
		AddQuad(cylinder_indices, current, top_current, top_next, next);
		cylinder_indices.insert(cylinder_indices.end(), { BOTTOM_CENTER, next, current, TOP_CENTER, top_current, top_next });
	}

	std::vector<DX12BufferUploadRequest> upload_requests;
	CreateMesh(ePrimitiveShape::Box, box_vertices, box_indices, upload_requests);
	CreateMesh(ePrimitiveShape::Plane, plane_vertices, plane_indices, upload_requests);
	CreateMesh(ePrimitiveShape::Sphere, sphere_vertices, sphere_indices, upload_requests);
	CreateMesh(ePrimitiveShape::Cylinder, cylinder_vertices, cylinder_indices, upload_requests);

	// 全形状ぶんの頂点/インデックスバッファを1回のコマンドリスト+1回のフェンス待機でまとめて転送する.
	m_Dx12.UploadBuffersSync(upload_requests);
}

// 描画する形状を登録する.
void PrimitiveMeshRenderer::RegisterPrimitive(ePrimitiveShape Shape, const DirectX::XMMATRIX& World, const DirectX::XMFLOAT4& Color)
{
	if (static_cast<std::size_t>(MeshIndex(Shape)) >= m_Meshes.size()) { return; }
	if (m_Pending.size() >= kMaxInstances) {
		_ASSERT_EXPR(false, _T("PrimitiveMeshRenderer: 同時登録数が上限(kMaxInstances)を超えました。"));
		return;
	}
	m_Pending.push_back({ Shape, World, Color });
}

// 登録した形状を描画する.
void PrimitiveMeshRenderer::Draw(const DirectX::XMMATRIX& ViewProj)
{
	if (m_Pending.empty() || m_pMappedConstantBuffer == nullptr) { return; }

	// GPU実行中の値を上書きしないよう、各インスタンスのスロットへ書き込む.
	const DirectX::XMMATRIX view_proj = ViewProj;
	const D3D12_GPU_VIRTUAL_ADDRESS base_address = m_pConstantBuffer->GetGPUVirtualAddress();
	// フレーム×パスごとに書き込み先を分ける(別フレーム/パスが同じスロットを上書きしないため).
	const UINT bank_offset =
		(m_Dx12.GetFrameIndex() * kPrimitivePassCount + (m_Dx12.IsDrawingEditorPass() ? 1u : 0u)) * kMaxInstances * m_ConstantStride;

	ID3D12GraphicsCommandList* p_command_list = m_Dx12.GetCommandList().Get();
	p_command_list->SetGraphicsRootSignature(m_pRootSignature.Get());
	p_command_list->SetPipelineState(m_pPipelineState.Get());
	// Game View/Scene Viewの描画先サイズを使う.
	m_Dx12.RestoreMainRenderTargets();
	p_command_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	for (size_t i = 0; i < m_Pending.size(); ++i) {
		const Request& request = m_Pending[i];
		ConstantData* p_slot = reinterpret_cast<ConstantData*>(m_pMappedConstantBuffer + bank_offset + i * m_ConstantStride);
		DirectX::XMStoreFloat4x4(&p_slot->WorldViewProj, DirectX::XMMatrixTranspose(request.World * view_proj));
		p_slot->Color = request.Color;

		p_command_list->SetGraphicsRootConstantBufferView(0, base_address + bank_offset + i * m_ConstantStride);
		const Mesh& mesh = m_Meshes[MeshIndex(request.Shape)];
		p_command_list->IASetVertexBuffers(0, 1, &mesh.VertexView);
		p_command_list->IASetIndexBuffer(&mesh.IndexView);
		p_command_list->DrawIndexedInstanced(mesh.IndexCount, 1, 0, 0, 0);
	}
	m_Pending.clear();
}
