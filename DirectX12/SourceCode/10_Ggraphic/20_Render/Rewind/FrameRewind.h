#pragma once

#include <d3d12.h>
#include <vector>

#include "..\\..\\..\\Data\\Library\\DirectXTex\\Common\\d3dx12.h"

// 前方宣言.
class DirectX12;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 保存フレームを使った敗北時の巻き戻し.
**********************************************************************************/

class FrameRewind final
{
public:
	explicit FrameRewind(DirectX12& Dx12);
	~FrameRewind() = default;

	FrameRewind(const FrameRewind&)            = delete;
	FrameRewind& operator=(const FrameRewind&) = delete;

	// 構築直後に一度だけ呼ぶ.
	void Create();

	// バックバッファSRVを作り直す(スワップチェーン再生成後に呼ぶ).
	void RefreshBackBufferSRVs();

	// 逆再生中の画を履歴へ混ぜない.
	void Capture();

	void ResetHistory() noexcept
	{
		m_WriteIndex = 0;
		m_ValidCount = 0;
		m_PlayIndex = 0;
		m_FramesShown = 0;
		m_State = RewindState::Capture;
		m_Finished = false;
		m_IsCaptureEnabled = true;
	}
	void SetCaptureEnabled(bool Enabled) noexcept { m_IsCaptureEnabled = Enabled; }

	// 巻き戻り逆再生を開始する(保存フレームが無い場合はfalseで何もしない).
	bool StartPlayback();

	// 完了後はIsActive()がfalseになり、通常描画へ戻る.
	void DrawPlaybackFrame();

	// 巻き戻り逆再生中か(呼び出し側は通常のシーン描画を止める).
	bool IsActive() const noexcept { return m_State == RewindState::Playing && !m_Finished; }

private:
	enum class RewindState
	{
		Capture, // 毎フレーム保存中(通常プレイ).
		Playing  // 逆再生中.
	};

	// 指定したリング位置のテクスチャを作る.
	void CreateRingTexture(UINT Index);
	void CreatePipeline();

private:
	// 履歴のVRAM使用量を抑えるため、縮小して保持する.
	static constexpr UINT REWIND_FRAME_COUNT    = 90;  // 保持フレーム数(60FPSで約1.5秒分).
	static constexpr UINT REWIND_WIDTH          = 960;
	static constexpr UINT REWIND_HEIGHT         = 540;
	static constexpr UINT REWIND_PLAYBACK_SPEED = 2;   // 1描画で進める保存フレーム数.

	DirectX12& m_Dx12; // 描画基盤.

	std::vector<MyComPtr<ID3D12Resource>>	m_Ring;				// リングバッファ(縮小コピー先テクスチャ配列).
	MyComPtr<ID3D12DescriptorHeap>			m_pRtvHeap;			// リング用RTVヒープ(REWIND_FRAME_COUNT個).
	MyComPtr<ID3D12DescriptorHeap>			m_pSrvHeap;			// SRVヒープ(先頭2個=バックバッファ, 続くN個=リング).
	UINT	m_SrvDescriptorSize; // SRVの記述子サイズ.
	MyComPtr<ID3D12PipelineState>			m_pPipelineState;
	MyComPtr<ID3D12RootSignature>			m_pRootSignature;

	UINT	m_WriteIndex;	// 次に書き込むリング位置.
	UINT	m_ValidCount;	// 実際に保存済みの枚数(起動直後は未充足).
	UINT	m_PlayIndex;	// 逆再生中の再生位置(リングインデックス).
	UINT	m_FramesShown;	// 再生で消費した保存フレーム数.
	RewindState m_State; // 保存・再生状態.
	bool	m_Finished; // 保存範囲を遡り終えたか.
	bool m_IsCaptureEnabled; // 保存の有効状態.
};
