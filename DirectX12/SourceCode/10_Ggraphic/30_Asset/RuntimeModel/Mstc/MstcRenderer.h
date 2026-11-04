#pragma once

#include<d3d12.h>
#include<string>

#include "99_Utility/ComPtr/ComPtr.h"

class DirectX12;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 静的メッシュの描画パイプラインを管理する.
**********************************************************************************/

class MstcRenderer final
{
	friend class MstcActor; // 描画用デバイスを共有する.

public:
	explicit MstcRenderer(DirectX12& dx12);
	~MstcRenderer();

	MstcRenderer(const MstcRenderer&) = delete;
	MstcRenderer& operator=(const MstcRenderer&) = delete;

	// 描画パイプラインを設定する.
	void BeforDraw();

	// 白テクスチャの取得.
	const MyComPtr<ID3D12Resource>& GetWhiteTex() const noexcept { return m_pWhiteTex; }

private:
	// パイプラインを作成する.
	void CreateGraphicsPipeline();
	// ルートシグネチャを作成する.
	void CreateRootSignature();
	// テクスチャがない場合に使う白テクスチャを作成する.
	MyComPtr<ID3D12Resource> CreateWhiteTexture();

	/**********************************************************
	* @brief      : シェーダーをコンパイルする.
	* @param[in]  : FilePath   ソースファイルのパス.
	* @param[in]  : EntryPoint エントリーポイント.
	* @param[in]  : Target     シェーダーモデル.
	* @param[out] : ShaderBlob コンパイル結果.
	* @return     : HRESULT    コンパイル結果.
	**********************************************************/
	HRESULT CompileShaderFromFile(const std::wstring& FilePath, LPCSTR EntryPoint,
		LPCSTR Target, ID3DBlob** ShaderBlob);

	/**********************************************************
	* @brief      : コンパイル済みシェーダーを読み込む.
	* @param[in]  : FilePath   シェーダーファイルのパス.
	* @param[out] : ShaderBlob 読み込み結果.
	* @return     : HRESULT    読み込み結果.
	**********************************************************/
	HRESULT LoadCompiledShader(const std::wstring& FilePath, ID3DBlob** ShaderBlob);

private:
	DirectX12& m_Dx12; // 描画デバイス(非所有).

	MyComPtr<ID3D12PipelineState> m_pPipelineState; // 描画パイプライン.
	MyComPtr<ID3D12RootSignature> m_pRootSignature; // ルートシグネチャ.
	MyComPtr<ID3D12Resource>      m_pWhiteTex;      // 代替用白テクスチャ.
};
