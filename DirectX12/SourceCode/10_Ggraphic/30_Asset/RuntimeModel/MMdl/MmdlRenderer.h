#pragma once

#include<d3d12.h>
#include<vector>

// 前方宣言.
class DirectX12;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2024/11/07.
* @brief     : モデル描画用パイプラインと共通テクスチャ.
**********************************************************************************/
class MmdlRenderer final
{
public:
	explicit MmdlRenderer(DirectX12& dx12);
	~MmdlRenderer();
	MmdlRenderer(const MmdlRenderer&) = delete;
	MmdlRenderer& operator=(const MmdlRenderer&) = delete;
	void BeforDraw();

	// PMD用のパイプラインステートを取得.
	ID3D12PipelineState* GetPipelineState() const noexcept;
	// 半透明マテリアル用のパイプラインステートを取得.
	ID3D12PipelineState* GetTransparentPipelineState() const noexcept;

	// PMD用のルート署名を取得.
	ID3D12RootSignature* GetRootSignature() const noexcept;

	// シャドウ深度パスを開始する(光源視点への描画設定+シャドウマップのクリア).
	void BeginShadowPass();
	// シャドウ深度パスを終了する(シャドウマップをSRV状態へ遷移しメインパスのレンダーターゲットを復帰させる).
	void EndShadowPass();
	// 描画デバイスの設定.
	DirectX12& GetDirectX12() const noexcept { return m_pDx12; }
	bool IsShadowPassActive() const noexcept { return m_IsShadowPass; }
	// シャドウマップテクスチャの取得(Actorがピクセルシェーダー用SRVを作るのに使う. 未初期化時はnullptr).
	ID3D12Resource* GetShadowMapResource() const noexcept { return m_pShadowMap.Get(); }
	
	// デフォルトの透明テクスチャを取得.
	const MyComPtr<ID3D12Resource>& GetAlphaTex() const noexcept;
	// デフォルトの白テクスチャを取得.
	const MyComPtr<ID3D12Resource>& GetWhiteTex() const noexcept;
	// デフォルトの黒テクスチャを取得.
	const MyComPtr<ID3D12Resource>& GetBlackTex() const noexcept;
	// デフォルトの白<->黒テクスチャを取得.
	const MyComPtr<ID3D12Resource>& GetGradTex() const noexcept;

private:
	/**********************************************************
	* @brief     : 共通テクスチャを作成する.
	* @param[in] : Width 幅(ピクセル).
	* @param[in] : Height 高さ(ピクセル).
	* @return    : 作成したテクスチャ.
	**********************************************************/
	MyComPtr<ID3D12Resource> CreateDefaultTexture(size_t Width, size_t Height);
	// 透明テクスチャの生成.
	MyComPtr<ID3D12Resource> CreateAlphaTexture();
	// 白テクスチャの生成.
	MyComPtr<ID3D12Resource> CreateWhiteTexture();
	// 黒テクスチャの生成.
	MyComPtr<ID3D12Resource> CreateBlackTexture();
	// グレーテクスチャの生成.
	MyComPtr<ID3D12Resource> CreateGrayGradationTexture();

	// パイプライン初期化.
	void CreateGraphicsPipelineForPMX();
	// ルートシグネチャ初期化.
	void CreateRootSignature();
	// シャドウマップ用の深度テクスチャ・DSV・深度専用パイプラインの初期化.
	void CreateShadowResources();

	/**********************************************************
	* @brief     : シェーダーをコンパイルする.
	* @param[in] : FilePath ソースファイルのパス.
	* @param[in] : EntryPoint エントリーポイント.
	* @param[in] : Target シェーダーモデル.
	* @param[out]: ShaderBlob コンパイル結果.
	* @return    : HRESULT 成功・失敗コード.
	**********************************************************/
	HRESULT CompileShaderFromFile(
		const std::wstring& FilePath,
		LPCSTR EntryPoint,
		LPCSTR Target,
		ID3DBlob** ShaderBlob);

	/**********************************************************
	* @brief     : コンパイル済みシェーダーを読み込む.
	* @param[in] : FilePath シェーダーファイルのパス.
	* @param[out]: ShaderBlob 読み込み結果.
	* @return    : HRESULT 成功時はS_OK. 読み込み失敗時は例外.
	**********************************************************/
	HRESULT LoadCompiledShader(
		const std::wstring& FilePath,
		ID3DBlob** ShaderBlob);

private:
	DirectX12& m_pDx12;

	MyComPtr<ID3D12PipelineState>	m_pPipelineState;		// パイプライン.
	MyComPtr<ID3D12PipelineState>	m_pTransparentPipelineState;	// 半透明パイプライン.
	MyComPtr<ID3D12RootSignature>	m_pRootSignature;		// ルートシグネチャ.

	// シャドウマッピング.
	static constexpr UINT SHADOW_MAP_SIZE = 1024;						// シャドウマップの解像度(固定. 品質チューニングは今回のスコープ外).
	MyComPtr<ID3D12Resource>		m_pShadowMap;						// 光源視点深度バッファ(D32_FLOAT).
	MyComPtr<ID3D12DescriptorHeap>	m_pShadowDSVHeap;					// シャドウマップ用DSVヒープ(1ディスクリプタ).
	MyComPtr<ID3D12PipelineState>	m_pShadowPipelineState;				// 深度専用パイプライン(VS_Shadow+PS無し).
	bool							m_ShadowMapInShaderResourceState; // シャドウマップの現在リソース状態(DEPTH_WRITE=false).
	bool m_IsShadowPass;

	//PMX用共通テクスチャ.
	MyComPtr<ID3D12Resource>		m_pAlphaTex;			// 透明のテクスチャ.
	MyComPtr<ID3D12Resource>		m_pWhiteTex;			// 白色のテクスチャ.
	MyComPtr<ID3D12Resource>		m_pBlackTex;			// 黒色のテクスチャ.
	MyComPtr<ID3D12Resource>		m_pGradTex;				// 白<->黒グラデーションのテクスチャ.

};
