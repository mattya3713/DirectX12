#include "ImGuiManager.h"

#include <cstdio>
#include <cstring>
#include <type_traits>
#include <unordered_map>

#include "ImGui/imgui_impl_win32.h"
#include "ImGui/imgui_impl_dx12.h"

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "99_Utility/Profiling/Profiler.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

// imgui_impl_win32.hはWindows.hへの依存を避けるため、WndProcHandlerの宣言を#if 0で無効化している.
// 実体はimgui_impl_win32.cppにあるため、ここで手動宣言してから呼び出す(公式ヘッダーのコメントに従った書き方).
extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam);

namespace
{
	// 使用する日本語フォント.
	constexpr char FONT_FILE_PATH[] = "Data\\Font\\NotoSansJP-SemiBold.ttf";
	constexpr float FONT_SIZE = 18.0f;

	// 実行時文字コード(ANSI. このプロジェクトは/utf-8未設定のためCP932相当)のconst char*をUTF-8へ変換する.
	// ImGuiはconst char*をUTF-8前提で解釈するため、ラッパー関数のLabel引数はここを通してから渡す.
	// 呼び出し側は素の日本語リテラルをそのまま書けばよく、IMGUI_JPマクロで包む必要はなくなる.
	std::string ToUtf8(const char* AnsiText)
	{
		// 変換できない場合は長さ0が返るため、空文字で表示を続ける.
		const int wide_len = MultiByteToWideChar(CP_ACP, 0, AnsiText, -1, nullptr, 0);
		if (wide_len <= 0) { return {}; }
		std::wstring wide_text(static_cast<size_t>(wide_len), L'\0');
		MultiByteToWideChar(CP_ACP, 0, AnsiText, -1, wide_text.data(), wide_len);

		const int utf8_len = WideCharToMultiByte(CP_UTF8, 0, wide_text.c_str(), -1, nullptr, 0, nullptr, nullptr);
		if (utf8_len <= 0) { return {}; }
		std::string utf8_text(static_cast<size_t>(utf8_len), '\0');
		WideCharToMultiByte(CP_UTF8, 0, wide_text.c_str(), -1, utf8_text.data(), utf8_len, nullptr, nullptr);

		utf8_text.resize(static_cast<size_t>(utf8_len) - 1); // 末尾のヌル文字分を除く.
		return utf8_text;
	}

	// ラベルは毎フレーム同じリテラルが渡されるため、変換結果をキャッシュして
	// Win32変換APIを初回1回だけに抑える(検索キーの一時文字列は毎回作る. シングルスレッド専用).
	const std::string& ToUtf8Cached(const char* AnsiText)
	{
		static std::unordered_map<std::string, std::string> cache;
		const auto it = cache.find(AnsiText);
		if (it != cache.end()) { return it->second; }
		return cache.emplace(AnsiText, ToUtf8(AnsiText)).first->second;
	}

	// 各コーダーが個別に作ったツール群を「バラバラのエディタの寄せ集め」ではなく
	// 「1つの統合エンジン」に見せるための共通テーマ. 素のStyleColorsDark()は各ツールが
	// 独自の位置に無秩序に浮かぶ印象を強めるため、閃斬のブランドカラー(刀身の紅)を
	// アクセントに据えた一貫した配色・角丸・余白へ差し替える.
	void ApplyEngineTheme()
	{
		ImGuiStyle& style = ImGui::GetStyle();

		// 角丸・余白: デフォルトの角ばった詰め込み気味の見た目より、ゆとりのある丸みで
		// 「作りかけのデバッグ画面」ではなく「製品然としたツール」の印象にする.
		style.WindowRounding    = 6.0f;
		style.ChildRounding     = 4.0f;
		style.FrameRounding     = 4.0f;
		style.PopupRounding     = 4.0f;
		style.ScrollbarRounding = 6.0f;
		style.GrabRounding      = 4.0f;
		style.TabRounding       = 4.0f;
		style.WindowPadding     = ImVec2(10.0f, 8.0f);
		style.FramePadding      = ImVec2(6.0f, 4.0f);
		style.ItemSpacing       = ImVec2(8.0f, 6.0f);
		style.WindowBorderSize  = 1.0f;
		style.PopupBorderSize   = 1.0f;
		style.SeparatorTextBorderSize = 1.0f;

		ImVec4* colors = style.Colors;

		// 背景: 主張しすぎない中立の暗色階調(ツールごとに色味がバラつかないよう全パネル共通).
		const ImVec4 bg_base     = ImVec4(0.098f, 0.098f, 0.114f, 1.00f);
		const ImVec4 bg_panel    = ImVec4(0.129f, 0.129f, 0.149f, 1.00f);
		const ImVec4 bg_elevated = ImVec4(0.161f, 0.161f, 0.184f, 1.00f);

		// アクセント: 閃斬のプレイヤーカラー(紅)を全ツール共通のブランドカラーとして統一する.
		const ImVec4 accent          = ImVec4(0.780f, 0.180f, 0.220f, 1.00f);
		const ImVec4 accent_hover    = ImVec4(0.880f, 0.260f, 0.290f, 1.00f);
		const ImVec4 accent_active   = ImVec4(0.960f, 0.320f, 0.340f, 1.00f);
		const ImVec4 accent_dim      = ImVec4(0.780f, 0.180f, 0.220f, 0.45f);

		colors[ImGuiCol_WindowBg]             = bg_base;
		colors[ImGuiCol_ChildBg]              = ImVec4(0.00f, 0.00f, 0.00f, 0.00f);
		colors[ImGuiCol_PopupBg]              = bg_panel;
		colors[ImGuiCol_Border]               = ImVec4(0.239f, 0.239f, 0.267f, 0.60f);
		colors[ImGuiCol_FrameBg]              = bg_panel;
		colors[ImGuiCol_FrameBgHovered]       = bg_elevated;
		colors[ImGuiCol_FrameBgActive]        = bg_elevated;
		colors[ImGuiCol_TitleBg]              = bg_panel;
		colors[ImGuiCol_TitleBgActive]        = accent_dim;
		colors[ImGuiCol_TitleBgCollapsed]     = bg_panel;
		colors[ImGuiCol_MenuBarBg]            = bg_panel;
		colors[ImGuiCol_ScrollbarBg]          = bg_base;
		colors[ImGuiCol_ScrollbarGrab]        = ImVec4(0.302f, 0.302f, 0.333f, 1.00f);
		colors[ImGuiCol_ScrollbarGrabHovered] = accent_hover;
		colors[ImGuiCol_ScrollbarGrabActive]  = accent_active;
		colors[ImGuiCol_CheckMark]            = accent_active;
		colors[ImGuiCol_SliderGrab]           = accent;
		colors[ImGuiCol_SliderGrabActive]     = accent_active;
		colors[ImGuiCol_Button]               = bg_elevated;
		colors[ImGuiCol_ButtonHovered]        = accent_hover;
		colors[ImGuiCol_ButtonActive]         = accent_active;
		colors[ImGuiCol_Header]               = accent_dim;
		colors[ImGuiCol_HeaderHovered]        = accent_hover;
		colors[ImGuiCol_HeaderActive]         = accent_active;
		colors[ImGuiCol_Separator]            = ImVec4(0.239f, 0.239f, 0.267f, 0.80f);
		colors[ImGuiCol_SeparatorHovered]     = accent_hover;
		colors[ImGuiCol_SeparatorActive]      = accent_active;
		colors[ImGuiCol_ResizeGrip]           = accent_dim;
		colors[ImGuiCol_ResizeGripHovered]    = accent_hover;
		colors[ImGuiCol_ResizeGripActive]     = accent_active;
		colors[ImGuiCol_Tab]                  = bg_panel;
		colors[ImGuiCol_TabHovered]           = accent_hover;
		colors[ImGuiCol_TabActive]            = accent_dim;
		colors[ImGuiCol_TabUnfocused]         = bg_panel;
		colors[ImGuiCol_TabUnfocusedActive]   = bg_elevated;
		colors[ImGuiCol_DockingPreview]       = accent_dim;
		colors[ImGuiCol_DockingEmptyBg]       = bg_base;
		colors[ImGuiCol_PlotLines]            = accent;
		colors[ImGuiCol_PlotLinesHovered]     = accent_hover;
		colors[ImGuiCol_PlotHistogram]        = accent;
		colors[ImGuiCol_PlotHistogramHovered] = accent_hover;
		colors[ImGuiCol_TextSelectedBg]       = accent_dim;
		colors[ImGuiCol_NavHighlight]         = accent_active;
	}
}

ImGuiManager::ImGuiManager()
	: m_pDx12         { nullptr }
	, m_cpSrvHeap     {}
	, m_IsInitialized { false }
{
}

// 解放はDirectX12より先に行う必要があるため、所有者がShutdown()を呼ぶ.
ImGuiManager::~ImGuiManager()
{
}

// コンテキスト・Win32・DX12バックエンドを順に作る. 途中で失敗したら作った分だけ戻す.
HRESULT ImGuiManager::Init(HWND hWnd, DirectX12& Dx12)
{
	if (!CreateSrvHeap(Dx12)) { return E_FAIL; }
	m_pDx12 = &Dx12;

	ImGui::CreateContext();

	bool is_win32_ready = false;
	bool is_dx12_ready  = false;

	// Shutdown()はini保存を伴うため、ここでは初期化済みのものだけを逆順に巻き戻す.
	const auto rollback = [&]()
	{
		if (is_dx12_ready)  { ImGui_ImplDX12_Shutdown(); }
		if (is_win32_ready) { ImGui_ImplWin32_Shutdown(); }
		ImGui::DestroyContext();
		m_cpSrvHeap.Reset();
		m_pDx12 = nullptr;
		return E_FAIL;
	};

	ImGuiIO& io = ImGui::GetIO();
	io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

	// 日本語フォントを読み込む(見つからない場合はデフォルトフォントのまま続行する).
	io.Fonts->AddFontFromFileTTF(FONT_FILE_PATH, FONT_SIZE, nullptr, io.Fonts->GetGlyphRangesJapanese());

	ImGui::StyleColorsDark();
	ApplyEngineTheme();

	if (ImGui_ImplWin32_Init(hWnd) == false) { return rollback(); }
	is_win32_ready = true;

	auto device = Dx12.GetDevice();
	ID3D12Resource* p_back_buffer = Dx12.GetBackBuffer(0);
	if (p_back_buffer == nullptr) { return rollback(); }
	is_dx12_ready = ImGui_ImplDX12_Init(
		device.Get(),
		FRAME_COUNT,
		p_back_buffer->GetDesc().Format,
		m_cpSrvHeap.Get(),
		m_cpSrvHeap->GetCPUDescriptorHandleForHeapStart(),
		m_cpSrvHeap->GetGPUDescriptorHandleForHeapStart());

	if (!is_dx12_ready) { return rollback(); }

	// 初回描画の準備をゲームループ前に済ませる.
	char prewarm_env[2] = {};
	const DWORD prewarm_len = GetEnvironmentVariableA("SENZAN_IMGUI_PREWARM_COMPARE", prewarm_env, static_cast<DWORD>(sizeof(prewarm_env)));
	const bool is_prewarm = (prewarm_len == 0 || (prewarm_len == 1 && prewarm_env[0] == '1'));
	if (prewarm_len >= static_cast<DWORD>(sizeof(prewarm_env)))
	{
		OutputDebugStringA("SENZAN_IMGUI_PREWARM_COMPARE is too long; prewarm disabled.\n");
	}
	else if (prewarm_len == 1 && prewarm_env[0] != '1' && prewarm_env[0] != '0')
	{
		OutputDebugStringA("SENZAN_IMGUI_PREWARM_COMPARE must be 0 or 1; prewarm disabled.\n");
	}

	if (is_prewarm && !ImGui_ImplDX12_CreateDeviceObjects()) { return rollback(); }

	m_IsInitialized = true;
	return S_OK;
}

// ini保存の後、バックエンドとコンテキストを作成と逆順に破棄する.
void ImGuiManager::Shutdown()
{
	if (!m_IsInitialized) { return; }

	// パネルの開閉・ドッキング配置を次回起動へ引き継ぐ(既定で約5秒おきに自動保存
	// されるが、それより早く終了した場合の取りこぼしを防ぐため明示的にも保存する.
	// 保存先はio.IniFilename(このプロジェクトではimgui.rul. imgui.cpp内で
	// "imgui.ini"から変更済み. 誤って削除しないよう注意).
	ImGui::SaveIniSettingsToDisk(ImGui::GetIO().IniFilename);

	ImGui_ImplDX12_Shutdown();
	ImGui_ImplWin32_Shutdown();
	ImGui::DestroyContext();

	m_cpSrvHeap.Reset();
	m_IsInitialized = false;
}

// 各バックエンドとImGui本体のフレームを開始する.
void ImGuiManager::NewFrame()
{
	ImGuiManager* p_instance = ServiceLocator::Get<ImGuiManager>();
	if (!p_instance || !p_instance->m_IsInitialized) { return; }

	{
		Profiler::TraceScope scope(Profiler::eTraceStage::ImGuiDx12NewFrame);
		ImGui_ImplDX12_NewFrame();
	}
	{
		Profiler::TraceScope scope(Profiler::eTraceStage::ImGuiWin32NewFrame);
		ImGui_ImplWin32_NewFrame();
	}
	{
		Profiler::TraceScope scope(Profiler::eTraceStage::ImGuiCoreNewFrame);
		ImGui::NewFrame();
	}
}

// ImGuiのヒープをバインドして描画データを積む.
void ImGuiManager::Render()
{
	ImGuiManager* p_instance = ServiceLocator::Get<ImGuiManager>();
	if (!p_instance || !p_instance->m_IsInitialized) { return; }

	ImGui::Render();

	auto cmd_list = p_instance->m_pDx12->GetCommandList();

	ID3D12DescriptorHeap* heaps[] = { p_instance->m_cpSrvHeap.Get() };
	cmd_list->SetDescriptorHeaps(1, heaps);

	ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), cmd_list.Get());
}

// 初期化済みならWin32バックエンドへ渡す.
LRESULT ImGuiManager::WndProcHandler(HWND hWnd, UINT Msg, WPARAM wParam, LPARAM lParam)
{
	ImGuiManager* p_instance = ServiceLocator::Get<ImGuiManager>();
	if (!p_instance || !p_instance->m_IsInitialized) { return 0; }

	return ImGui_ImplWin32_WndProcHandler(hWnd, Msg, wParam, lParam);
}

// テキスト表示.
void ImGuiManager::Text(const char* InText)
{
	const std::string& utf8_text = ToUtf8Cached(InText);
	ImGui::Text("%s", utf8_text.c_str());
}

// スライダー表示.
template<typename T>
void ImGuiManager::Slider(const char* Label, T& Value, T ValueMin, T ValueMax, bool IsLabel)
{
	const std::string& utf8_label = ToUtf8Cached(Label);

	if (IsLabel)
	{
		ImGui::Text("%s", utf8_label.c_str());
		ImGui::SameLine(SAME_LINE_OFFSET);
	}

	const std::string new_label = "##" + utf8_label;

	if constexpr (std::is_same_v<T, int>)
	{
		ImGui::SliderInt(new_label.c_str(), &Value, ValueMin, ValueMax);
	}
	else if constexpr (std::is_same_v<T, float>)
	{
		ImGui::SliderFloat(new_label.c_str(), &Value, ValueMin, ValueMax);
	}
}
template void ImGuiManager::Slider<int>(const char*, int&, int, int, bool);
template void ImGuiManager::Slider<float>(const char*, float&, float, float, bool);

// スライダー + クリップボードコピーボタン.
template<typename T>
void ImGuiManager::Tweak(const char* Label, T& Value, T ValueMin, T ValueMax, bool IsLabel)
{
	Slider(Label, Value, ValueMin, ValueMax, IsLabel);

	ImGui::SameLine();

	const std::string button_id = "Copy##" + std::string(Label);
	if (ImGui::Button(button_id.c_str()))
	{
		char buffer[64];

		// C++のリテラルとしてそのまま貼り付けられる形式にする(float型は末尾に"f"を付与).
		if constexpr (std::is_same_v<T, int>)
		{
			snprintf(buffer, sizeof(buffer), "%d", Value);
		}
		else if constexpr (std::is_same_v<T, float>)
		{
			snprintf(buffer, sizeof(buffer), "%.6ff", Value);
		}

		ImGui::SetClipboardText(buffer);
	}

	if (ImGui::IsItemHovered())
	{
		ImGui::SetTooltip("%s", ToUtf8Cached("現在の値をC++リテラルとしてコピー").c_str());
	}
}
template void ImGuiManager::Tweak<int>(const char*, int&, int, int, bool);
template void ImGuiManager::Tweak<float>(const char*, float&, float, float, bool);

// 数値入力ボックス表示.
template<typename T>
bool ImGuiManager::Input(const char* Label, T& Value, bool IsLabel, float Step, float StepFast, const char* Format)
{
	const std::string& utf8_label = ToUtf8Cached(Label);

	if (IsLabel)
	{
		ImGui::Text("%s", utf8_label.c_str());
		ImGui::SameLine(SAME_LINE_OFFSET);
	}

	const std::string new_label = "##" + utf8_label;

	if constexpr (std::is_same_v<T, int>)
	{
		return ImGui::InputInt(new_label.c_str(), &Value, static_cast<int>(Step), static_cast<int>(StepFast));
	}
	else if constexpr (std::is_same_v<T, float>)
	{
		return ImGui::InputFloat(new_label.c_str(), &Value, Step, StepFast, Format);
	}
	else if constexpr (std::is_same_v<T, std::string>)
	{
		char buffer[256];
		// 入らない分は切り詰める(既定のstrncpy_sは範囲外で不正パラメータ扱いになる).
		strncpy_s(buffer, Value.c_str(), _TRUNCATE);

		if (ImGui::InputText(new_label.c_str(), buffer, sizeof(buffer)))
		{
			Value = buffer;
			return true;
		}
		return false;
	}
	else
	{
		return false;
	}
}
template bool ImGuiManager::Input<int>(const char*, int&, bool, float, float, const char*);
template bool ImGuiManager::Input<float>(const char*, float&, bool, float, float, const char*);
template bool ImGuiManager::Input<std::string>(const char*, std::string&, bool, float, float, const char*);

// チェックボックス表示.
bool ImGuiManager::CheckBox(const char* Label, bool& Flag, bool IsLabel)
{
	const std::string& utf8_label = ToUtf8Cached(Label);

	if (IsLabel)
	{
		ImGui::Text("%s", utf8_label.c_str());
		ImGui::SameLine(SAME_LINE_OFFSET);
	}

	const std::string new_label = "##" + utf8_label;
	return ImGui::Checkbox(new_label.c_str(), &Flag);
}

// コンボボックス表示.
std::string ImGuiManager::Combo(const char* Label, std::string& NowItem, const std::vector<std::string>& List, bool IsLabel, float Space)
{
	const int list_size = static_cast<int>(List.size());
	int select_index = 0;

	for (int i = 0; i < list_size; ++i)
	{
		if (List[i] == NowItem)
		{
			select_index = i;
			break;
		}
	}

	if (IsLabel)
	{
		ImGui::Text("%s", ToUtf8Cached(Label).c_str());
		ImGui::SameLine(Space);
	}

	const std::string new_label = "##" + ToUtf8Cached(Label);
	if (ImGui::BeginCombo(new_label.c_str(), NowItem.c_str()))
	{
		for (int i = 0; i < list_size; ++i)
		{
			bool is_selected = (NowItem == List[i]);

			if (ImGui::Selectable(List[i].c_str(), is_selected))
			{
				select_index = i;
			}

			if (is_selected)
			{
				ImGui::SetItemDefaultFocus();
			}
		}
		ImGui::EndCombo();
	}

	if (list_size > 0)
	{
		NowItem = List[select_index];
	}
	return NowItem;
}

// スロット1のCPUハンドル.
D3D12_CPU_DESCRIPTOR_HANDLE ImGuiManager::GetSceneTextureCpuHandle() const noexcept
{
	D3D12_CPU_DESCRIPTOR_HANDLE handle = m_cpSrvHeap->GetCPUDescriptorHandleForHeapStart();
	handle.ptr += m_pDx12->GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	return handle;
}

// スロット1のGPUハンドル.
D3D12_GPU_DESCRIPTOR_HANDLE ImGuiManager::GetSceneTextureGpuHandle() const noexcept
{
	D3D12_GPU_DESCRIPTOR_HANDLE handle = m_cpSrvHeap->GetGPUDescriptorHandleForHeapStart();
	handle.ptr += m_pDx12->GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
	return handle;
}

// スロット2のCPUハンドル.
D3D12_CPU_DESCRIPTOR_HANDLE ImGuiManager::GetEditorSceneTextureCpuHandle() const noexcept
{
	D3D12_CPU_DESCRIPTOR_HANDLE handle = m_cpSrvHeap->GetCPUDescriptorHandleForHeapStart();
	handle.ptr += m_pDx12->GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV) * 2;
	return handle;
}

// スロット2のGPUハンドル.
D3D12_GPU_DESCRIPTOR_HANDLE ImGuiManager::GetEditorSceneTextureGpuHandle() const noexcept
{
	D3D12_GPU_DESCRIPTOR_HANDLE handle = m_cpSrvHeap->GetGPUDescriptorHandleForHeapStart();
	handle.ptr += m_pDx12->GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV) * 2;
	return handle;
}

#if _DEBUG
// HRC表示用のCPUハンドル.
D3D12_CPU_DESCRIPTOR_HANDLE ImGuiManager::GetHrcTextureCpuHandle() const noexcept
{
	auto handle = m_cpSrvHeap->GetCPUDescriptorHandleForHeapStart();
	handle.ptr += m_pDx12->GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV) * 3;
	return handle;
}

// HRC表示用のGPUハンドル.
D3D12_GPU_DESCRIPTOR_HANDLE ImGuiManager::GetHrcTextureGpuHandle() const noexcept
{
	auto handle = m_cpSrvHeap->GetGPUDescriptorHandleForHeapStart();
	handle.ptr += m_pDx12->GetDevice()->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV) * 3;
	return handle;
}
#endif

// フォント・シーン・デバッグ用のビューを確保する.
bool ImGuiManager::CreateSrvHeap(DirectX12& Dx12)
{
	D3D12_DESCRIPTOR_HEAP_DESC heap_desc = {};
	heap_desc.Type           = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
	heap_desc.NumDescriptors = 3; // フォント・シーン・エディター.
#if _DEBUG
	++heap_desc.NumDescriptors; // HRCデモ.
#endif
	heap_desc.Flags          = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;

	auto device = Dx12.GetDevice();
	HRESULT hr = device->CreateDescriptorHeap(&heap_desc, IID_PPV_ARGS(m_cpSrvHeap.GetAddressOf()));

	return SUCCEEDED(hr);
}
