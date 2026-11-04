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

	/**********************************************************
	* @brief     : カプセルを登録する.
	* @param[in] : SegStart 中心線の始点(ワールド座標).
	* @param[in] : SegEnd   中心線の終点(ワールド座標).
	* @param[in] : Radius   半径.
	* @param[in] : Color    色(各成分0〜1).
	**********************************************************/
	void RegisterCapsule(const DirectX::XMFLOAT3& SegStart, const DirectX::XMFLOAT3& SegEnd, float Radius, const DirectX::XMFLOAT3& Color);

	/**********************************************************
	* @brief     : 深度テストなしの線分を登録する.
	* @param[in] : Start 始点(ワールド座標).
	* @param[in] : End   終点(ワールド座標).
	* @param[in] : Color 色(各成分0〜1).
	**********************************************************/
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
	D3D12_VERTEX_BUFFER_VIEW m_VertexBufferView;
	void* m_pMappedVertexBuffer;

	MyComPtr<ID3D12Resource> m_pConstantBuffer;
	DirectX::XMMATRIX* m_pMappedConstantBuffer;
};
