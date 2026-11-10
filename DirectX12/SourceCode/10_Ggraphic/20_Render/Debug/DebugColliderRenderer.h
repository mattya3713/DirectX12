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
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/22.
	* @brief     : 描画するカプセルの情報.
	**********************************************************************************/
	struct CapsuleRequest final
	{
		DirectX::XMFLOAT3 SegStart; // 中心線の始点.
		DirectX::XMFLOAT3 SegEnd;   // 中心線の終点.
		float             Radius;   // 半径.
		DirectX::XMFLOAT3 Color;    // 描画色.
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/22.
	* @brief     : 描画する線分の情報.
	**********************************************************************************/
	struct LineRequest final
	{
		DirectX::XMFLOAT3 Start; // 始点.
		DirectX::XMFLOAT3 End;   // 終点.
		DirectX::XMFLOAT3 Color; // 描画色.
	};

	DirectX12& m_Dx12; // 描画基盤(非所有).

	MyComPtr<ID3D12RootSignature> m_pRootSignature; // ルートシグネチャ.
	MyComPtr<ID3D12PipelineState> m_pPipelineState; // 線分描画用パイプライン.

	std::vector<CapsuleRequest> m_PendingCapsules; // 今フレームに登録されたカプセル(Draw()で消費してクリア).
	std::vector<LineRequest>    m_PendingLines;    // 今フレームに登録された線分(Draw()で消費してクリア).

	MyComPtr<ID3D12Resource> m_pVertexBuffer; // 頂点バッファ.
	D3D12_VERTEX_BUFFER_VIEW m_VertexBufferView; // 頂点バッファの参照情報.
	void* m_pMappedVertexBuffer; // 頂点バッファの書き込み先.

	MyComPtr<ID3D12Resource> m_pConstantBuffer; // ビュー・射影行列のバッファ.
	DirectX::XMMATRIX* m_pMappedConstantBuffer; // 行列バッファの書き込み先.
};
