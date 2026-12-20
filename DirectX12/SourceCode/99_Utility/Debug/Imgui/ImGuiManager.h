#pragma once

#include <string>
#include <vector>
#include <Windows.h>
#include <d3d12.h>

#include "ImGui/imgui.h"
#include "99_Utility/ComPtr/ComPtr.h"

class DirectX12;

// ImGuiへ渡す日本語リテラル用マクロ.
// このプロジェクトは/utf-8を設定していないため、素の"日本語"リテラルは実行時文字コード(既定はANSI/CP932)へ
// 変換されてしまいUTF-8前提のImGuiでは文字化けする. u8プレフィックスを強制付与しUTF-8であることを保証する.
// (C++20ではu8""はchar8_t*型になるためconst char*へreinterpret_castする).
// NOTE: ImGuiManagerのラッパー関数(Text/Slider/Input/CheckBox/Combo/Tweak)はLabel引数を内部で
//       自動変換するため、このマクロは不要(素の日本語リテラルをそのまま渡してよい). 直接ImGui::を
//       呼ぶ場合(例: ImGui::Begin("日本語タイトル"))のみこのマクロで包む.
#define IMGUI_JP(str) reinterpret_cast<const char*>(u8##str)

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : ImGui統合ラッパークラス.
*            : ServiceLocator経由で利用する。
**********************************************************************************/

class ImGuiManager final
{
public:
	ImGuiManager();
	~ImGuiManager();

	// ImGuiコンテキストとSRVヒープを1つだけ持つため、コピー・ムーブしない.
	ImGuiManager(const ImGuiManager&)            = delete;
	ImGuiManager& operator=(const ImGuiManager&) = delete;
	ImGuiManager(ImGuiManager&&)                 = delete;
	ImGuiManager& operator=(ImGuiManager&&)      = delete;

	/**********************************************************
	* @brief     : 初期化する(DirectX12構築後に1度だけ呼ぶ). 失敗時は作りかけの状態を巻き戻す.
	* @param[in] : hWnd ImGuiの入力を受けるウィンドウ.
	* @param[in] : Dx12 描画に使うDirectX12(非所有).
	* @return    : 成功ならS_OK、失敗ならE_FAIL.
	**********************************************************/
	HRESULT Init(HWND hWnd, DirectX12& Dx12);

	// 解放(DirectX12破棄前に1度だけ呼ぶ).
	void Shutdown();

	// フレーム開始(毎フレーム、Update()より前に呼ぶ).
	static void NewFrame();

	// 描画コマンドを積む(BeginDraw〜EndDrawの間、他の描画がすべて終わった後に呼ぶ).
	static void Render();

	/**********************************************************
	* @brief     : Win32メッセージを転送する(MsgProcの先頭で呼ぶ).
	* @param[in] : hWnd   ウィンドウハンドル.
	* @param[in] : Msg    メッセージ.
	* @param[in] : wParam メッセージの追加情報.
	* @param[in] : lParam メッセージの追加情報.
	* @return    : ImGuiの処理結果. 未初期化なら何もせず0.
	**********************************************************/
	static LRESULT WndProcHandler(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);

public: // 値調整用ラッパー("##"でラベル表示とウィジェットIDを分離する).
	// いずれもLabel引数の日本語リテラルをそのまま渡してよい(内部でUTF-8へ自動変換する).

	// テキスト表示.
	static void Text(const char* InText);

	/**********************************************************
	* @brief         : スライダー表示(int/floatに対応).
	* @param[in]     : Label    表示ラベル兼ウィジェットID.
	* @param[in,out] : Value    調整する値.
	* @param[in]     : ValueMin 最小値.
	* @param[in]     : ValueMax 最大値.
	* @param[in]     : IsLabel  trueならラベルをウィジェットの左に表示する.
	**********************************************************/
	template<typename T>
	static void Slider(const char* Label, T& Value, T ValueMin, T ValueMax, bool IsLabel = true);

	/**********************************************************
	* @brief         : スライダー + 現在値をC++リテラル文字列としてクリップボードにコピーするボタン.
	*                : 調整した値をソースコードの初期値に貼り戻す用途(int/floatに対応).
	* @param[in]     : Label    表示ラベル兼ウィジェットID.
	* @param[in,out] : Value    調整する値.
	* @param[in]     : ValueMin 最小値.
	* @param[in]     : ValueMax 最大値.
	* @param[in]     : IsLabel  trueならラベルをウィジェットの左に表示する.
	**********************************************************/
	template<typename T>
	static void Tweak(const char* Label, T& Value, T ValueMin, T ValueMax, bool IsLabel = true);

	/**********************************************************
	* @brief         : 数値入力ボックス表示(int/float/std::stringに対応).
	* @param[in]     : Label    表示ラベル兼ウィジェットID.
	* @param[in,out] : Value    入力する値(std::stringは255バイトまで編集できる).
	* @param[in]     : IsLabel  trueならラベルをウィジェットの左に表示する.
	* @param[in]     : Step     +-ボタンの増減量(0で非表示. intは切り捨て).
	* @param[in]     : StepFast Ctrl併用時の増減量.
	* @param[in]     : Format   floatの表示書式.
	* @return        : 値が変化したらtrue.
	**********************************************************/
	template<typename T>
	static bool Input(const char* Label, T& Value, bool IsLabel = true, float Step = 0.0f, float StepFast = 0.0f, const char* Format = "%.3f");

	/**********************************************************
	* @brief         : チェックボックス表示.
	* @param[in]     : Label   表示ラベル兼ウィジェットID.
	* @param[in,out] : Flag    切り替える値.
	* @param[in]     : IsLabel trueならラベルをウィジェットの左に表示する.
	* @return        : 値が変化したらtrue.
	**********************************************************/
	static bool CheckBox(const char* Label, bool& Flag, bool IsLabel = true);

	/**********************************************************
	* @brief         : コンボボックス表示. NowItemが一覧に無ければ先頭の項目へ置き換える.
	* @param[in]     : Label      表示ラベル兼ウィジェットID.
	* @param[in,out] : NowItem    選択中の項目名.
	* @param[in]     : List       選択肢.
	* @param[in]     : IsLabel    trueならラベルをウィジェットの左に表示する.
	* @param[in]     : Space      ラベルとウィジェットの横位置.
	* @return        : 選択中の項目名.
	**********************************************************/
	static std::string Combo(const char* Label, std::string& NowItem, const std::vector<std::string>& List, bool IsLabel = false, float Space = 100.0f);

public:
	// オフスクリーンシーンテクスチャ用ディスクリプタ(SRVヒープのスロット1. スロット0はフォント用).
	// ImGui::Image()に渡すため、DirectX12側がこのヒープへ直接SRVを作成する(ImGui_ImplDX12_Init時に
	// 渡した1つのヒープしか描画時にバインドされないため、別ヒープを作っても使えない).
	// NOTE: Init()成功後にだけ呼ぶ.
	D3D12_CPU_DESCRIPTOR_HANDLE GetSceneTextureCpuHandle() const noexcept;
	D3D12_GPU_DESCRIPTOR_HANDLE GetSceneTextureGpuHandle() const noexcept;

	// エディターScene View用の2系統目テクスチャ用ディスクリプタ(SRVヒープのスロット2).
	D3D12_CPU_DESCRIPTOR_HANDLE GetEditorSceneTextureCpuHandle() const noexcept;
	D3D12_GPU_DESCRIPTOR_HANDLE GetEditorSceneTextureGpuHandle() const noexcept;

#if _DEBUG
	// HRCデモ用のテクスチャビュー(スロット3).
	D3D12_CPU_DESCRIPTOR_HANDLE GetHrcTextureCpuHandle() const noexcept;
	D3D12_GPU_DESCRIPTOR_HANDLE GetHrcTextureGpuHandle() const noexcept;
#endif

private:
	// フォントSRV用のディスクリプタヒープを作成する.
	bool CreateSrvHeap(DirectX12& Dx12);

private:
	static constexpr float SAME_LINE_OFFSET = 100.0f;	// ラベルとウィジェットを横並びにするオフセット.
	static constexpr int   FRAME_COUNT      = 2;		// バックバッファ数(DirectX12::CreateSwapChainのBufferCountと一致させること).

private:
	DirectX12*                     m_pDx12;			// 描画に使うDirectX12への非所有参照.
	MyComPtr<ID3D12DescriptorHeap> m_cpSrvHeap;		// ImGui専用のSRVディスクリプタヒープ(フォント用).
	bool                           m_IsInitialized;	// Init()が成功済みか.
};
