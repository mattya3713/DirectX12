#pragma once

#include<array>
#include<cstdint>
#include<d3d12.h>
#include<DirectXMath.h>
#include<filesystem>
#include<string>
#include<vector>

#include "99_Utility/ComPtr/ComPtr.h"

// 前方宣言.
class DirectX12;
class MstcRenderer;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 静的メッシュのTransform定数バッファ(b1).
**********************************************************************************/
// HLSL側のTransformとレイアウトを合わせる.
struct MstcTransformConstantBuffer final
{
	DirectX::XMMATRIX World; // ワールド変換行列.
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : 静的メッシュを読み込み描画する.
**********************************************************************************/

class MstcActor final
{
public:
	/**********************************************************
	* @brief     : 静的メッシュを読み込む.
	* @param[in] : FilePath .mstcファイルのパス.
	* @param[in] : Renderer 描画に使用するレンダラー.
	**********************************************************/
	MstcActor(const char* FilePath, MstcRenderer& Renderer);
	/**********************************************************
	* @brief     : 静的メッシュを読み込む.
	* @param[in] : FilePath .mstcファイルのパス.
	* @param[in] : Renderer 描画に使用するレンダラー.
	**********************************************************/
	MstcActor(const std::filesystem::path& FilePath, MstcRenderer& Renderer);
	~MstcActor();

	MstcActor(const MstcActor&)            = delete;
	MstcActor& operator=(const MstcActor&) = delete;

	void Draw();

	// ワールド行列の設定.
	void SetWorldMatrix(const DirectX::XMMATRIX& World) noexcept
	{
		m_WorldMatrix = World;
	}

	// ワールド座標の三角形を追加する.
	void AppendWorldTriangles(std::vector<std::array<DirectX::XMFLOAT3, 3>>& Out) const;

private:
	// .mstcと参照先.mmatの読み込みとGPUリソースの生成.
	void CreateResources();

	// ファイルパスが空でないテクスチャを読み込む(失敗時は白テクスチャへフォールバック).
	MyComPtr<ID3D12Resource> LoadTexture(const std::string& Path);

private:
	DirectX12&    m_Dx12;     // 描画基盤(非所有).
	MstcRenderer& m_Renderer; // 静的メッシュ用レンダラー(非所有).

	std::filesystem::path m_FilePath; // 読み込むMSTCのパス.

	MyComPtr<ID3D12Resource> m_cpVertexBuffer;    // 頂点バッファ.
	D3D12_VERTEX_BUFFER_VIEW m_VertexBufferView; // 頂点バッファのビュー.
	MyComPtr<ID3D12Resource> m_cpIndexBuffer;     // インデックスバッファ.
	D3D12_INDEX_BUFFER_VIEW  m_IndexBufferView;  // インデックスバッファのビュー.

	MyComPtr<ID3D12Resource>      m_cpTransformConstantBuffer; // フレーム別の変換定数バッファ.
	MstcTransformConstantBuffer*  m_pMappedTransformCB; // フレーム別バッファのマップ先(非所有).
	MyComPtr<ID3D12Resource>      m_cpMaterialConstantBuffer; // マテリアル定数バッファ.
	D3D12_CONSTANT_BUFFER_VIEW_DESC m_MaterialCBVDesc; // マテリアル定数のビュー設定.

	MyComPtr<ID3D12DescriptorHeap> m_cpCbvSrvUavHeap; // 定数・テクスチャのディスクリプタ.
	UINT m_CbvSrvUavDescriptorSize; // ディスクリプタ1つのサイズ.

	MyComPtr<ID3D12Resource> m_cpBaseTexture;       // ベースカラー.
	MyComPtr<ID3D12Resource> m_cpNormalMapTexture;  // オブジェクト空間法線マップ(無ければ白).

	std::uint32_t m_IndexCount; // 描画インデックス数.

	std::vector<std::array<DirectX::XMFLOAT3, 3>> m_LocalTriangles; // ローカル座標の三角形.
	DirectX::XMMATRIX m_WorldMatrix; // 描画と三角形変換に使うワールド行列.
};
