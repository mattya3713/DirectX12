#include "AstralStageRenderer.h"

#include <d3dcompiler.h>
#include "d3dx12.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"

// 初期化.
AstralStageRenderer::AstralStageRenderer(DirectX12& Dx12)
	: m_Dx12          { Dx12 }
	, m_pRootSignature {}
	, m_pPipelineState {}
{
	static_assert(sizeof(AstralStageParameters) == sizeof(float) * 12);
	MyComPtr<ID3DBlob> vs;
	MyComPtr<ID3DBlob> ps;
#if _DEBUG
	MyComPtr<ID3DBlob> errors;
	HRESULT result = D3DCompileFromFile(L"Data\\Shader\\Stage\\Astral.hlsl", nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
		"VS", "vs_5_0", D3DCOMPILE_DEBUG, 0, vs.ReleaseAndGetAddressOf(), errors.ReleaseAndGetAddressOf());
	MyAssert::ErrorBlob(result, errors.Detach());
	result = D3DCompileFromFile(L"Data\\Shader\\Stage\\Astral.hlsl", nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
		"PS", "ps_5_0", D3DCOMPILE_DEBUG, 0, ps.ReleaseAndGetAddressOf(), errors.ReleaseAndGetAddressOf());
	MyAssert::ErrorBlob(result, errors.Detach());
#else
	MyAssert::IsFailed(_T("Astral VS"), D3DReadFileToBlob, L"Data\\Shader\\Stage\\Astral_VS.cso", vs.ReleaseAndGetAddressOf());
	MyAssert::IsFailed(_T("Astral PS"), D3DReadFileToBlob, L"Data\\Shader\\Stage\\Astral_PS.cso", ps.ReleaseAndGetAddressOf());
#endif
	CD3DX12_ROOT_PARAMETER parameters[2];
	parameters[0].InitAsConstantBufferView(0, 0, D3D12_SHADER_VISIBILITY_PIXEL);
	parameters[1].InitAsConstants(12, 1, 0, D3D12_SHADER_VISIBILITY_PIXEL);
	const CD3DX12_ROOT_SIGNATURE_DESC root_desc{ 2, parameters, 0, nullptr, D3D12_ROOT_SIGNATURE_FLAG_NONE };
	MyComPtr<ID3DBlob> root_blob;
	MyComPtr<ID3DBlob> root_errors;
	MyAssert::IsFailed(_T("Astral root signature"), D3D12SerializeRootSignature,
		&root_desc, D3D_ROOT_SIGNATURE_VERSION_1, root_blob.ReleaseAndGetAddressOf(), root_errors.ReleaseAndGetAddressOf());
	MyAssert::IsFailed(_T("Astral root signature"), &ID3D12Device::CreateRootSignature, m_Dx12.GetDevice(),
		0, root_blob->GetBufferPointer(), root_blob->GetBufferSize(), IID_PPV_ARGS(m_pRootSignature.ReleaseAndGetAddressOf()));
	D3D12_GRAPHICS_PIPELINE_STATE_DESC pipeline{};
	pipeline.pRootSignature = m_pRootSignature.Get();
	pipeline.VS = CD3DX12_SHADER_BYTECODE(vs.Get());
	pipeline.PS = CD3DX12_SHADER_BYTECODE(ps.Get());
	pipeline.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
	pipeline.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	pipeline.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	pipeline.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
	pipeline.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	pipeline.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS_EQUAL;
	pipeline.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;
	pipeline.NumRenderTargets = 1;
	pipeline.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;
	pipeline.DSVFormat = DXGI_FORMAT_D32_FLOAT;
	pipeline.SampleDesc.Count = 1;
	MyAssert::IsFailed(_T("Astral pipeline"), &ID3D12Device::CreateGraphicsPipelineState, m_Dx12.GetDevice(),
		&pipeline, IID_PPV_ARGS(m_pPipelineState.ReleaseAndGetAddressOf()));
}

// 背景と床を描画する.
void AstralStageRenderer::Draw(const AstralStageParameters& Parameters)
{
	ID3D12Resource* p_scene = m_Dx12.GetSceneConstantBuffer();
	if (!p_scene) { return; }
	auto command = m_Dx12.GetCommandList();
	command->SetPipelineState(m_pPipelineState.Get());
	command->SetGraphicsRootSignature(m_pRootSignature.Get());
	command->SetGraphicsRootConstantBufferView(0, p_scene->GetGPUVirtualAddress());
	command->SetGraphicsRoot32BitConstants(1, 12, &Parameters, 0);
	command->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
	command->DrawInstanced(3, 1, 0, 0);
}
