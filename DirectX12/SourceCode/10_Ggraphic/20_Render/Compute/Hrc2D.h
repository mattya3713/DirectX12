#pragma once

#include <vector>
#include <d3d12.h>

#include "99_Utility/ComPtr/ComPtr.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/12/20.
* @brief     : 発光と遮蔽の2DテクスチャからHRCで照明を算出する.
**********************************************************************************/
class Hrc2D final
{
public:
	struct InputViews
	{
		UINT Size;                              // 正方形の一辺. 16～256の2の累乗.
		D3D12_CPU_DESCRIPTOR_HANDLE Emission;   // 同寸・1 mipのTexture2D SRV. 線形RGBの単位長あたりの発光.
		D3D12_CPU_DESCRIPTOR_HANDLE Occlusion;  // 同寸・1 mipのTexture2D SRV. R=0で透明、R=1で不透明.
	};

public:
	Hrc2D();
	Hrc2D(const Hrc2D&) = delete;
	Hrc2D& operator=(const Hrc2D&) = delete;

	/**********************************************************
	* @brief     : CPU用ヒープから入力SRVを複製し、描画資源を生成する.
	* @param[in] : Device デバイス.
	* @param[in] : Inputs 入力ビュー. 入力テクスチャは呼出側が保持する.
	**********************************************************/
	void Initialize(ID3D12Device& Device, const InputViews& Inputs);

	// 両入力をNON_PIXEL_SHADER_RESOURCEにして、同じキュー上で記録する. ヒープと計算ルートを切り替える.
	// 結果を利用後はNON_PIXEL_SHADER_RESOURCEへ戻す. 破棄・再初期化はキュー完了後に行う.
	void Record(ID3D12GraphicsCommandList& Commands) const;

	// 線形RGBの照明テクスチャ(R16G16B16A16_FLOAT). 非所有.
	ID3D12Resource* GetLightingTexture() const noexcept { return m_Lighting.Texture.Get(); }

private:
	struct Surface
	{
		MyComPtr<ID3D12Resource> Texture; // SRVとUAVを連続したヒープ位置に持つ.
		UINT ViewIndex;
	};

	/**********************************************************
	* @brief     : 作業テクスチャのSRV/UAVを作成する.
	* @param[in] : Device   デバイス.
	* @param[in] : Width    テクスチャ幅.
	* @param[in] : Height   テクスチャ高.
	* @param[in] : Index    SRVの位置.
	* @return    : Surface  作成したテクスチャとビュー位置.
	**********************************************************/
	Surface CreateSurface(ID3D12Device& Device, UINT Width, UINT Height, UINT Index) const;

	// シェーダー可視ヒープから指定スロットを取得.
	D3D12_GPU_DESCRIPTOR_HANDLE GpuView(UINT Index) const noexcept;

	/**********************************************************
	* @brief     : 出力をUAVへ遷移し、計算後にSRVへ戻す.
	* @param[in] : Commands コマンドリスト.
	* @param[in] : Pipeline 実行するPSO.
	* @param[in] : Target   出力テクスチャ.
	* @param[in] : Span     沿線方向の間隔(画素).
	**********************************************************/
	void Dispatch(ID3D12GraphicsCommandList& Commands, ID3D12PipelineState& Pipeline,
		const Surface& Target, UINT Span) const;

private:
	MyComPtr<ID3D12DescriptorHeap> m_cpViews;       // 変更しないSRV/UAVヒープ.
	MyComPtr<ID3D12RootSignature> m_cpRoot;          // 各段共通の計算ルート.
	MyComPtr<ID3D12PipelineState> m_cpSeed;         // 最短区間.
	MyComPtr<ID3D12PipelineState> m_cpMergeUp;      // 区間の結合.
	MyComPtr<ID3D12PipelineState> m_cpTop;          // 外界の境界条件.
	MyComPtr<ID3D12PipelineState> m_cpMergeDown;    // 角度付き照明の復元.
	MyComPtr<ID3D12PipelineState> m_cpResolve;      // 全方向の積分.
	std::vector<Surface> m_Intervals;              // 区間L・Tの階層.
	Surface m_Fluence[2];                          // 角度付き照明を交互に読み書きする.
	Surface m_Lighting;                            // 最終出力.
	UINT m_Size;                                   // 一辺の画素数.
	UINT m_ViewStride;                             // ディスクリプタのバイト間隔.
};
