#pragma once

#include<cstddef>
#include<d3d12.h>
#include "99_Utility/ComPtr/ComPtr.h"
#include<string>

// 前方宣言.
class DirectX12;
class PMDActor;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2024/11/07.
* @brief     : PMDモデルの描画リソースを管理する.
**********************************************************************************/
class PMDRenderer final
{
	friend class PMDActor;
public:
	// 描画リソースを作成する.
	explicit PMDRenderer(DirectX12& dx12);
	~PMDRenderer();
	PMDRenderer(const PMDRenderer&) = delete;
	PMDRenderer& operator=(const PMDRenderer&) = delete;
	void Update();
	void Draw();

	// PMD用のパイプラインステートを取得.
	ID3D12PipelineState* GetPipelineState() const noexcept;

	// PMD用のルート署名を取得.
	ID3D12RootSignature* GetRootSignature() const noexcept;

private:
	/**********************************************************
	* @brief     : 代替テクスチャ用リソースを作成する.
	* @param[in] : Width  幅.
	* @param[in] : Height 高さ.
	* @return    : 作成したリソース.
	**********************************************************/
	MyComPtr<ID3D12Resource> CreateDefaultTexture(size_t Width, size_t Height);
	// 白テクスチャの生成.
	MyComPtr<ID3D12Resource> CreateWhiteTexture();
	// 黒テクスチャの生成.
	MyComPtr<ID3D12Resource> CreateBlackTexture();
	// グレーテクスチャの生成.
	MyComPtr<ID3D12Resource> CreateGrayGradationTexture();

	// パイプライン初期化.
	void CreateGraphicsPipelineForPMD();
	// ルートシグネチャ初期化.
	void CreateRootSignature();

	/**********************************************************
	* @brief      : シェーダーをコンパイルする.
	* @param[in]  : FilePath   シェーダーファイルのパス.
	* @param[in]  : EntryPoint エントリーポイント.
	* @param[in]  : Target     シェーダーモデル.
	* @param[out] : ShaderBlob コンパイル結果.
	* @return     : コンパイル結果.
	**********************************************************/
	HRESULT CompileShaderFromFile(
		const std::wstring& FilePath,
		LPCSTR EntryPoint,
		LPCSTR Target,
		ID3DBlob** ShaderBlob);

private:
	DirectX12& m_pDx12;

	MyComPtr<ID3D12PipelineState>	m_pPipelineState;		// パイプライン.
	MyComPtr<ID3D12RootSignature>	m_pRootSignature;		// ルートシグネチャ.

	//PMD用共通テクスチャ.
	MyComPtr<ID3D12Resource>		m_pWhiteTex;			// 白色のテクスチャ.
	MyComPtr<ID3D12Resource>		m_pBlackTex;			// 黒色のテクスチャ.
	MyComPtr<ID3D12Resource>		m_pGradTex;				// 白<->黒グラデーションのテクスチャ.

};

