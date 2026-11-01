#pragma once

#include <d3d12.h>
#include <DirectXMath.h>
#include <map>
#include <memory>
#include <climits>
#include <span>
#include <vector>

#include "..\\..\\..\\Data\\Library\\DirectXTex\\Common\\d3dx12.h"

// 前方宣言.
class DirectX12;

/**********************************************************************************
* @date      : 2026-08-23.
* @brief     : UI・ビルボード・エフェクトの即時描画.
**********************************************************************************/

class SpriteRenderer final
{
public:
	explicit SpriteRenderer(DirectX12& Dx12);
	~SpriteRenderer();

	SpriteRenderer(const SpriteRenderer&)            = delete;
	SpriteRenderer& operator=(const SpriteRenderer&) = delete;

	// Game/Editorを描く前に1回だけ呼ぶ.
	void BeginFrame();

	// 画面座標(ピクセル)にテクスチャ矩形を描画する(UI用. 深度テスト無し).
	void DrawSprite2D(
		ID3D12Resource* pTexture,
		float PosX, float PosY, float Width, float Height,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	// 画面上の中心を軸に回転する(正角は時計回り).
	void DrawSprite2DRotated(
		ID3D12Resource* pTexture,
		float CenterX, float CenterY, float Width, float Height, float AngleRadians,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	// UV矩形を指定して画面座標へ描画する(TextRendererのグリフ描画で使用).
	void DrawSprite2DUV(
		ID3D12Resource* pTexture,
		float PosX, float PosY, float Width, float Height,
		float U0, float V0, float U1, float V1,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	// ワールド座標にカメラ向きのビルボード矩形を描画する(深度テスト有り/書き込み無し).
	void DrawSprite3D(
		ID3D12Resource* pTexture,
		const DirectX::XMFLOAT3& Center, float Width, float Height,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	// 描画中のSRV追加を避けるため、ロード時に登録する.
	void PrepareTexture(ID3D12Resource* pTexture);
	// 左上→右上→右下→左下のワールド頂点を加算・深度無効で描く.
	void DrawEffectQuad(ID3D12Resource* pTexture, const DirectX::XMFLOAT3 (&Corners)[4],
		const DirectX::XMFLOAT4& Color);
	// 未登録テクスチャや収まりきらないバッチは書き込まずに返す.
	bool DrawEffectQuads(ID3D12Resource* pTexture,
		std::span<const DirectX::XMFLOAT3> Positions,
		std::span<const DirectX::XMFLOAT2> Uvs,
		std::span<const DirectX::XMFLOAT4> Colors, bool DepthTest = true);

private:
	void CreateCommonResources();
	void CreatePipeline(bool Is3D);
	MyComPtr<ID3D12DescriptorHeap> CreateSrvHeap(UINT Capacity);
	void EnsureSrvCapacity(UINT Required);
	void WriteTextureSrv(ID3D12DescriptorHeap* pHeap, UINT Slot, ID3D12Resource* pTexture);
	D3D12_GPU_DESCRIPTOR_HANDLE GetTextureHandle(UINT Slot) const noexcept;

	// テクスチャをSRVヒープへ登録し、GPUハンドルを返す(未登録のもののみ新規作成).
	D3D12_GPU_DESCRIPTOR_HANDLE RegisterTexture(ID3D12Resource* pTexture);

	void DrawQuad(bool Is3D, const void* pVertices, UINT VertexSize,
		ID3D12Resource* pTexture, bool IsEffect = false);

private:
	static constexpr UINT MAX_SPRITES       = 256; // 1フレームあたりの最大2Dスプライト数.
	static constexpr UINT MAX_SPRITES_3D    = 40000; // ビルボードとエフェクトで共有する.
	static constexpr UINT SCENE_PASS_COUNT  = 2;   // 1フレームあたりのシーン描画パス数(Game/Editor).
	static constexpr UINT SCENE_CBV_COUNT   = 4;   // フレーム(2) x パス(2)分のSceneBuffer CBV.

	DirectX12& m_Dx12;

	MyComPtr<ID3D12RootSignature>	m_pRootSignature;
	MyComPtr<ID3D12PipelineState>	m_pPipeline2D; // 深度テスト無し(UI用).
	MyComPtr<ID3D12PipelineState>	m_pPipeline3D; // 深度テスト有り/書き込み無し(ビルボード用).
	MyComPtr<ID3D12PipelineState>	m_pPipelineEffect; // 加算・深度テスト無し.
	MyComPtr<ID3D12PipelineState>	m_pPipelineEffectDepth; // 加算・深度テスト有り/書き込み無し.

	// フレームごとに二重化した動的頂点バッファ(GPU読み書き競合の回避).
	struct SpriteBuffer
	{
		MyComPtr<ID3D12Resource>          pVertexBuffer;
		D3D12_VERTEX_BUFFER_VIEW          View{};
		void*                             pMapped = nullptr;
	};
	SpriteBuffer	m_Buffer2D[2]; // FrameBufferCount分.
	SpriteBuffer	m_Buffer3D[2];
	UINT m_Count3D[2]{};
	UINT m_LastFrame3D = UINT_MAX;

	MyComPtr<ID3D12Resource>			m_pIndexBuffer;   // 全スプライト共用の四角形インデックス.
	D3D12_INDEX_BUFFER_VIEW				m_IndexBufferView{};

	MyComPtr<ID3D12DescriptorHeap>		m_pSrvHeap;       // 先頭SCENE_CBV_COUNT=SceneCBV(フレーム×パス), 以降=テクスチャSRV.
	UINT								m_SrvDescriptorSize = 0;
	UINT								m_NextSrvSlot       = SCENE_CBV_COUNT;
	struct TextureEntry
	{
		MyComPtr<ID3D12Resource> Resource;
		UINT Slot;
	};
	std::map<ID3D12Resource*, TextureEntry> m_TextureTable;
	// 記録済みの描画が参照するため、交換前のヒープもシーン終了まで保持する.
	std::vector<MyComPtr<ID3D12DescriptorHeap>> m_RetiredSrvHeaps;
};
