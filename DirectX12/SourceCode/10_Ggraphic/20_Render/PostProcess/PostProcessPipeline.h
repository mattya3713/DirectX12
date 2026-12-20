#pragma once

#include <d3d12.h>
#include <DirectXMath.h>
#include <string>

#include "99_Utility/ComPtr/ComPtr.h"

class DirectX12;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : ポストプロセスパイプライン(Bloom).
*            : オフスクリーンのシーンカラー(BeginDraw(true)で描画される
*            : シーンカラーバッファ)に対し、輝度抽出→ガウシアンブラー→
*            : 合成の3段構成でBloomをかけ、バックバッファへ出力する.
*            : Main::Draw()のシーン描画後にApply()を1度呼ぶだけで動く.
**********************************************************************************/

class PostProcessPipeline final
{
public:
	PostProcessPipeline();
	~PostProcessPipeline() = default;

	PostProcessPipeline(const PostProcessPipeline&)            = delete;
	PostProcessPipeline& operator=(const PostProcessPipeline&) = delete;

	// ルートシグネチャ・PSO・既定テクスチャを作成する(Main::Createから1度呼ぶ).
	bool Create(DirectX12& Dx12);

	void StartJustDodgeCircle() noexcept;
	void StartParryCircle() noexcept;
	void ClearJustDodgeCircle() noexcept;

	// 最終斬撃の白黒演出.
	void StartFinisherImpact(const DirectX::XMFLOAT3& Center) noexcept;
	void ClearFinisherImpact() noexcept;
	void AdvanceFinisherImpact(float UnscaledDeltaTime) noexcept;

	// 描画回数で演出時間が変わらないよう、更新側から進める.
	void Update(float DeltaTime) noexcept;

	// シーン描画完了後に呼ぶ. Bloomを適用してバックバッファへ出力する.
	void Apply();


private:
	// 未使用SRV用の白テクスチャを作成する.
	MyComPtr<ID3D12Resource> CreateWhiteTexture();

	// ルートシグネチャとPSO群を作成する.
	void CreateRootSignatureAndPso();

	/**********************************************************
	* @brief     : 輝度抽出とブラー用の画像を作成する.
	* @param[in] : Width 画像の幅(ピクセル).
	* @param[in] : Height 画像の高さ(ピクセル).
	**********************************************************/
	void CreateIntermediateTargets(UINT Width, UINT Height);

	/**********************************************************
	* @brief     : シェーダーをコンパイルする.
	* @param[in] : FilePath ソースファイルのパス.
	* @param[in] : EntryPoint エントリーポイント.
	* @param[in] : Target シェーダーモデル.
	* @param[out]: ShaderBlob コンパイル結果.
	* @return    : HRESULT 成功コード. 失敗時は例外.
	**********************************************************/
	HRESULT CompileShaderFromFile(const std::wstring& FilePath, LPCSTR EntryPoint, LPCSTR Target, ID3DBlob** ShaderBlob);
	/**********************************************************
	* @brief     : コンパイル済みシェーダーを読み込む.
	* @param[in] : FilePath ファイルのパス.
	* @param[out]: ShaderBlob 読み込み結果.
	* @return    : HRESULT 成功時はS_OK. 失敗時は例外.
	**********************************************************/
	HRESULT LoadCompiledShader(const std::wstring& FilePath, ID3DBlob** ShaderBlob);

private:
	DirectX12* m_pDx12; // Create()で設定される.

	MyComPtr<ID3D12RootSignature> m_pRootSignature; // ルートシグネチャ.
	MyComPtr<ID3D12PipelineState>  m_pBrightExtractPso; // 輝度抽出パス.
	MyComPtr<ID3D12PipelineState>  m_pBlurPso;          // ガウシアンブラーパス.
	MyComPtr<ID3D12PipelineState>  m_pCompositePso;     // 合成パス.

	MyComPtr<ID3D12Resource> m_pWhiteTex; // 未使用SRV用の白テクスチャ.

	// Bloom中間ターゲット(バックバッファの半分解像度).
	MyComPtr<ID3D12Resource> m_pBrightTexture; // 輝度抽出結果.
	MyComPtr<ID3D12Resource> m_pBlurTempA;     // 水平ブラー出力.
	MyComPtr<ID3D12Resource> m_pBlurTempB;     // 垂直ブラー出力.
	MyComPtr<ID3D12DescriptorHeap> m_pRtvHeap; // 中間ターゲット3枚分のRTV.
	MyComPtr<ID3D12DescriptorHeap> m_pSrvHeap; // フレーム別領域を持つSRVヒープ.

	UINT m_TargetWidth;  // 現在の中間ターゲット幅(バックバッファの1/2).
	UINT m_TargetHeight; // 現在の中間ターゲット高さ.

	float m_Threshold; // 輝度しきい値(仮値. Playtestで調整).
	float m_Intensity; // Bloom強度(仮値).
	float m_CircleExpandDuration;  // 円の拡大時間(秒).
	float m_CircleHoldDuration;    // 円の保持時間(秒).
	float m_CircleRestoreDuration; // 円の復帰時間(秒).
	float m_JustDodgeCircleElapsed; // 負値は停止中.
	float m_FinisherImpactElapsed;       // 最終斬撃の演出時間(秒). 負値は停止中.
	DirectX::XMFLOAT3 m_FinisherImpactCenter; // 斬線の基準となる接触位置(ワールド座標).
};
