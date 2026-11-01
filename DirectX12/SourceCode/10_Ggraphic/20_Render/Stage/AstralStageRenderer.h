#pragma once

#include <d3d12.h>
#include <DirectXMath.h>
#include "99_Utility/ComPtr/ComPtr.h"

class DirectX12;

struct AstralStageParameters
{
	DirectX::XMFLOAT4 Animation;
	DirectX::XMFLOAT4 Player;
	DirectX::XMFLOAT4 Boss;
};

// 異空間の背景と床. 描画ごとの値はRootConstantsへ渡す.
class AstralStageRenderer final
{
public:
	explicit AstralStageRenderer(DirectX12& Dx12);
	~AstralStageRenderer() = default;
	AstralStageRenderer(const AstralStageRenderer&) = delete;
	AstralStageRenderer& operator=(const AstralStageRenderer&) = delete;

	void Draw(const AstralStageParameters& Parameters);

private:
	DirectX12& m_Dx12;
	MyComPtr<ID3D12RootSignature> m_pRootSignature;
	MyComPtr<ID3D12PipelineState> m_pPipelineState;
};
