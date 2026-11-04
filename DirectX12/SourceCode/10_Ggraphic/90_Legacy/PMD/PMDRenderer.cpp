#include "PMDRenderer.h"
#include "..\\..\\..\\Data\\Library\\DirectXTex\\Common\\d3dx12.h"
#include <array>
#include <cassert>
#include <d3dcompiler.h>
#include "10_Device\\DirectX\\DirectX12.h"
#include <string>
#include <algorithm>

constexpr size_t PMDTexWide = 4;

// 初期化.
PMDRenderer::PMDRenderer(DirectX12& dx12)
	: m_pDx12         { dx12 }
	, m_pPipelineState {}
	, m_pRootSignature {}
	, m_pWhiteTex      {}
	, m_pBlackTex      {}
	, m_pGradTex       {}
{
	CreateRootSignature();
	CreateGraphicsPipelineForPMD();

	// PMD用汎用テクスチャの生成.
	m_pWhiteTex = CreateWhiteTexture();
	m_pBlackTex = CreateBlackTexture();
	m_pGradTex  = CreateGrayGradationTexture();
}


PMDRenderer::~PMDRenderer()
{
}


void PMDRenderer::Update() {

}
void PMDRenderer::Draw() {

}

// 代替テクスチャ用のリソースを作成する.
MyComPtr<ID3D12Resource> PMDRenderer::CreateDefaultTexture(size_t Width, size_t Height)
{
	const auto desc = CD3DX12_RESOURCE_DESC::Tex2D(
		DXGI_FORMAT_R8G8B8A8_UNORM, static_cast<UINT>(Width), static_cast<UINT>(Height));
	const auto heap = CD3DX12_HEAP_PROPERTIES(D3D12_CPU_PAGE_PROPERTY_WRITE_BACK, D3D12_MEMORY_POOL_L0);
	MyComPtr<ID3D12Resource> texture{};
	MyAssert::IsFailed(_T("基本テクスチャの作成"), &ID3D12Device::CreateCommittedResource, m_pDx12.GetDevice(),
		&heap, D3D12_HEAP_FLAG_NONE, &desc, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, nullptr,
		IID_PPV_ARGS(texture.ReleaseAndGetAddressOf()));
	return texture;
}

// 白テクスチャを作成する.
MyComPtr<ID3D12Resource> PMDRenderer::CreateWhiteTexture()
{
	auto texture = CreateDefaultTexture(PMDTexWide, PMDTexWide);
	std::array<unsigned char, PMDTexWide * PMDTexWide * 4> data{};
	data.fill(0xff);
	MyAssert::IsFailed(_T("白テクスチャの書き込み"), &ID3D12Resource::WriteToSubresource, texture.Get(),
		0, nullptr, data.data(), static_cast<UINT>(PMDTexWide * 4), static_cast<UINT>(data.size()));
	return texture;
}

// 黒テクスチャを作成する.
MyComPtr<ID3D12Resource> PMDRenderer::CreateBlackTexture()
{
	auto texture = CreateDefaultTexture(PMDTexWide, PMDTexWide);
	std::array<unsigned char, PMDTexWide * PMDTexWide * 4> data{};
	MyAssert::IsFailed(_T("黒テクスチャの書き込み"), &ID3D12Resource::WriteToSubresource, texture.Get(),
		0, nullptr, data.data(), static_cast<UINT>(PMDTexWide * 4), static_cast<UINT>(data.size()));
	return texture;
}

// 白から黒へ変化するトゥーン用テクスチャを作成する.
MyComPtr<ID3D12Resource> PMDRenderer::CreateGrayGradationTexture()
{
	constexpr size_t height = 256;
	auto texture = CreateDefaultTexture(PMDTexWide, height);
	std::array<unsigned char, PMDTexWide * height * 4> data{};
	for (size_t y = 0; y < height; ++y) {
		for (size_t x = 0; x < PMDTexWide; ++x) {
			const size_t offset = (y * PMDTexWide + x) * 4;
			data[offset] = data[offset + 1] = data[offset + 2] = static_cast<unsigned char>(255 - y);
			data[offset + 3] = 0xff;
		}
	}
	MyAssert::IsFailed(_T("グラデーションテクスチャの書き込み"), &ID3D12Resource::WriteToSubresource, texture.Get(),
		0, nullptr, data.data(), static_cast<UINT>(PMDTexWide * 4), static_cast<UINT>(data.size()));
	return texture;
}

//パイプライン初期化
void PMDRenderer::CreateGraphicsPipelineForPMD() {

	MyComPtr<ID3DBlob> VSBlob(nullptr);		// 頂点シェーダーのブロブ.
	MyComPtr<ID3DBlob> PSBlob(nullptr);		// ピクセルシェーダーのブロブ.
	MyComPtr<ID3DBlob> ErrerBlob(nullptr);	// エラーのブロブ.
	HRESULT   result = S_OK;

	// 頂点シェーダーの読み込み.
	CompileShaderFromFile(
		L"Data\\Shader\\Basic\\BasicVertexShader.hlsl",
		"BasicVS", "vs_5_0",
		VSBlob.ReleaseAndGetAddressOf());


	CompileShaderFromFile(
		L"Data\\Shader\\Basic\\BasicPixelShader.hlsl",
		"BasicPS", "ps_5_0",
		PSBlob.ReleaseAndGetAddressOf());

	// Model::Vertex(共通頂点レイアウト)に合わせたInputLayout. PMXと同一.
	D3D12_INPUT_ELEMENT_DESC InputLayout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "NORMAL",   0, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },

		// AdditionalUV (4つ).
		{ "TEXCOORD", 1, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 2, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 3, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "TEXCOORD", 4, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },

		{ "BLENDINDICES", 0, DXGI_FORMAT_R32G32B32A32_UINT,  0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "BLENDWEIGHTS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },

		// SDEF Data.
		{ "TEXCOORD", 5, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, // SDEF_C
		{ "TEXCOORD", 6, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, // SDEF_R0
		{ "TEXCOORD", 7, DXGI_FORMAT_R32G32B32_FLOAT, 0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, // SDEF_R1

		{ "BLENDFACTOR", 0, DXGI_FORMAT_R32_FLOAT,    0, D3D12_APPEND_ALIGNED_ELEMENT, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }, // Edge
	};

	D3D12_GRAPHICS_PIPELINE_STATE_DESC gpipeline = {};
	gpipeline.pRootSignature = m_pRootSignature.Get();
	gpipeline.VS = CD3DX12_SHADER_BYTECODE(VSBlob.Get());
	gpipeline.PS = CD3DX12_SHADER_BYTECODE(PSBlob.Get());

	gpipeline.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;//中身は0xffffffff


	gpipeline.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);

	gpipeline.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	gpipeline.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;//カリングしない

	gpipeline.DepthStencilState.DepthEnable = true;//深度バッファを使うぞ
	gpipeline.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ALL;//全て書き込み
	gpipeline.DepthStencilState.DepthFunc = D3D12_COMPARISON_FUNC_LESS;//小さい方を採用
	gpipeline.DSVFormat = DXGI_FORMAT_D32_FLOAT;
	gpipeline.DepthStencilState.StencilEnable = false;

	gpipeline.InputLayout.pInputElementDescs = InputLayout;//レイアウト先頭アドレス
	gpipeline.InputLayout.NumElements = _countof(InputLayout);//レイアウト配列数

	gpipeline.IBStripCutValue = D3D12_INDEX_BUFFER_STRIP_CUT_VALUE_DISABLED;//ストリップ時のカットなし
	gpipeline.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE;//三角形で構成

	gpipeline.NumRenderTargets = 1;//今は１つのみ
	gpipeline.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM;//0～1に正規化されたRGBA

	gpipeline.SampleDesc.Count = 1;//サンプリングは1ピクセルにつき１
	gpipeline.SampleDesc.Quality = 0;//クオリティは最低

	MyAssert::IsFailed(
		_T("グラフィックパイプラインの作成"),
		&ID3D12Device::CreateGraphicsPipelineState, m_pDx12.GetDevice(),
		&gpipeline,
		IID_PPV_ARGS(m_pPipelineState.ReleaseAndGetAddressOf())
	);

}

// ルートシグネチャ初期化.
void PMDRenderer::CreateRootSignature() {
	// レンジ.
	CD3DX12_DESCRIPTOR_RANGE  descTblRanges[4] = {}; 
	descTblRanges[0].Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 0);	// 定数[b0](ビュープロジェクション用).
	descTblRanges[1].Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 1);	// 定数[b1](ワールド、ボーン用).
	descTblRanges[2].Init(D3D12_DESCRIPTOR_RANGE_TYPE_CBV, 1, 2);	// 定数[b2](マテリアル用).
	descTblRanges[3].Init(D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 4, 0);	// テクスチャ４つ(基本とsphとspaとトゥーン).

	// ルートパラメータ.
	CD3DX12_ROOT_PARAMETER rootParams[3] = {};
	rootParams[0].InitAsDescriptorTable(1, &descTblRanges[0]);	// ビュープロジェクション変換.
	rootParams[1].InitAsDescriptorTable(1, &descTblRanges[1]);	// ワールド・ボーン変換.
	rootParams[2].InitAsDescriptorTable(2, &descTblRanges[2]);	// マテリアル周り.
	
	CD3DX12_STATIC_SAMPLER_DESC samplerDescs[2] = {};
	samplerDescs[0].Init(0);
	samplerDescs[1].Init(1, D3D12_FILTER_ANISOTROPIC, D3D12_TEXTURE_ADDRESS_MODE_CLAMP, D3D12_TEXTURE_ADDRESS_MODE_CLAMP);

	CD3DX12_ROOT_SIGNATURE_DESC rootSignatureDesc = {};
	rootSignatureDesc.Init(3, 
		rootParams, 2, samplerDescs, D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT);

	MyComPtr<ID3DBlob> RootSigBlob(nullptr);
	MyComPtr<ID3DBlob> ErrorBlob(nullptr);

	MyAssert::IsFailed(
		_T("ルートシグネクチャをシリアライズする"),
		&D3D12SerializeRootSignature,
		&rootSignatureDesc,
		D3D_ROOT_SIGNATURE_VERSION_1,
		RootSigBlob.GetAddressOf(),
		ErrorBlob.GetAddressOf()
	);
	
	MyAssert::IsFailed(
		_T("ルートシグネクチャをシリアライズする"),
		&ID3D12Device::CreateRootSignature, m_pDx12.GetDevice(),
		0,
		RootSigBlob->GetBufferPointer(),
		RootSigBlob->GetBufferSize(),
		IID_PPV_ARGS(m_pRootSignature.ReleaseAndGetAddressOf())
	);

}

// シェーダーのコンパイル.
HRESULT PMDRenderer::CompileShaderFromFile(
	const std::wstring& FilePath,
	LPCSTR EntryPoint,
	LPCSTR Target,
	ID3DBlob** ShaderBlob)
{
	MyComPtr<ID3DBlob> error_blob{};
	HRESULT Result = D3DCompileFromFile(
		FilePath.c_str(),
		nullptr, D3D_COMPILE_STANDARD_FILE_INCLUDE,
		EntryPoint, Target,
		D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION, // デバッグオプション.
		0, ShaderBlob, error_blob.ReleaseAndGetAddressOf()
	);

	// コンパイルエラー時にエラーハンドリングを行う.
	MyAssert::ErrorBlob(Result, FAILED(Result) ? error_blob.Detach() : nullptr);

	return Result;
}

// PMD用のパイプラインステートを取得.
ID3D12PipelineState* PMDRenderer::GetPipelineState() const noexcept
{
	return m_pPipelineState.Get();
}

// PMD用のルート署名を取得.
ID3D12RootSignature* PMDRenderer::GetRootSignature() const noexcept
{
	return m_pRootSignature.Get();
}