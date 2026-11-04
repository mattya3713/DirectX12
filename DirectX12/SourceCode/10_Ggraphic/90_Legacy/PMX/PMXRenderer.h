#pragma once

#include<d3d12.h>
#include<vector>
#include<memory>

// 前方宣言.
class DirectX12;
class PMXActor;
class XActor;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2025/05/12.
* @brief     : PMX用の描画パイプラインを管理する.
**********************************************************************************/

class PMXRenderer
{
	friend PMXActor;
	friend XActor; // .xファイル用のXActorも同じパイプライン(Model::Vertex共通)を使うため.
public:
	PMXRenderer(DirectX12& dx12);
	~PMXRenderer();
	void Update();
	void BeforDraw();
	void Draw();

	void AddActor(std::shared_ptr<PMXActor> pActor);

	// PMX用のパイプラインステートを取得.
	ID3D12PipelineState* GetPipelineState();

	// PMX用のルート署名を取得.
	ID3D12RootSignature* GetRootSignature();
	
	// デフォルトの透明テクスチャを取得.
	MyComPtr<ID3D12Resource>& GetAlphaTex();
	// デフォルトの白テクスチャを取得.
	MyComPtr<ID3D12Resource>& GetWhiteTex();
	// デフォルトの黒テクスチャを取得.
	MyComPtr<ID3D12Resource>& GetBlackTex();
	// デフォルトの白<->黒テクスチャを取得.
	MyComPtr<ID3D12Resource>& GetGradTex();

private:
	// テクスチャの汎用素材を作成.
	ID3D12Resource* CreateDefaultTexture(size_t Width, size_t Height);
	// 透明テクスチャの生成.
	ID3D12Resource* CreateAlphaTexture();
	// 白テクスチャの生成.
	ID3D12Resource* CreateWhiteTexture();
	// 黒テクスチャの生成.
	ID3D12Resource* CreateBlackTexture();
	// グレーテクスチャの生成.
	ID3D12Resource* CreateGrayGradationTexture();

	// パイプライン初期化.
	void CreateGraphicsPipelineForPMX();
	// ルートシグネチャ初期化.
	void CreateRootSignature();

	/**********************************************************
	* @brief     : シェーダーをコンパイル.
	* @param[in] : FilePath   シェーダーファイルのパス.
	* @param[in] : EntryPoint エントリーポイント.
	* @param[in] : Target     シェーダーの種類とバージョン.
	* @param[out]: ShaderBlob コンパイル結果.
	* @return    : HRESULT    処理結果.
	**********************************************************/
	HRESULT CompileShaderFromFile(
		const std::wstring& FilePath,
		LPCSTR EntryPoint,
		LPCSTR Target,
		ID3DBlob** ShaderBlob);

	/**********************************************************
	* @brief     : コンパイル済みシェーダーを読み込む.
	* @param[in] : FilePath   csoファイルのパス.
	* @param[out]: ShaderBlob 読み込み結果.
	* @return    : HRESULT    処理結果.
	**********************************************************/
	HRESULT LoadCompiledShader(
		const std::wstring& FilePath,
		ID3DBlob** ShaderBlob);

private:
	DirectX12& m_pDx12;

	MyComPtr<ID3D12PipelineState>	m_pPipelineState;		// パイプライン.
	MyComPtr<ID3D12RootSignature>	m_pRootSignature;		// ルートシグネチャ.

	//PMX用共通テクスチャ.
	MyComPtr<ID3D12Resource>		m_pAlphaTex;			// 透明のテクスチャ.
	MyComPtr<ID3D12Resource>		m_pWhiteTex;			// 白色のテクスチャ.
	MyComPtr<ID3D12Resource>		m_pBlackTex;			// 黒色のテクスチャ.
	MyComPtr<ID3D12Resource>		m_pGradTex;				// 白<->黒グラデーションのテクスチャ.

	std::vector<std::shared_ptr<PMXActor>> m_pActors;		// キャラ.
};

