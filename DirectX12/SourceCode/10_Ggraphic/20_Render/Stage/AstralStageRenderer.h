#pragma once

#include <d3d12.h>
#include <DirectXMath.h>
#include "99_Utility/ComPtr/ComPtr.h"

class DirectX12;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : 異空間ステージの描画パラメータ.
**********************************************************************************/
struct AstralStageParameters
{
	DirectX::XMFLOAT4 Animation; // 経過時間、ボスの損傷率、脈動、明るさ.
	DirectX::XMFLOAT4 Player;    // プレイヤーの位置と半径.
	DirectX::XMFLOAT4 Boss;      // ボスの位置と半径.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : 異空間の背景と床を描画する.
**********************************************************************************/
class AstralStageRenderer final
{
public:
	explicit AstralStageRenderer(DirectX12& Dx12);
	~AstralStageRenderer() = default;
	AstralStageRenderer(const AstralStageRenderer&) = delete;
	AstralStageRenderer& operator=(const AstralStageRenderer&) = delete;

	void Draw(const AstralStageParameters& Parameters);

private:
	DirectX12& m_Dx12; // 描画デバイス.
	MyComPtr<ID3D12RootSignature> m_pRootSignature; // ルートシグネチャ.
	MyComPtr<ID3D12PipelineState> m_pPipelineState; // 描画パイプライン.
};
