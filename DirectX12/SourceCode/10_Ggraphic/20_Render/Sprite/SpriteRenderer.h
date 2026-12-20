#pragma once

#include <d3d12.h>
#include <DirectXMath.h>
#include <map>
#include <memory>
#include <climits>
#include <span>
#include <vector>

#include "99_Utility/ComPtr/ComPtr.h"

// 前方宣言.
class DirectX12;

/**********************************************************************************
* @author    : mattya3713.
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

	/**********************************************************
	* @brief     : 画面座標に矩形を描画する. 深度テスト無し.
	* @param[in] : pTexture 描画する画像.
	* @param[in] : PosX 左端の座標(ピクセル).
	* @param[in] : PosY 上端の座標(ピクセル).
	* @param[in] : Width 幅(ピクセル).
	* @param[in] : Height 高さ(ピクセル).
	* @param[in] : Color 描画色.
	**********************************************************/
	void DrawSprite2D(
		ID3D12Resource* pTexture,
		float PosX, float PosY, float Width, float Height,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	/**********************************************************
	* @brief     : 矩形を中心の周りに回して描画する.
	* @param[in] : pTexture 描画する画像.
	* @param[in] : CenterX 中心のX座標(ピクセル).
	* @param[in] : CenterY 中心のY座標(ピクセル).
	* @param[in] : Width 幅(ピクセル).
	* @param[in] : Height 高さ(ピクセル).
	* @param[in] : AngleRadians 回転角(ラジアン). 正は時計回り.
	* @param[in] : Color 描画色.
	**********************************************************/
	void DrawSprite2DRotated(
		ID3D12Resource* pTexture,
		float CenterX, float CenterY, float Width, float Height, float AngleRadians,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	/**********************************************************
	* @brief     : 画像内の矩形を指定して画面に描画する.
	* @param[in] : pTexture 描画する画像.
	* @param[in] : PosX 左端の座標(ピクセル).
	* @param[in] : PosY 上端の座標(ピクセル).
	* @param[in] : Width 幅(ピクセル).
	* @param[in] : Height 高さ(ピクセル).
	* @param[in] : U0 左端のU座標.
	* @param[in] : V0 上端のV座標.
	* @param[in] : U1 右端のU座標.
	* @param[in] : V1 下端のV座標.
	* @param[in] : Color 描画色.
	**********************************************************/
	void DrawSprite2DUV(
		ID3D12Resource* pTexture,
		float PosX, float PosY, float Width, float Height,
		float U0, float V0, float U1, float V1,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	/**********************************************************
	* @brief     : カメラ向きの矩形を描画する. 深度書き込み無し.
	* @param[in] : pTexture 描画する画像.
	* @param[in] : Center ワールド座標の中心.
	* @param[in] : Width 幅.
	* @param[in] : Height 高さ.
	* @param[in] : Color 描画色.
	**********************************************************/
	void DrawSprite3D(
		ID3D12Resource* pTexture,
		const DirectX::XMFLOAT3& Center, float Width, float Height,
		const DirectX::XMFLOAT4& Color = { 1.0f, 1.0f, 1.0f, 1.0f });

	// 描画中のSRV追加を避けるため、ロード時に登録する.
	void PrepareTexture(ID3D12Resource* pTexture);
	/**********************************************************
	* @brief     : 加算合成で矩形を描画する. 深度テスト無し.
	* @param[in] : pTexture 描画する画像.
	* @param[in] : Corners 左上から時計回りのワールド頂点.
	* @param[in] : Color 描画色.
	**********************************************************/
	void DrawEffectQuad(ID3D12Resource* pTexture, const DirectX::XMFLOAT3 (&Corners)[4],
		const DirectX::XMFLOAT4& Color);
	/**********************************************************
	* @brief     : 複数の矩形を加算合成で描画する.
	* @param[in] : pTexture 登録済みの画像.
	* @param[in] : Positions 矩形ごとに4頂点のワールド座標.
	* @param[in] : Uvs 頂点ごとのUV座標.
	* @param[in] : Colors 頂点ごとの描画色.
	* @param[in] : DepthTest 深度テストを使う場合はtrue.
	* @return    : 描画できた場合はtrue. 不正値や容量不足はfalse.
	**********************************************************/
	bool DrawEffectQuads(ID3D12Resource* pTexture,
		std::span<const DirectX::XMFLOAT3> Positions,
		std::span<const DirectX::XMFLOAT2> Uvs,
		std::span<const DirectX::XMFLOAT4> Colors, bool DepthTest = true);

private:
	void CreateCommonResources();
	void CreatePipeline(bool Is3D);
	MyComPtr<ID3D12DescriptorHeap> CreateSrvHeap(UINT Capacity);
	void EnsureSrvCapacity(UINT Required);

	// GPUが参照し終えた旧ヒープを解放する.
	void CollectRetiredSrvHeaps();
	/**********************************************************
	* @brief     : テクスチャのSRVを書き込む.
	* @param[in] : pHeap 書き込み先のヒープ.
	* @param[in] : Slot 書き込み先の番号.
	* @param[in] : pTexture 登録する画像.
	**********************************************************/
	void WriteTextureSrv(ID3D12DescriptorHeap* pHeap, UINT Slot, ID3D12Resource* pTexture);
	// 現在のヒープからスロットのGPUハンドルを取得する.
	D3D12_GPU_DESCRIPTOR_HANDLE GetDescriptorHandle(UINT Slot) const noexcept;

	// テクスチャをSRVヒープへ登録し、GPUハンドルを返す(未登録のもののみ新規作成).
	D3D12_GPU_DESCRIPTOR_HANDLE RegisterTexture(ID3D12Resource* pTexture);

	/**********************************************************
	* @brief     : 頂点データから矩形を描画する.
	* @param[in] : Is3D ワールド座標の場合はtrue.
	* @param[in] : pVertices 頂点データ.
	* @param[in] : VertexSize 頂点1個のバイト数.
	* @param[in] : pTexture 描画する画像.
	* @param[in] : IsEffect 加算合成の場合はtrue.
	**********************************************************/
	void DrawQuad(bool Is3D, const void* pVertices, UINT VertexSize,
		ID3D12Resource* pTexture, bool IsEffect = false);

private:
	// フレームごとに二重化した動的頂点バッファ(GPU読み書き競合の回避).
	struct SpriteBuffer
	{
		MyComPtr<ID3D12Resource> pVertexBuffer; // 頂点バッファ.
		D3D12_VERTEX_BUFFER_VIEW View{};        // 描画時の参照範囲.
		void* pMapped = nullptr;                // 書き込み先.
	};

	struct TextureEntry
	{
		MyComPtr<ID3D12Resource> Resource; // 登録中の画像.
		UINT Slot;                        // SRVの番号.
	};

	// ヒープを差し替えた時点でのフレームと、その直前の送信値.
	struct RetiredSrvHeap
	{
		MyComPtr<ID3D12DescriptorHeap> Heap; // 記録済みの描画が参照するヒープ.
		UINT   FrameSlot;                   // ヒープを交換したフレームスロット.
		UINT64 PreviousFence;               // 交換前にそのスロットで送信済みの値.
	};

private:
	static constexpr UINT MAX_SPRITES       = 4096; // 1フレームあたりの最大2Dスプライト数(専用エディターの文字・矩形を含む).
	static constexpr UINT MAX_SPRITES_3D    = 40000; // ビルボードとエフェクトで共有する.
	static constexpr UINT SCENE_PASS_COUNT  = 2;   // 1フレームあたりのシーン描画パス数(Game/Editor).
	static constexpr UINT SCENE_CBV_COUNT   = 4;   // フレーム(2) x パス(2)分のSceneBuffer CBV.

	DirectX12& m_Dx12; // 描画デバイス.

	MyComPtr<ID3D12RootSignature>	m_pRootSignature; // 共通ルート署名.
	MyComPtr<ID3D12PipelineState>	m_pPipeline2D; // 深度テスト無し(UI用).
	MyComPtr<ID3D12PipelineState>	m_pPipeline3D; // 深度テスト有り/書き込み無し(ビルボード用).
	MyComPtr<ID3D12PipelineState>	m_pPipelineEffect; // 加算・深度テスト無し.
	MyComPtr<ID3D12PipelineState>	m_pPipelineEffectDepth; // 加算・深度テスト有り/書き込み無し.


	SpriteBuffer	m_Buffer2D[2]; // FrameBufferCount分.
	SpriteBuffer	m_Buffer3D[2]; // FrameBufferCount分.
	UINT m_Count2D[2];             // フレームごとの2D描画数.
	UINT m_LastFrame2D;            // 最後に使用した2Dのフレーム番号.
	UINT m_Count3D[2];             // フレームごとの3D描画数.
	UINT m_LastFrame3D;            // 最後に使用した3Dのフレーム番号.

	MyComPtr<ID3D12Resource>			m_pIndexBuffer;   // 全スプライト共用の四角形インデックス.
	D3D12_INDEX_BUFFER_VIEW				m_IndexBufferView; // インデックスの参照範囲.

	MyComPtr<ID3D12DescriptorHeap>		m_pSrvHeap;       // 先頭SCENE_CBV_COUNT=SceneCBV(フレーム×パス), 以降=テクスチャSRV.
	UINT								m_SrvDescriptorSize; // 記述子のバイト間隔.
	UINT								m_NextSrvSlot;       // 次に登録する番号.

	std::map<ID3D12Resource*, TextureEntry> m_TextureTable; // 登録済み画像.
	std::vector<RetiredSrvHeap> m_RetiredSrvHeaps; // GPUがまだ参照し得る旧ヒープ.
};
