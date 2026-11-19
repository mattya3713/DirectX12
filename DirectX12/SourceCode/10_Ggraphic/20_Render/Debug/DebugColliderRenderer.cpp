#include "DebugColliderRenderer.h"

#include <array>
#include <cassert>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <d3dcompiler.h>
#include <tchar.h>

#include "d3dx12.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"

namespace
{
	struct LineVertex
	{
		DirectX::XMFLOAT3 Position;
		DirectX::XMFLOAT3 Color;
	};

	constexpr int RING_SEGMENT_COUNT    = 12; // 赤道リング(始点・終点それぞれ)の分割数.
	constexpr int ARC_SEGMENT_COUNT     = 8;  // 半球キャップ1本分の円弧の分割数.
	constexpr int SILHOUETTE_LINE_COUNT = 4;  // 円柱側面の縦線本数.

	// カプセル1本分の総頂点数(線分リストのため、線分の数だけ2頂点ずつ必要).
	constexpr int CAPSULE_VERTEX_COUNT =
		(RING_SEGMENT_COUNT * 2) * 2 +   // 上下2本のリング.
		(SILHOUETTE_LINE_COUNT * 2) +    // 側面の縦線.
		(ARC_SEGMENT_COUNT * 2) * 8;     // 上下2半球 x 0/90/180/270度4方向の円弧(2本だけだと半球が半分欠ける).

	// 同時登録できるカプセル数の上限(頂点バッファを固定長で確保するため.
	// フレーム途中の再確保はGPU実行中バッファの解放ハザードになるため行わない).
	constexpr int MAX_CAPSULE_COUNT = 256;

	// 同時登録できる線分数の上限(ギズモ3軸 x 軸線+矢印2本=9本程度のため十分な余裕を持たせる).
	constexpr int MAX_LINE_COUNT = 64;

	constexpr UINT COLLIDER_PASS_COUNT = 2;

	constexpr UINT COLLIDER_CONSTANT_STRIDE = (sizeof(DirectX::XMMATRIX) + 255u) & ~255u;

	// カプセル1本あたりの頂点数を超えた分は無視する旨のアサート用メッセージ.
	constexpr TCHAR OVERFLOW_MESSAGE[] = _T("DebugColliderRenderer: 同時登録カプセル数が上限(MAX_CAPSULE_COUNT)を超えました。");

	// 線分の登録数が上限を超えた分は無視する旨のアサート用メッセージ.
	constexpr TCHAR LINE_OVERFLOW_MESSAGE[] = _T("DebugColliderRenderer: 同時登録線分数が上限(MAX_LINE_COUNT)を超えました。");

	/**********************************************************
	* @brief     : XZ平面の円周上の点を求める.
	* @param[in] : Center 円の中心.
	* @param[in] : Radius 円の半径.
	* @param[in] : Angle  角度(ラジアン).
	* @return    : DirectX::XMFLOAT3 円周上の点.
	**********************************************************/
	DirectX::XMFLOAT3 RingPoint(const DirectX::XMFLOAT3& Center, float Radius, float Angle) noexcept
	{
		return DirectX::XMFLOAT3{
			Center.x + Radius * std::cosf(Angle),
			Center.y,
			Center.z + Radius * std::sinf(Angle) };
	}

	/**********************************************************
	* @brief     : 円周を線分として書き込む.
	* @param[out]: pOut   頂点の出力先.
	* @param[in] : Index  書き込み開始位置.
	* @param[in] : Center 円の中心.
	* @param[in] : Radius 円の半径.
	* @param[in] : Color  描画色.
	* @return    : int    書き込み後の位置.
	**********************************************************/
	int AppendRing(LineVertex* pOut, int Index, const DirectX::XMFLOAT3& Center, float Radius, const DirectX::XMFLOAT3& Color) noexcept
	{
		for (int i = 0; i < RING_SEGMENT_COUNT; ++i)
		{
			const float angle_a = DirectX::XM_2PI * static_cast<float>(i) / static_cast<float>(RING_SEGMENT_COUNT);
			const float angle_b = DirectX::XM_2PI * static_cast<float>(i + 1) / static_cast<float>(RING_SEGMENT_COUNT);
			pOut[Index++] = { RingPoint(Center, Radius, angle_a), Color };
			pOut[Index++] = { RingPoint(Center, Radius, angle_b), Color };
		}
		return Index;
	}

	/**********************************************************
	* @brief     : 半球キャップの円弧を1本書き込む.
	* @param[out]: pOut            頂点の出力先.
	* @param[in] : Index           書き込み開始位置.
	* @param[in] : CapCenter       半球の中心.
	* @param[in] : Radius          半径.
	* @param[in] : HorizontalAngle 円弧の水平方向(ラジアン).
	* @param[in] : Upward          上向きの半球ならtrue.
	* @param[in] : Color           描画色.
	* @return    : int             書き込み後の位置.
	**********************************************************/
	int AppendCapArc(LineVertex* pOut, int Index, const DirectX::XMFLOAT3& CapCenter, float Radius,
		float HorizontalAngle, bool Upward, const DirectX::XMFLOAT3& Color) noexcept
	{
		const float dir_y = Upward ? 1.0f : -1.0f;
		const float cos_h = std::cosf(HorizontalAngle);
		const float sin_h = std::sinf(HorizontalAngle);

		for (int i = 0; i < ARC_SEGMENT_COUNT; ++i)
		{
			const float t_a = DirectX::XM_PIDIV2 * static_cast<float>(i) / static_cast<float>(ARC_SEGMENT_COUNT);
			const float t_b = DirectX::XM_PIDIV2 * static_cast<float>(i + 1) / static_cast<float>(ARC_SEGMENT_COUNT);

			const DirectX::XMFLOAT3 point_a{
				CapCenter.x + Radius * std::cosf(t_a) * cos_h,
				CapCenter.y + Radius * std::sinf(t_a) * dir_y,
				CapCenter.z + Radius * std::cosf(t_a) * sin_h };
			const DirectX::XMFLOAT3 point_b{
				CapCenter.x + Radius * std::cosf(t_b) * cos_h,
				CapCenter.y + Radius * std::sinf(t_b) * dir_y,
				CapCenter.z + Radius * std::cosf(t_b) * sin_h };

			pOut[Index++] = { point_a, Color };
			pOut[Index++] = { point_b, Color };
		}
		return Index;
	}

	/**********************************************************
	* @brief     : 上向きのカプセル頂点を作る.
	* @param[out]: pOut     頂点の出力先.
	* @param[in] : SegStart 中心線の始点.
	* @param[in] : SegEnd   中心線の終点.
	* @param[in] : Radius   半径.
	* @param[in] : Color    描画色.
	**********************************************************/
	void BuildVerticalCapsuleVertices(LineVertex* pOut,
		const DirectX::XMFLOAT3& SegStart, const DirectX::XMFLOAT3& SegEnd, float Radius, const DirectX::XMFLOAT3& Color) noexcept
	{
		int index = 0;
		index = AppendRing(pOut, index, SegStart, Radius, Color);
		index = AppendRing(pOut, index, SegEnd, Radius, Color);

		for (int i = 0; i < SILHOUETTE_LINE_COUNT; ++i)
		{
			const float angle = DirectX::XM_2PI * static_cast<float>(i) / static_cast<float>(SILHOUETTE_LINE_COUNT);
			pOut[index++] = { RingPoint(SegStart, Radius, angle), Color };
			pOut[index++] = { RingPoint(SegEnd, Radius, angle), Color };
		}

		index = AppendCapArc(pOut, index, SegStart, Radius, 0.0f, false, Color);
		index = AppendCapArc(pOut, index, SegStart, Radius, DirectX::XM_PIDIV2, false, Color);
		index = AppendCapArc(pOut, index, SegStart, Radius, DirectX::XM_PI, false, Color);
		index = AppendCapArc(pOut, index, SegStart, Radius, DirectX::XM_PI * 1.5f, false, Color);
		index = AppendCapArc(pOut, index, SegEnd, Radius, 0.0f, true, Color);
		index = AppendCapArc(pOut, index, SegEnd, Radius, DirectX::XM_PIDIV2, true, Color);
		index = AppendCapArc(pOut, index, SegEnd, Radius, DirectX::XM_PI, true, Color);
		index = AppendCapArc(pOut, index, SegEnd, Radius, DirectX::XM_PI * 1.5f, true, Color);
	}

	/**********************************************************
	* @brief     : 中心線に沿ったカプセル頂点を作る.
	* @param[out]: pOut     頂点の出力先.
	* @param[in] : SegStart 中心線の始点.
	* @param[in] : SegEnd   中心線の終点.
	* @param[in] : Radius   半径.
	* @param[in] : Color    描画色.
	**********************************************************/
	void BuildCapsuleVertices(LineVertex* pOut,
		const DirectX::XMFLOAT3& SegStart, const DirectX::XMFLOAT3& SegEnd, float Radius, const DirectX::XMFLOAT3& Color) noexcept
	{
		if (SegStart.x == SegEnd.x && SegStart.z == SegEnd.z && SegStart.y <= SegEnd.y) {
			BuildVerticalCapsuleVertices(pOut, SegStart, SegEnd, Radius, Color);
			return;
		}
		const DirectX::XMVECTOR start = DirectX::XMLoadFloat3(&SegStart);
		const DirectX::XMVECTOR direction = DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&SegEnd), start);
		const float length = DirectX::XMVectorGetX(DirectX::XMVector3Length(direction));
		if (!(length > 0.0f) || !std::isfinite(length)) {
			BuildVerticalCapsuleVertices(pOut, SegStart, SegEnd, Radius, Color);
			return;
		}
		const DirectX::XMFLOAT3 vertical_end{ SegStart.x, SegStart.y + length, SegStart.z };
		BuildVerticalCapsuleVertices(pOut, SegStart, vertical_end, Radius, Color);
		const DirectX::XMVECTOR up = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);
		const DirectX::XMVECTOR normalized = DirectX::XMVectorScale(direction, 1.0f / length);
		DirectX::XMVECTOR axis = DirectX::XMVector3Cross(up, normalized);
		const float axis_length = DirectX::XMVectorGetX(DirectX::XMVector3Length(axis));
		const float dot = DirectX::XMVectorGetX(DirectX::XMVector3Dot(up, normalized));
		if (!(axis_length > 0.0f)) { axis = DirectX::XMVectorSet(1.0f, 0.0f, 0.0f, 0.0f); }
		const DirectX::XMMATRIX rotation = DirectX::XMMatrixRotationAxis(axis, std::atan2(axis_length, dot));
		for (int i = 0; i < CAPSULE_VERTEX_COUNT; ++i) {
			const DirectX::XMVECTOR local = DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&pOut[i].Position), start);
			DirectX::XMStoreFloat3(&pOut[i].Position, DirectX::XMVectorAdd(start, DirectX::XMVector3TransformNormal(local, rotation)));
		}
	}
}

// 初期化.
DebugColliderRenderer::DebugColliderRenderer(DirectX12& Dx12)
	: m_Dx12                  { Dx12 }
	, m_pRootSignature        {}
	, m_pPipelineState        {}
	, m_PendingCapsules       {}
	, m_PendingLines          {}
	, m_pVertexBuffer         {}
	, m_VertexBufferView      {}
	, m_pMappedVertexBuffer   { nullptr }
	, m_pConstantBuffer       {}
	, m_pMappedConstantBuffer { nullptr }
{
	CreatePipeline();

	DXGI_SWAP_CHAIN_DESC1 swap_chain_desc{};
	if (FAILED(m_Dx12.GetSwapChain()->GetDesc1(&swap_chain_desc)) || swap_chain_desc.BufferCount == 0) {
		throw std::runtime_error("DebugColliderRenderer: failed to get swap chain buffer count.");
	}
	const UINT bank_count = swap_chain_desc.BufferCount * COLLIDER_PASS_COUNT;

	const D3D12_HEAP_PROPERTIES upload_heap_properties = CD3DX12_HEAP_PROPERTIES(D3D12_HEAP_TYPE_UPLOAD);

	// 全カプセル分を1枚にまとめて積めるよう固定長で確保する(実行中の再確保・解放を避ける).
	// 線分(RegisterLine分)も同じバッファの後半へ積む.
	const UINT vertex_buffer_size = static_cast<UINT>(
		(MAX_CAPSULE_COUNT * CAPSULE_VERTEX_COUNT + MAX_LINE_COUNT * 2) * sizeof(LineVertex));
	const D3D12_RESOURCE_DESC vertex_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(
		static_cast<UINT64>(vertex_buffer_size) * bank_count);
	MyAssert::IsFailed(_T("DebugColliderRendererの頂点バッファ作成"), &ID3D12Device::CreateCommittedResource,
		m_Dx12.GetDevice(), &upload_heap_properties, D3D12_HEAP_FLAG_NONE, &vertex_buffer_desc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr, IID_PPV_ARGS(m_pVertexBuffer.ReleaseAndGetAddressOf()));
	MyAssert::IsFailed(_T("DebugColliderRendererの頂点バッファをマップ"), &ID3D12Resource::Map,
		m_pVertexBuffer.Get(), 0, nullptr, &m_pMappedVertexBuffer);

	m_VertexBufferView.BufferLocation = m_pVertexBuffer->GetGPUVirtualAddress();
	m_VertexBufferView.SizeInBytes    = vertex_buffer_size;
	m_VertexBufferView.StrideInBytes  = sizeof(LineVertex);

	const D3D12_RESOURCE_DESC constant_buffer_desc = CD3DX12_RESOURCE_DESC::Buffer(
		static_cast<UINT64>(COLLIDER_CONSTANT_STRIDE) * bank_count);
	MyAssert::IsFailed(_T("DebugColliderRendererの定数バッファ作成"), &ID3D12Device::CreateCommittedResource,
		m_Dx12.GetDevice(), &upload_heap_properties, D3D12_HEAP_FLAG_NONE, &constant_buffer_desc,
		D3D12_RESOURCE_STATE_GENERIC_READ, nullptr,
		IID_PPV_ARGS(m_pConstantBuffer.ReleaseAndGetAddressOf()));
	MyAssert::IsFailed(_T("DebugColliderRendererの定数バッファをマップ"), &ID3D12Resource::Map,
		m_pConstantBuffer.Get(), 0, nullptr, reinterpret_cast<void**>(&m_pMappedConstantBuffer));
	if (m_pMappedConstantBuffer != nullptr) {
		*m_pMappedConstantBuffer = DirectX::XMMatrixIdentity();
	}
}

// 解放.
DebugColliderRenderer::~DebugColliderRenderer()
{
	if (m_pMappedConstantBuffer != nullptr && m_pConstantBuffer != nullptr) {
		m_pConstantBuffer->Unmap(0, nullptr);
		m_pMappedConstantBuffer = nullptr;
	}
	if (m_pMappedVertexBuffer != nullptr && m_pVertexBuffer != nullptr) {
		m_pVertexBuffer->Unmap(0, nullptr);
		m_pMappedVertexBuffer = nullptr;
	}
}

// 線分描画用のパイプラインを作成.
void DebugColliderRenderer::CreatePipeline()
{
	// 頂点フォーマット(POSITION+COLOR)がDebugGridと同一のため、シェーダーはGridVertex/GridPixelを共用する.
	MyComPtr<ID3DBlob> vertex_shader_blob;
	MyComPtr<ID3DBlob> pixel_shader_blob;
	MyComPtr<ID3DBlob> error_blob;

	HRESULT result = D3DCompileFromFile(L"Data\\Shader\\Debug\\GridVertex.hlsl", nullptr,
		D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", "vs_5_0",
		D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION, 0,
		vertex_shader_blob.ReleaseAndGetAddressOf(), error_blob.ReleaseAndGetAddressOf());
	MyAssert::ErrorBlob(result, error_blob.Detach());

	result = D3DCompileFromFile(L"Data\\Shader\\Debug\\GridPixel.hlsl", nullptr,
		D3D_COMPILE_STANDARD_FILE_INCLUDE, "main", "ps_5_0",
		D3DCOMPILE_DEBUG | D3DCOMPILE_SKIP_OPTIMIZATION, 0,
		pixel_shader_blob.ReleaseAndGetAddressOf(), error_blob.ReleaseAndGetAddressOf());
	MyAssert::ErrorBlob(result, error_blob.Detach());

	CD3DX12_ROOT_PARAMETER root_parameter;
	root_parameter.InitAsConstantBufferView(0);
	const CD3DX12_ROOT_SIGNATURE_DESC root_signature_desc{
		1, &root_parameter, 0, nullptr,
		D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT
	};

	MyComPtr<ID3DBlob> root_signature_blob;
	MyComPtr<ID3DBlob> root_signature_error_blob;
	MyAssert::IsFailed(_T("DebugColliderRendererのルートシグネチャをシリアライズ"), &D3D12SerializeRootSignature,
		&root_signature_desc, D3D_ROOT_SIGNATURE_VERSION_1, root_signature_blob.ReleaseAndGetAddressOf(),
		root_signature_error_blob.ReleaseAndGetAddressOf());
	MyAssert::IsFailed(_T("DebugColliderRendererのルートシグネチャ作成"), &ID3D12Device::CreateRootSignature,
		m_Dx12.GetDevice(), 0, root_signature_blob->GetBufferPointer(), root_signature_blob->GetBufferSize(),
		IID_PPV_ARGS(m_pRootSignature.ReleaseAndGetAddressOf()));

	const D3D12_INPUT_ELEMENT_DESC input_layout[] = {
		{ "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 },
		{ "COLOR", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 12, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0 }
	};
	D3D12_GRAPHICS_PIPELINE_STATE_DESC pipeline_desc{};
	pipeline_desc.pRootSignature = m_pRootSignature.Get();
	pipeline_desc.VS = CD3DX12_SHADER_BYTECODE(vertex_shader_blob.Get());
	pipeline_desc.PS = CD3DX12_SHADER_BYTECODE(pixel_shader_blob.Get());
	pipeline_desc.SampleMask = D3D12_DEFAULT_SAMPLE_MASK;
	pipeline_desc.BlendState = CD3DX12_BLEND_DESC(D3D12_DEFAULT);
	pipeline_desc.RasterizerState = CD3DX12_RASTERIZER_DESC(D3D12_DEFAULT);
	// デプステストを無効化(コライダーはモデル内部にあるため、有効だとメッシュに隠れて大部分が見えなくなる).
	pipeline_desc.DepthStencilState = CD3DX12_DEPTH_STENCIL_DESC(D3D12_DEFAULT);
	pipeline_desc.DepthStencilState.DepthEnable = FALSE;
	pipeline_desc.InputLayout = { input_layout, _countof(input_layout) };
	pipeline_desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
	pipeline_desc.NumRenderTargets = 1;
	pipeline_desc.RTVFormats[0] = DXGI_FORMAT_R8G8B8A8_UNORM; // MmdlRenderer(実際に使われる描画パイプライン)の設定に合わせる(SRGB指定は不一致でクラッシュの原因になった).
	pipeline_desc.DSVFormat = DXGI_FORMAT_D32_FLOAT;
	pipeline_desc.SampleDesc.Count = 1;
	MyAssert::IsFailed(_T("DebugColliderRendererのパイプライン作成"), &ID3D12Device::CreateGraphicsPipelineState,
		m_Dx12.GetDevice(), &pipeline_desc, IID_PPV_ARGS(m_pPipelineState.ReleaseAndGetAddressOf()));
}

// カプセルの描画を登録.
void DebugColliderRenderer::RegisterCapsule(const DirectX::XMFLOAT3& SegStart, const DirectX::XMFLOAT3& SegEnd, float Radius, const DirectX::XMFLOAT3& Color)
{
	if (static_cast<int>(m_PendingCapsules.size()) >= MAX_CAPSULE_COUNT) {
		_ASSERT_EXPR(false, OVERFLOW_MESSAGE); // 登録し忘れや毎フレーム登録漏れクリア等の不具合検知用.
		return;
	}

	m_PendingCapsules.push_back({ SegStart, SegEnd, Radius, Color });
}

// 線分の描画を登録.
void DebugColliderRenderer::RegisterLine(const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End, const DirectX::XMFLOAT3& Color)
{
	if (static_cast<int>(m_PendingLines.size()) >= MAX_LINE_COUNT) {
		_ASSERT_EXPR(false, LINE_OVERFLOW_MESSAGE);
		return;
	}

	m_PendingLines.push_back({ Start, End, Color });
}

// 登録したカプセルと線分を描画.
void DebugColliderRenderer::Draw()
{
	if (m_PendingCapsules.empty() && m_PendingLines.empty()) { return; }

	const DirectX12::SceneData* p_scene = m_Dx12.GetMappedSceneData();
	if (p_scene == nullptr || m_pMappedConstantBuffer == nullptr || m_pMappedVertexBuffer == nullptr) {
		m_PendingCapsules.clear();
		m_PendingLines.clear();
		return;
	}

	// GPUが参照中の領域を別フレームから上書きしない.
	const UINT bank_index = m_Dx12.GetFrameIndex() * COLLIDER_PASS_COUNT + (m_Dx12.IsDrawingEditorPass() ? 1u : 0u);

	// 一時vectorを作らずマップ済みバッファへ直接書く(毎フレームのアロケーション回避).
	// 線分はカプセルの後ろへ続けて積む(同じLINELISTのため分割描画は不要).
	size_t vertex_count = 0;
	LineVertex* p_vertices = reinterpret_cast<LineVertex*>(
		static_cast<unsigned char*>(m_pMappedVertexBuffer) + static_cast<size_t>(bank_index) * m_VertexBufferView.SizeInBytes);
	for (const CapsuleRequest& request : m_PendingCapsules)
	{
		BuildCapsuleVertices(p_vertices + vertex_count, request.SegStart, request.SegEnd, request.Radius, request.Color);
		vertex_count += CAPSULE_VERTEX_COUNT;
	}
	for (const LineRequest& request : m_PendingLines)
	{
		p_vertices[vertex_count++] = { request.Start, request.Color };
		p_vertices[vertex_count++] = { request.End, request.Color };
	}

	DirectX::XMMATRIX* p_constant = reinterpret_cast<DirectX::XMMATRIX*>(
		reinterpret_cast<unsigned char*>(m_pMappedConstantBuffer) + static_cast<size_t>(bank_index) * COLLIDER_CONSTANT_STRIDE);
	// 検証用カメラの上書きも含め、モデルと同じ視点で描く.
	*p_constant = p_scene->view * p_scene->proj;

	D3D12_VERTEX_BUFFER_VIEW vertex_buffer_view = m_VertexBufferView;
	vertex_buffer_view.BufferLocation += static_cast<UINT64>(bank_index) * m_VertexBufferView.SizeInBytes;

	ID3D12GraphicsCommandList* p_command_list = m_Dx12.GetCommandList().Get();
	p_command_list->SetGraphicsRootSignature(m_pRootSignature.Get());
	p_command_list->SetPipelineState(m_pPipelineState.Get());
	p_command_list->IASetVertexBuffers(0, 1, &vertex_buffer_view);
	p_command_list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST);
	p_command_list->SetGraphicsRootConstantBufferView(0,
		m_pConstantBuffer->GetGPUVirtualAddress() + static_cast<UINT64>(bank_index) * COLLIDER_CONSTANT_STRIDE);
	p_command_list->DrawInstanced(static_cast<UINT>(vertex_count), 1, 0, 0);

	m_PendingCapsules.clear();
	m_PendingLines.clear();
}
