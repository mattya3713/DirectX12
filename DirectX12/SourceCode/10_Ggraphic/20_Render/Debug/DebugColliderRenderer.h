#pragma once

#include <d3d12.h>
#include <DirectXMath.h>
#include <vector>

#include "99_Utility/ComPtr/ComPtr.h"

class DirectX12;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/22.
* @brief     : カプセルと線分のデバッグ描画.
**********************************************************************************/

class DebugColliderRenderer final
{
public:
	explicit DebugColliderRenderer(DirectX12& Dx12);
	~DebugColliderRenderer();

	DebugColliderRenderer(const DebugColliderRenderer&)            = delete;
	DebugColliderRenderer& operator=(const DebugColliderRenderer&) = delete;
	DebugColliderRenderer(DebugColliderRenderer&&)                 = delete;
	DebugColliderRenderer& operator=(DebugColliderRenderer&&)      = delete;

	// ワールド座標、Colorは0〜1.
	void RegisterCapsule(const DirectX::XMFLOAT3& SegStart, const DirectX::XMFLOAT3& SegEnd, float Radius, const DirectX::XMFLOAT3& Color);

	// 深度テストなしの線分.
	void RegisterLine(const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End, const DirectX::XMFLOAT3& Color);

	// 描画後は登録キューを空にする.
	void Draw();

private:
	void CreatePipeline();

private:
	struct CapsuleRequest
	{
		DirectX::XMFLOAT3 SegStart;
		DirectX::XMFLOAT3 SegEnd;
		float             Radius;
		DirectX::XMFLOAT3 Color;
	};

	struct LineRequest
	{
		DirectX::XMFLOAT3 Start;
		DirectX::XMFLOAT3 End;
		DirectX::XMFLOAT3 Color;
	};

	DirectX12& m_Dx12;

	MyComPtr<ID3D12RootSignature> m_pRootSignature;
	MyComPtr<ID3D12PipelineState> m_pPipelineState;

	std::vector<CapsuleRequest> m_PendingCapsules; // 今フレームに登録されたカプセル(Draw()で消費してクリア).
	std::vector<LineRequest>    m_PendingLines;    // 今フレームに登録された線分(Draw()で消費してクリア).

	MyComPtr<ID3D12Resource> m_pVertexBuffer;
	D3D12_VERTEX_BUFFER_VIEW m_VertexBufferView{};
	void* m_pMappedVertexBuffer = nullptr;

	MyComPtr<ID3D12Resource> m_pConstantBuffer;
	DirectX::XMMATRIX* m_pMappedConstantBuffer = nullptr;
};
