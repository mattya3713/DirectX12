#pragma once

// 警告C4005(マクロ再定義)のコード分析・警告を抑制する.
#pragma warning(disable:4005)

// 標準ライブラリ.
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

// DirectX SDK.
#include <d3d12.h>
#include "d3dx12.h" // /IのData\Library\DirectXTex\Commonを参照(worktree等どんなチェックアウトでも解決する形式).
#include <dxgi1_6.h>
#include <DirectXMath.h>
#include <d3dcompiler.h>
#include "..\\..\\..\\Data\\Library\\DirectXTex\\DirectXTex\\DirectXTex.h"

#include "RenderBatchOrder.h"

//ライブラリ読み込み.
#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "windowscodecs.lib") 
#pragma comment(lib, "DirectXTex.lib") 
#pragma comment(lib, "dxguid.lib") 

// モデルの頂点サイズ.
constexpr size_t PmdVertexSize = 38;

class AsyncComputeDemo;
class ImGuiManager;
class CpuTextureData;

// DirectX12::UploadBuffersSync()へまとめて渡す1件分(詳細は同メソッドの宣言コメント参照).
// PrimitiveMeshRenderer等、DirectX12.hをフルインクルードせず前方宣言だけで使う側があるため
// 名前空間スコープに置く.
struct DX12BufferUploadRequest
{
	ID3D12Resource*       DestResource = nullptr;
	const void*           SrcData      = nullptr;
	UINT64                Size         = 0;
	D3D12_RESOURCE_STATES StateAfter   = D3D12_RESOURCE_STATE_COMMON;
};

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2025/02/18.
* @brief     : DirectX12の描画と資源を管理する.
**********************************************************************************/

class DirectX12 final
{
public:

	// バックバッファの数(スワップチェーンのBufferCountと一致させる).
	// コマンドアロケータをこの数だけ用意し、フレームごとに使い回すことで、
	// Present直後に毎回GPU完了を待つ必要をなくす(CPU/GPUのパイプライニング).
	static constexpr UINT FrameBufferCount = 2;

	// GPUタイムスタンプクエリ(簡易プロファイラ用).
	static constexpr UINT  MaxGpuTimestamps     = 16;   // 1フレームあたりのタイムスタンプ数(開始/終了の組8個分).
	static constexpr float GpuTimingPending     = -1.0f;
	static constexpr float GpuTimingNotRecorded = -2.0f;
	static constexpr float GpuTimingInvalid     = -3.0f;
	static constexpr float GpuTimingUnavailable = -4.0f;

	// 1フレームで使えるタイムスタンプの開始・終了の組数.
	static constexpr UINT GetGpuTimestampPairCapacity() noexcept { return MaxGpuTimestamps / 2u; }

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2024/10/20.
	* @brief     : シェーダ側へ渡すマテリアルデータ.
	**********************************************************************************/
	struct MaterialForHlsl final {
		DirectX::XMFLOAT3	Diffuse;	// ディフューズ色.		
		float				Alpha;		// α値.		
		DirectX::XMFLOAT3	Specular;	// スペキュラ色.
		float				Specularity;// スペキュラの強さ.
		DirectX::XMFLOAT3	Ambient;	// アンビエント色.		

		MaterialForHlsl()
			: Diffuse		{ 0.0f, 0.0f, 0.0f }
			, Alpha			{ 0.0f }
			, Specular		{ 0.0f, 0.0f, 0.0f }
			, Specularity	{ 0.0f }
			, Ambient		{ 0.0f, 0.0f, 0.0f }
		{}
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2024/10/20.
	* @brief     : テクスチャ、トゥーン番号、輪郭線の設定.
	**********************************************************************************/
	struct AdditionalMaterial final {
		std::string TexPath;	// テクスチャファイルパス.
		int			ToonIdx;	// トゥーン番号.
		bool		EdgeFlg;	// マテリアル毎の輪郭線フラグ.

		AdditionalMaterial()
			: TexPath	{}
			, ToonIdx	{ 0 }
			, EdgeFlg	{ false }
		{}
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2024/10/20.
	* @brief     : MaterialForHlslとAdditionalMaterialをまとめたマテリアルデータ.
	**********************************************************************************/
	struct Material final {
		unsigned int IndicesNum;		// インデックス数.
		MaterialForHlsl Materialhlsl;	// シェーダ側に投げられるマテリアルデータ.
		AdditionalMaterial Additional;	// それ以外のマテリアルデータ.
		
		Material()
			: IndicesNum	{ 0 }
			, Materialhlsl	{}
			, Additional	{}
		{}
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2024/11/19.
	* @brief     : カメラと平行光源のシェーダ定数データ.
	**********************************************************************************/
	struct SceneData {
		DirectX::XMMATRIX view;           // ビュー行列.
		DirectX::XMMATRIX proj;           // 射影行列.
		DirectX::XMFLOAT3 eye;            // 視点座標.
		float             padding;       // 視点座標の定数バッファ詰め物.
		DirectX::XMMATRIX lightView;      // シャドウ用の光源ビュー行列.
		DirectX::XMMATRIX lightProj;      // シャドウ用の光源正射影行列.
		DirectX::XMFLOAT4 lightDirection; // xyzは光の進行方向、wはシャドウバイアス.
		DirectX::XMFLOAT4 lightColor;     // rgbはライト色、aはシャドウの有効フラグ.
	};

public:
	DirectX12();
	~DirectX12();

	DirectX12(const DirectX12&)            = delete;
	DirectX12& operator=(const DirectX12&) = delete;
	DirectX12(DirectX12&&)                 = delete;
	DirectX12& operator=(DirectX12&&)      = delete;

	// DirectX12構築.
	bool Create(HWND hWnd);
	void Update();
	void UpdateSceneBuffer();

	/**********************************************************
	* @brief     : ゲームビューのカメラ定数を設定.
	* @param[in] : View ビュー行列.
	* @param[in] : Proj 射影行列.
	* @param[in] : Eye  ワールド座標での視点位置.
	**********************************************************/
	void SetCamera(const DirectX::XMMATRIX& View, const DirectX::XMMATRIX& Proj, const DirectX::XMFLOAT3& Eye);
#if _DEBUG
	// エディターでモデル上の節点を投影するための行列.
	DirectX::XMMATRIX GetEditorViewProjection() const noexcept { return m_ViewMatrix * m_ProjMatrix; }
#endif

	// 非同期コンピュートキュー関連(Async Compute).
	ID3D12CommandQueue* GetComputeQueue() const noexcept { return m_cpComputeQueue.Get(); }
	ID3D12Fence*        GetComputeFence() const noexcept { return m_pComputeFence.Get(); }
	UINT64 SignalComputeFence();                    // コンピュートの完了フェンス値を発行する(発行できなければ終了).
	void   GraphicsWaitComputeFence(UINT64 Value);  // グラフィックスキューへコンピュート完了待ちを挿入する(失敗時は終了).

	/**********************************************************
	* @brief     : 平行光源のシェーダ定数を設定.
	* @param[in] : LightView 光源ビュー行列.
	* @param[in] : LightProj 光源の正射影行列.
	* @param[in] : Direction xyzは光の進行方向、wはシャドウバイアス.
	* @param[in] : Color     xyzはライト色、wは影サンプリングの有効フラグ.
	**********************************************************/
	void SetLight(
		const DirectX::XMMATRIX& LightView,
		const DirectX::XMMATRIX& LightProj,
		const DirectX::XMFLOAT4& Direction,
		const DirectX::XMFLOAT4& Color);

	// UseOffscreenSceneがtrueならシーンカラーバッファへ、falseならバックバッファへ直接描画する.
	// Updateでフレーム別バッファを書き換える前にGPUの使用完了を待つ.
	void WaitForFrameResources();

	// 比較用スワップチェーンの準備完了まで待つ(無効時は即true).
	// falseなら呼び出し側がメッセージを捌いてから再試行する(メッセージはここでは消費しない).
	bool WaitForPresentReady();
	void BeginDraw(bool UseOffscreenScene);
	void EndDraw();

	// BeginDraw()で設定したレンダーターゲット・ビューポート・シザーを再設定する
	// (シャドウ深度パス等でOM/RS設定を上書きした後にメインパスへ復帰させる用途).
	void RestoreMainRenderTargets();

	// 3Dシーンをオフスクリーンへ描き終えた後、ImGui(Scene Viewパネル含む)を実際の
	// バックバッファへ描くための準備をする(SceneManager::Draw()の後、ImGuiManager::Render()の前に呼ぶ).
	void PrepareUIRenderTarget();

	// オフスクリーンのシーンカラーバッファを作成する(ImGuiManager::Init()成功後に1度だけ呼ぶ.
	// ImGuiのSRVヒープへ直接SRVを作成するため、初期化済みのImGuiManagerが必要).
	void CreateSceneColorTarget(ImGuiManager& ImGuiMgr);

	// エディターScene View用の2系統目オフスクリーンを作成する(CreateSceneColorTargetと対.
	// Main::Createから続けて呼ぶ. SRV先は2枚目のスロット).
	void CreateEditorSceneColorTarget(ImGuiManager& ImGuiMgr);

	/**********************************************************
	* @brief     : ゲームビューの描画サイズを予約する。BeginDrawの先頭で反映.
	* @param[in] : Width  描画幅(px).
	* @param[in] : Height 描画高さ(px).
	**********************************************************/
	void RequestSceneColorResize(UINT Width, UINT Height) noexcept;

	/**********************************************************
	* @brief     : 編集ビューの描画サイズを予約する。BeginEditorScenePassの先頭で反映.
	* @param[in] : Width  描画幅(px).
	* @param[in] : Height 描画高さ(px).
	**********************************************************/
	void RequestEditorSceneColorResize(UINT Width, UINT Height) noexcept;

	/**********************************************************
	* @brief     : 編集ビューの定数バッファにカメラと光源を書き込む.
	* @param[in] : View 編集カメラのビュー行列.
	* @param[in] : Proj 編集カメラの射影行列.
	* @param[in] : Eye  ワールド座標での編集カメラの視点位置.
	**********************************************************/
	void UpdateEditorSceneBuffer(const DirectX::XMMATRIX& View, const DirectX::XMMATRIX& Proj, const DirectX::XMFLOAT3& Eye);

	// 2パス目の描画先をエディター用オフスクリーンへ切り替える(深度クリアと定数バッファの張り替えも行う.
	// 1系統目のバッファには触らない. 後段のPostProcess::Apply()が1系統目の遷移を所有しているため).
	void BeginEditorScenePass();

	// エディター用オフスクリーンをImGui表示可能な状態へ戻す.
	void EndEditorScenePass();

	/**********************************************************
	* @brief     : スワップチェーンと関連する描画資源を作り直す.
	* @param[in] : Width  ウィンドウのクライアント領域の幅(px).
	* @param[in] : Height ウィンドウのクライアント領域の高さ(px).
	**********************************************************/
	void OnWindowResize(UINT Width, UINT Height);

	// ===== 敗北時巻き戻り演出(FrameRewindへ委譲. 詳細はFrameRewind.h参照) =====

	// 毎フレームの描画結果を縮小リングバッファへ1枚保存する(MainScene::Drawの描画完了位置で呼ぶ).
	void CaptureForRewind();
	void ResetRewindHistory() noexcept;
	void SetRewindCaptureEnabled(bool Enabled) noexcept;

	// 巻き戻り逆再生を開始する(保存フレームが無い場合はfalseで何もしない).
	bool StartRewindPlayback();

	// 逆再生を1フレーム分描画し、再生位置を古い方向へ進める(完了でIsRewindActive()==falseになる).
	void DrawRewindFrame();

	// 巻き戻り逆再生中か(呼び出し側は通常のシーン描画を止める).
	bool IsRewindActive() const noexcept;

	// スワップチェーン取得.
	const MyComPtr<IDXGISwapChain4> GetSwapChain();

	// DirextX12デバイス取得.
	const MyComPtr<ID3D12Device> GetDevice();

	// コマンドリスト取得(呼び出しスレッドが並列記録中ならそのスロット専用リストを返す).
	const MyComPtr<ID3D12GraphicsCommandList> GetCommandList();

	// ===== マルチスレッドコマンド記録(Player/Boss/コライダー等を別スレッドへ分散) =====

	// 並列記録を開始する(Slot番の専用コマンドリストへこのスレッドのGetCommandList()を切り替える. 失敗時false).
	bool BeginParallelRecording(UINT Slot);

	// 並列記録を完了する(専用コマンドリストをCloseしてEndDraw()の実行対象へ登録する).
	void EndParallelRecording();

	// 並列記録完了後、メインパス後半のコマンドリストへ記録先を切り替える(フレーム中盤で1回呼ぶ).
	void SwitchToDeferredMainList();

	/**********************************************************
	* @brief     : 指定パスのテクスチャを取得する. Preparedが無ければ通常ロードする.
	* @param[in] : texpath  テクスチャファイルパス.
	* @param[in] : Prepared デコード済みCPUデータ(省略時はファイルから読込).
	* @return    : 取得または作成したテクスチャリソース(失敗時は空).
	**********************************************************/
	MyComPtr<ID3D12Resource> GetTextureByPath(const char* texpath, const CpuTextureData* Prepared = nullptr);
	struct TextureCacheStats
	{
		std::uint64_t Requests = 0;
		std::uint64_t Hits = 0;
		std::uint64_t Uploads = 0;
		std::uint64_t Failures = 0;
		std::uint64_t CachedTextures = 0;
		std::uint64_t CachedAllocationBytes = 0;
		std::uint64_t Clears = 0;
	};
	TextureCacheStats GetTextureCacheStats() const noexcept { return m_TextureCacheStats; }
	// GPU完了待ちと旧シーンの破棄後に呼ぶ. 外で所有する画像は残る.
	void ClearTextureCacheAfterGpuIdle() noexcept;

	/**********************************************************
	* @brief     : COMMONまたはCOPY_DESTの既定ヒープバッファへ同期アップロードする. ロード時専用.
	* @param[in] : DestResource 転送先GPUバッファ.
	* @param[in] : SrcData      転送元CPUデータ.
	* @param[in] : Size         転送バイト数.
	* @param[in] : StateAfter   転送後のリソース状態.
	**********************************************************/
	void UploadBufferSync(ID3D12Resource* DestResource, const void* SrcData, UINT64 Size, D3D12_RESOURCE_STATES StateAfter);

	// UploadBufferSync()の複数件まとめ版. 1件ずつ呼ぶと同期GPU往復(コマンドリスト実行+フェンス待機)を
	// 件数ぶん繰り返すことになり起動時のロードが遅くなる(タイミング次第で不安定要因にもなり得るため、
	// まとめられる場合はこちらを使うこと). 1回のコマンドリスト+1回のフェンス待機で済ませる.
	void UploadBuffersSync(const std::vector<DX12BufferUploadRequest>& Requests);

	// 現在描画中フレーム(m_FrameIndex)分のシーン定数バッファを返す(BeginDraw()以降のDraw時専用.
	// FrameBufferCount分スロットを持つのはCPU/GPUパイプライニング中の書き換え競合を防ぐため.
	// エディターScene Viewの2パス目記録中は2系統目を返す).
	ID3D12Resource* GetSceneConstantBuffer() const noexcept { return m_bDrawingEditorPass ? m_pEditorSceneConstBuff[m_FrameIndex].Get() : m_pSceneConstBuff[m_FrameIndex].Get(); }
	SceneData* GetMappedSceneData() const noexcept { return m_bDrawingEditorPass ? m_pEditorMappedSceneData[m_FrameIndex] : m_pMappedSceneData[m_FrameIndex]; }
	/**********************************************************
	* @brief     : 指定フレームスロットのシーン定数バッファを返す.
	* @param[in] : Index      フレームスロット番号(0〜FrameBufferCount-1).
	* @param[in] : EditorPass 編集ビュー用を取得する場合はtrue.
	* @return    : 定数バッファリソース(範囲外ならnullptr).
	**********************************************************/
	ID3D12Resource* GetSceneConstantBufferForFrame(UINT Index, bool EditorPass) const noexcept
	{
		if (Index >= FrameBufferCount) { return nullptr; }
		return EditorPass ? m_pEditorSceneConstBuff[Index].Get() : m_pSceneConstBuff[Index].Get();
	}
	bool IsDrawingEditorPass() const noexcept { return m_bDrawingEditorPass; }

	// 現在描画中フレーム(m_FrameIndex)のバックバッファとインデックスを返す(巻き戻り演出等の特殊パス用).
	ID3D12Resource* GetBackBuffer(UINT Index) const noexcept
	{
		return (Index < m_pBackBuffer.size()) ? m_pBackBuffer[Index].Get() : nullptr;
	}
	UINT GetFrameIndex() const noexcept { return m_FrameIndex; }

	// フレームスロットの最新の送信値と、グラフィックスキューの完了値を取得する.
	UINT64 GetUploadRequiredFence(UINT Slot) const noexcept { return Slot < FrameBufferCount ? m_FrameFenceValues[Slot] : 0; }
	UINT64 GetUploadCompletedFence() const noexcept { return m_pFence ? m_pFence->GetCompletedValue() : 0; }
#if _DEBUG
	UINT64 GetSubmittedFrameFence() const noexcept { return m_FenceValue; }

	// 入力ポーリング終了時点の時刻をPresent待機トレースへ1行残す(入力内容は書かない).
	void TraceInputPollEnd();
#endif

	// Update()時点(その回のBeginDraw()より前)でも安全に使える「今フレームのバックバッファIndex」.
	// m_FrameIndex(GetFrameIndex())は前フレームの値のままなので、Update()中の書き込み先スロット
	// 決定にはこちらを使うこと(UpdateSceneBuffer()と同じ理由. Present()を挟まない限り
	// この回のBeginDraw()が求める値と一致する).
	UINT GetCurrentBackBufferIndex() const noexcept { return m_pSwapChain ? m_pSwapChain->GetCurrentBackBufferIndex() : 0; }

	// バックバッファの解像度を返す(Sprite2D等の画面座標→NDC変換用).
	UINT GetBackBufferWidth() const noexcept { return m_SwapChainDesc.Width; }
	UINT GetBackBufferHeight() const noexcept { return m_SwapChainDesc.Height; }

	// オフスクリーンのシーンカラーバッファを返す(ポストプロセス等の特殊パス用. 無ければnullptr).
	ID3D12Resource* GetSceneColorBuffer() const noexcept { return m_pSceneColorBuffer.Get(); }
	D3D12_CPU_DESCRIPTOR_HANDLE GetSceneColorRtvHandle() const noexcept { return m_pSceneColorRTVHeap->GetCPUDescriptorHandleForHeapStart(); }

	// エディターScene View用の2系統目カラーバッファを返す(無ければnullptr).
	ID3D12Resource* GetEditorSceneColorBuffer() const noexcept { return m_pEditorSceneColorBuffer.Get(); }

	// 現在のシーン描画先(オフスクリーン有効時はシーンカラーバッファ. 無効時はバックバッファ)を返す.
	// (巻き戻りキャプチャ等、「今フレームの描画結果」を扱う特殊パス用).
	ID3D12Resource* GetCurrentSceneTarget() const noexcept
	{
		return (m_bUseOffscreenScene && m_pSceneColorBuffer)
			? m_pSceneColorBuffer.Get()
			: ((m_FrameIndex < m_pBackBuffer.size()) ? m_pBackBuffer[m_FrameIndex].Get() : nullptr);
	}

	// 指定バックバッファのRTVハンドルを返す(ポストプロセスの最終合成先として使用).
	D3D12_CPU_DESCRIPTOR_HANDLE GetBackBufferRtvHandle(UINT Index) const noexcept
	{
		auto handle = m_pRenderTargetViewHeap->GetCPUDescriptorHandleForHeapStart();
		handle.ptr += Index * m_pDevice12->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_RTV);
		return handle;
	}

	// メインパス(バックバッファ)のビューポート・シザーを返す.
	const D3D12_VIEWPORT* GetMainViewport() const noexcept { return m_pViewport.get(); }
	const D3D12_RECT* GetMainScissorRect() const noexcept { return m_pScissorRect.get(); }

	// 描画キューへフェンスを追加し、そこまでの完了を待つ.
	void WaitForGPU();

	// 提出済みの描画が終わるまで待つ. 描画スレッドから呼ぶ.
	void WaitForSubmittedGraphics();

	// GPUタイムスタンプ計測が利用可能か(初期化成功後はtrue).
	bool IsGpuProfilingAvailable() const noexcept { return m_pMappedGpuQueries != nullptr && m_GpuTimestampFrequency != 0; }

	// タイムスタンプの記録を積む(コマンドリスト記録中に呼ぶ. IndexInFrameは0〜MaxGpuTimestamps-1).
	void WriteGpuTimestamp(UINT IndexInFrame);

	// 記録したクエリ結果を読み取りバッファへ解決する(EndDraw内でClose前に呼ぶ).
	void ResolveGpuQueries();

	/**********************************************************
	* @brief     : 完了済みフレームのタイムスタンプ差分をミリ秒で取得する.
	*            : 負値はGpuTiming定数で状態を返す. 0msは有効な計測値.
	* @param[in] : StartIndexInFrame 開始インデックス(0〜MaxGpuTimestamps-1).
	* @param[in] : EndIndexInFrame   終了インデックス(0〜MaxGpuTimestamps-1).
	* @return    : 経過時間(ms)、または状態を示す負値.
	**********************************************************/
	float ReadGpuMilliseconds(UINT StartIndexInFrame, UINT EndIndexInFrame) const;

private:
	// FenceがTargetValueへ到達するまで待つ(BeginDraw/WaitForGPU/UploadBufferSync共通).
	// INFINITEで待つとGPUデバイスロスト(ドライバクラッシュ/TDR等)時に二度とシグナルされず
	// 無応答のまま永久ハングするため、タイムアウト付きで待ち、超過時はデバイスロストを疑って
	// GetDeviceRemovedReason()を確認する. 実際にロストしていればクラッシュダンプを残して終了し、
	// 単に重いだけ(ロストしていない)なら待ち直す.
	/**********************************************************
	* @brief     : FenceがTargetValueへ到達するまで待機する. デバイスロスト時は終了する.
	* @param[in] : Fence       監視するフェンス.
	* @param[in] : Event       完了通知用イベントハンドル.
	* @param[in] : TargetValue 待機する目標フェンス値.
	**********************************************************/
	void WaitFenceOrTerminateOnDeviceLoss(ID3D12Fence* Fence, HANDLE Event, UINT64 TargetValue);

	// メインスレッド側のコマンドリスト数(0=前半/1=後半/2=終端PRESENT遷移専用.
	// 前半と後半に分けることで、並列記録したリストを1つのExecuteCommandLists()内に
	// 順序ごと挟み込めるようにする. 詳細はRenderBatchOrder::Build()参照).
	static constexpr UINT MainListCount = RenderBatchOrder::MainFinal + 1;

	// 並列記録スロット数(運用: 0=Player/1=Boss/2=コライダー. 最終スロットは後半リストより後ろで実行).
	static constexpr UINT ParallelRecordSlotCount = 3;

	// 現在アクティブなメインリストの記録先を返す(内部用. GetCommandList()の実体).
	ID3D12GraphicsCommandList* CurrentMainCmdList();

	// DXGIの生成.
	void CreateDXGIFactory(MyComPtr<IDXGIFactory6>& DxgiFactory);

	// コマンド類の生成(メイン3本+並列スロット数ぶんのアロケータ/リスト).
	void CreateCommandObject(
		MyComPtr<ID3D12CommandQueue>&		CmdQueue);

	// スワップチェーンの作成.
	void CreateSwapChain(MyComPtr<IDXGISwapChain4>& SwapChain);

	/**********************************************************
	* @brief      : レンダーターゲットビューとバックバッファを作成する.
	* @param[out] : RenderTargetViewHeap 作成先のRTVヒープ.
	* @param[out] : BackBuffer           作成先のバックバッファ配列.
	**********************************************************/
	void CreateRenderTarget(
		MyComPtr<ID3D12DescriptorHeap>&			RenderTargetViewHeap,
		std::vector<MyComPtr<ID3D12Resource>>&	BackBuffer);

	/**********************************************************
	* @brief      : 深度バッファとDSV/SRVヒープを作成する.
	* @param[out] : DepthBuffer  作成先の深度バッファ.
	* @param[out] : DepthHeap    作成先のDSVヒープ.
	* @param[out] : DepthSRVHeap 作成先のSRVヒープ.
	**********************************************************/
	void CreateDepthDesc(
		MyComPtr<ID3D12Resource>&		DepthBuffer,
		MyComPtr<ID3D12DescriptorHeap>&	DepthHeap,
		MyComPtr<ID3D12DescriptorHeap>&	DepthSRVHeap);

	/**********************************************************
	* @brief     : 指定されたビューのカメラと共通の光源を書き込む.
	* @param[out]: Data 描画に使う定数バッファ.
	* @param[in] : View ビュー行列.
	* @param[in] : Proj 射影行列.
	* @param[in] : Eye  ワールド座標での視点位置.
	**********************************************************/
	void WriteSceneConstants(SceneData& Data, const DirectX::XMMATRIX& View,
		const DirectX::XMMATRIX& Proj, const DirectX::XMFLOAT3& Eye) const noexcept;

	// シーンビューの作成.
	void CreateSceneDesc();

	// フェンスの作成.
	void CreateFence(MyComPtr<ID3D12Fence>& Fence);

	/**********************************************************
	* @brief     : ゲームビューのカラーバッファとビューを作り直す.
	* @param[in] : Width  描画幅(px).
	* @param[in] : Height 描画高さ(px).
	**********************************************************/
	void ResizeSceneColorTarget(UINT Width, UINT Height);

	/**********************************************************
	* @brief     : 編集ビューのカラーバッファ、深度バッファとビューを作り直す.
	* @param[in] : Width  描画幅(px).
	* @param[in] : Height 描画高さ(px).
	**********************************************************/
	void ResizeEditorSceneColorTarget(UINT Width, UINT Height);

	/**********************************************************
	* @brief     : カラーバッファと各ビュー専用のSRVを作成.
	* @param[in] : Width    描画幅.
	* @param[in] : Height   描画高さ.
	* @param[in] : IsEditor 編集ビューを作成する場合はtrue.
	**********************************************************/
	void CreateSceneColorResources(UINT Width, UINT Height, bool IsEditor);

	/**********************************************************
	* @brief     : 編集ビューの深度バッファとDSVをカラーと同じサイズに作り直す.
	* @param[in] : Width  描画幅(px).
	* @param[in] : Height 描画高さ(px).
	**********************************************************/
	void ResizeEditorDepthTarget(UINT Width, UINT Height);



private:
	// 検索文字列を含むアダプターを返す.
	IDXGIAdapter* FindAdapter(std::wstring FindWord);

	// デバッグレイヤーを有効化する.
	void EnableDebuglayer();

	/**********************************************************
	* @brief     : テクスチャ名からテクスチャバッファを作成し、中身をコピーする.
	* @param[in] : Texpath  ファイルパス.
	* @param[in] : Prepared デコード済みCPUデータ(あればデコードを省略).
	* @return    : MyComPtr<ID3D12Resource> 作成したリソース.
	**********************************************************/
	MyComPtr<ID3D12Resource> CreateTextureFromFile(const char* Texpath, const CpuTextureData* Prepared = nullptr);
	static std::wstring MakeTextureCacheKey(const char* Path);

	// テクスチャロードテーブルの作成.
	void CreateTextureLoadTable();

	// GPUタイムスタンプクエリ用のヒープと読み取りバッファを作成する.
	void CreateGpuQueryResources();

private:
	std::unique_ptr<class FrameRewind> m_upFrameRewind; // 巻き戻り演出用リングバッファ・逆再生の実体.
	HWND m_hWnd;	// ウィンドウハンドル.

	// DXGI.
	MyComPtr<IDXGIFactory6>					m_pDxgiFactory;			// ディスプレイに出力するためのAPI.
	MyComPtr<IDXGISwapChain4>				m_pSwapChain;			// スワップチェーン.
	DXGI_SWAP_CHAIN_DESC1                   m_SwapChainDesc;		// スワップチェーンのディスクリプション.

	// DirectX12.
	MyComPtr<ID3D12Device>					m_pDevice12;			// DirectX12のデバイスコンテキスト.
	MyComPtr<ID3D12CommandAllocator>		m_pCmdAllocators[FrameBufferCount][MainListCount]; // メイン用アロケータ(フレーム×リスト. 命令をためておくメモリ領域).
	MyComPtr<ID3D12GraphicsCommandList>		m_pCmdLists[MainListCount];	// メイン用コマンドリスト(前半/後半/終端).
	UINT									m_ActiveMainListIndex;	// 現在のメイン記録先インデックス(BeginDraw()で0へ戻る).
	bool									m_bMainListClosed[MainListCount]; // 各メインリストのClose済みフラグ(EndDraw()で未Close分を閉じるため).
	MyComPtr<ID3D12CommandAllocator>		m_pParallelCmdAllocators[FrameBufferCount][ParallelRecordSlotCount]; // 並列記録用アロケータ(フレーム×スロット. メインと同じフェンス管理で使い回す).
	MyComPtr<ID3D12GraphicsCommandList>		m_pParallelCmdLists[ParallelRecordSlotCount]; // 並列記録用コマンドリスト(ワーカースレッド1本につき1つ).
	bool									m_bParallelSlotClosed[ParallelRecordSlotCount]; // 並列スロットのClose済みフラグ(EndDraw()のバッチ組み立てに使う).
	MyComPtr<ID3D12CommandQueue>			m_pCmdQueue;			// コマンドキュー.
	MyComPtr<ID3D12CommandQueue>			m_cpComputeQueue;		// 非同期コンピュートキュー(Async Compute).
	MyComPtr<ID3D12Fence>					m_pComputeFence;		// グラフィックス⇔コンピュート同期フェンス.
	UINT64									m_ComputeFenceValue; // コンピュートフェンスの現在値.
	std::unique_ptr<AsyncComputeDemo> m_upAsyncComputeDemo; // このデバイスで作成した計算デモ.
	UINT									m_FrameIndex;			// 現在描画中のバックバッファのインデックス(BeginDraw()で設定).
	bool									m_bUseOffscreenScene; // BeginDraw()に渡された描画先モード(RestoreMainRenderTargets()用).

	// レンダーターゲット.
	MyComPtr<ID3D12DescriptorHeap>			m_pRenderTargetViewHeap;// レンダーターゲットビュー.
	std::vector<MyComPtr<ID3D12Resource>>	m_pBackBuffer;			// バックバッファ.

	// 深度バッファ.
	MyComPtr<ID3D12Resource>				m_pDepthBuffer;			// 深度バッファ.
	MyComPtr<ID3D12DescriptorHeap>			m_pDepthHeap;			// 深度ステンシルビュー.
	MyComPtr<ID3D12DescriptorHeap>			m_pDepthSRVHeap;		// 深度ステンシルビューのデスクリプタヒープ.
	D3D12_CLEAR_VALUE						m_DepthClearValue;		// 深度のクリア値.

	// オフスクリーンのシーンカラーバッファ(Scene Viewパネル表示用. 3DシーンはここへBeginDraw()で描く).
	MyComPtr<ID3D12Resource>				m_pSceneColorBuffer;
	MyComPtr<ID3D12DescriptorHeap>			m_pSceneColorRTVHeap;	// ↑専用のRTVヒープ(1ディスクリプタ).
	ImGuiManager*							m_pImGuiManagerForSceneSrv;	// シーンテクスチャSRVの再作成先.
	UINT								m_SceneColorWidth;
	UINT								m_SceneColorHeight;
	bool								m_SceneColorResizeRequested;
	UINT								m_SceneColorRequestedWidth;
	UINT								m_SceneColorRequestedHeight;

	// エディターScene View用の2系統目オフスクリーン(1系統目と同型. 深度は2パス目専用に別用意する.
	// 同一フレームで連続描画するため使い回すとカメラの違う2つの絵の深度が混ざる).
	MyComPtr<ID3D12Resource>				m_pEditorSceneColorBuffer;
	MyComPtr<ID3D12DescriptorHeap>			m_pEditorSceneColorRTVHeap;	// ↑専用のRTVヒープ(1ディスクリプタ).
	MyComPtr<ID3D12Resource>				m_pEditorDepthBuffer;			// 2パス目専用の深度バッファ.
	MyComPtr<ID3D12DescriptorHeap>			m_pEditorDepthHeap;			// ↑専用のDSVヒープ(1ディスクリプタ).
	ImGuiManager*							m_pImGuiManagerForEditorSrv;	// エディターテクスチャSRVの再作成先.
	UINT								m_EditorSceneColorWidth;
	UINT								m_EditorSceneColorHeight;
	bool								m_EditorSceneColorResizeRequested;
	UINT								m_EditorSceneColorRequestedWidth;
	UINT								m_EditorSceneColorRequestedHeight;

	// シーンを構成するバッファまわり(FrameBufferCount分スロットを持つ. CPUがUpdateSceneBuffer()で
	// 次フレーム分を書き込む間、GPUが前フレーム分を読み終えていない競合を避けるため単一バッファにしない).
	MyComPtr<ID3D12Resource>				m_pSceneConstBuff[FrameBufferCount];	// シーン定数バッファのリソース.
	SceneData*								m_pMappedSceneData[FrameBufferCount];	// シーン定数バッファのCPU側マップ済みポインタ.

	// エディターScene Viewの2パス目用(view/proj/eyeのみ毎フレーム書き換える. ライトは1系統目と同値を写す).
	MyComPtr<ID3D12Resource>				m_pEditorSceneConstBuff[FrameBufferCount];	// 2系統目のシーン定数バッファ.
	SceneData*								m_pEditorMappedSceneData[FrameBufferCount];	// ↑のCPU側マップ済みポインタ.
	bool									m_bDrawingEditorPass;	// 2パス目記録中か(定数バッファ取得先の切替用).

	// SetCamera()で設定される現在のカメラ行列.
	DirectX::XMMATRIX						m_ViewMatrix;
	DirectX::XMMATRIX						m_ProjMatrix;
	DirectX::XMFLOAT3						m_EyePosition;

	// SetLight()で設定される平行光源(UpdateSceneBuffer()でSceneDataへ書き込む).
	DirectX::XMMATRIX						m_LightViewMatrix;
	DirectX::XMMATRIX						m_LightProjMatrix;
	DirectX::XMFLOAT4						m_LightDirection;
	DirectX::XMFLOAT4						m_LightColor;

	// フェンス類.
	MyComPtr<ID3D12Fence>					m_pFence;				// 処理待ち柵.
	UINT64									m_FenceValue;			// 処理カウンター.
	HANDLE									m_hFenceEvent;			// フェンスイベントハンドル.
	HANDLE									m_hFrameLatencyWaitable;	// フレームレイテンシ待機オブジェクト(比較用. 無効時はnull).
	UINT64									m_FrameFenceValues[FrameBufferCount]; // 各アロケータスロットについて「ここまで完了していれば再利用してよい」フェンス値.

	// 描画周りの設定.
	MyComPtr<ID3D12PipelineState>			m_pPipelineState;		// パイプライン.
	MyComPtr<ID3D12RootSignature>			m_pRootSignature;		// ルートシグネチャ.
	std::unique_ptr<D3D12_VIEWPORT>			m_pViewport;			// ビューポート.
	std::unique_ptr<D3D12_RECT>				m_pScissorRect;			// シザー矩形.
	std::unique_ptr<D3D12_VIEWPORT>			m_pSceneColorViewport;		// オフスクリーン用ビューポート.
	std::unique_ptr<D3D12_RECT>				m_pSceneColorScissorRect;		// オフスクリーン用シザー矩形.
	std::unique_ptr<D3D12_VIEWPORT>			m_pEditorSceneColorViewport;	// エディター用オフスクリーンのビューポート.
	std::unique_ptr<D3D12_RECT>				m_pEditorSceneColorScissorRect;	// エディター用オフスクリーンのシザー矩形.

	using LoadLambda_t = std::function<HRESULT(const std::wstring& Path, DirectX::TexMetadata*, DirectX::ScratchImage&)>;
	std::map<std::string, LoadLambda_t>		m_LoadLambdaTable;

	// 同じ画像の相対パス表記をまとめる. 作業ディレクトリはシーン中に変更しない.
	std::map<std::wstring, MyComPtr<ID3D12Resource>> m_ResourceTable;
	// リソース表の要素を参照する(非所有). リソース表より先に破棄する.
	std::map<std::string, const MyComPtr<ID3D12Resource>*, std::less<>> m_TexturePathAliases;
	TextureCacheStats m_TextureCacheStats;

	// GPUタイムスタンプクエリ(簡易プロファイラ用).
	MyComPtr<ID3D12QueryHeap>	m_pGpuQueryHeap;     // タイムスタンプクエリヒープ(バックバッファ数xスロット分).
	MyComPtr<ID3D12Resource>	m_pGpuQueryReadback; // 解決結果の読み取りバッファ(マップ済み).
	std::uint64_t*				m_pMappedGpuQueries; // マップ済み読み取りポインタ.
	std::uint64_t				m_GpuTimestampFrequency;   // キューのタイムスタンプ周波数(Hz).
	UINT m_GpuTimestampMask;
	UINT m_GpuDuplicateTimestampMask;
	UINT m_ResolvedGpuTimestampMasks[FrameBufferCount];
	UINT m_ResolvedGpuDuplicateMasks[FrameBufferCount];

};
