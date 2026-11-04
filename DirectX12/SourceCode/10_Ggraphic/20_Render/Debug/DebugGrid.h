#pragma once

#include <d3d12.h>
#include <DirectXMath.h>

#include "99_Utility/ComPtr/ComPtr.h"

class DirectX12;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/14.
* @brief     : DCCツール風の参照用グリッドを描画する_DEBUG専用クラス.
**********************************************************************************/

class DebugGrid final
{
public:
	explicit DebugGrid(DirectX12& Dx12);
	~DebugGrid();

	DebugGrid(const DebugGrid&)            = delete;
	DebugGrid& operator=(const DebugGrid&) = delete;
	DebugGrid(DebugGrid&&)                 = delete;
	DebugGrid& operator=(DebugGrid&&)      = delete;

	// 現在のアクティブカメラのView-Projectionでグリッドを描画する.
	void Draw();

	// Z方向のオフセットの設定.
	void SetOffsetZ(float Offset) noexcept { m_OffsetZ = Offset; }

private:
	// 描画用パイプラインを作る.
	void CreatePipeline();
	// グリッドの頂点を作る.
	void CreateGridVertices();

private:
	DirectX12& m_Dx12; // 描画デバイス.

	MyComPtr<ID3D12RootSignature> m_pRootSignature; // ルートシグネチャ.
	MyComPtr<ID3D12PipelineState> m_pPipelineState; // 描画パイプライン.

	MyComPtr<ID3D12Resource> m_pVertexBuffer; // グリッドの頂点バッファ.
	D3D12_VERTEX_BUFFER_VIEW m_VertexBufferView; // 頂点バッファビュー.
	UINT m_VertexCount; // 頂点数.

	MyComPtr<ID3D12Resource> m_pConstantBuffer; // 変換行列バッファ.
	DirectX::XMMATRIX* m_pMappedConstantBuffer; // マップ中の変換行列.
	float m_OffsetZ; // Z方向のオフセット.
};
