#pragma once

#if _DEBUG

#include <filesystem>
#include <string>

#include "00_Game/00_Scene/00_Base/SceneBase.h"
#include "10_Ggraphic/20_Render/Compute/Hrc2D.h"

class DirectX12;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/12/20.
* @brief     : 発光と遮蔽を動かして照明への影響を比較するデバッグシーン.
**********************************************************************************/
class HrcDemoScene final : public SceneBase
{
public:
	HrcDemoScene();

	void Initialize() override;
	void Create() override;
	void Update() override;
	void LateUpdate() override;
	void Draw() override;

private:
	// HRCと表示用のGPU資源を準備.
	void CreateGraphics(ID3D12Device& Device);

	// 非表示QAで前フレームの表示を保存し、比較条件を進める.
	void AdvanceProbe(DirectX12& Dx12);

private:
	Hrc2D m_Hrc;                                      // 独立した照明パス.
	MyComPtr<ID3D12DescriptorHeap> m_cpViews;           // デモ入出力の固定ヒープ.
	MyComPtr<ID3D12Resource> m_cpEmission;              // 発光入力.
	MyComPtr<ID3D12Resource> m_cpMask;                  // 遮蔽入力.
	MyComPtr<ID3D12Resource> m_cpDisplay;               // ImGui用の表示色.
	MyComPtr<ID3D12RootSignature> m_cpRoot;             // デモの計算ルート.
	MyComPtr<ID3D12PipelineState> m_cpGenerate;         // 入力生成PSO.
	MyComPtr<ID3D12PipelineState> m_cpToneMap;          // 表示色変換PSO.
	UINT64 m_PreviewImage;                             // ImGuiヒープのGPUハンドル.
	std::string m_Error;                               // 初期化失敗時の内容.
	UINT m_LightCount;                                 // 発光体の数.
	float m_Light[2];                                  // 主光源の位置(UV).
	float m_Wall[2];                                   // 遮蔽物の位置(UV).
	bool m_IsOcclusionEnabled;                         // 遮蔽を照明計算へ反映するか.
	std::filesystem::path m_ProbePath;                 // 非表示試行の出力先. 通常実行は空.
	UINT m_ProbeFrame;                                 // 非表示試行のフレーム数.
};

#endif
