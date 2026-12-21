#include "Main.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "Time/GameTime.h"
#include "20_Resource/ResourceManager/MeshManager/MeshManager.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "00_Game/50_Input/KeyInput/KeyInput.h"
#include "00_Game/50_Input/Mouse/Mouse.h"
#include "00_Game/50_Input/Input.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/Debug/Imgui/DebugDockSpace.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/Debug/Imgui/DebugConsole.h"
#include "10_Ggraphic/20_Render/PostProcess/PostProcessPipeline.h"
#include "10_Ggraphic/20_Render/Sprite/TextRenderer.h"
#include "20_Resource/Font/FontLoader.h"
#include "20_Resource/Font/FontRegistry.h"
#include "99_Utility/Debug/Imgui/GameView.h"
#include "99_Utility/Sound/SoundManager.h"
#include "99_Utility/Profiling/Profiler.h"
#include "00_Game/40_Collision/CollisionDetector.h"
#include "00_Game/60_Combat/CombatCoordinator.h"
#include "00_Game/60_Combat/CombatEvents.h"
#include "99_Utility/Event/EventBus.h"
#if _DEBUG
#include "99_Utility/DebugBridge/DebugBridgeServer.h"
#include "00_Game/00_Scene/Ex_Test/MotionCompare/GameplayReplayScene.h"
#endif
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/00_Scene/SceneManager.h"
#if _DEBUG
#include "10_Ggraphic/20_Render/Debug/DebugColliderRenderer.h"
#endif

#ifdef _DEBUG
#include <crtdbg.h>
#include <fstream>
#include <filesystem>
#include <vector>
#include <string>
#include <stdexcept>
#include <d3d12sdklayers.h>
#endif

// ウィンドウを画面中央で起動を有効にする.
#define ENABLE_WINDOWS_CENTERING

const TCHAR WND_TITLE[] = _T("DirectX12");
const TCHAR APP_NAME[]  = _T("DirectX12");

// 初期化.
Main::Main()
	: m_hWnd                    { nullptr }
	, m_pDx12                   { nullptr }
	, m_IsGraphicsReady         { false }
	, m_upCameraManager         { nullptr }
	, m_upGameTime              { nullptr }
	, m_upMeshManager           { nullptr }
	, m_upKeyInput              { nullptr }
	, m_upMouse                 { nullptr }
	, m_upInput                 { nullptr }
	, m_upVirtualPad            { nullptr }
	, m_upImGuiManager          { nullptr }
	, m_upDebugLog              { nullptr }
	, m_upSceneManager          { nullptr }
	, m_upPostProcess           { nullptr }
	, m_upSoundManager          { nullptr }
	, m_upCollisionDetector     { nullptr }
	, m_upCombatCoordinator     { nullptr }
	, m_upEventBus              { nullptr }
#if _DEBUG
	, m_upDebugBridgeServer     { nullptr }
	, m_upDebugColliderRenderer { nullptr }
#endif
{
}

// 終了.
Main::~Main() = default;

// 構築処理.
HRESULT Main::Create()
{
    // ゲーム全体の時間.
    m_upGameTime = std::make_unique<GameTime>();
    ServiceLocator::Provide<GameTime>(m_upGameTime.get());

    // メッシュ生成.
    m_upMeshManager = std::make_unique<MeshManager>();
    ServiceLocator::Provide<MeshManager>(m_upMeshManager.get());

	// 入力系の構築.
    m_upKeyInput = std::make_unique<KeyInput>();
    ServiceLocator::Provide<KeyInput>(m_upKeyInput.get());
    
	// マウス入力の構築.
    m_upMouse = std::make_unique<Mouse>();
    ServiceLocator::Provide<Mouse>(m_upMouse.get());

	// 入力ラッパーの構築(キーボード/マウス/コントローラー).
    m_upInput = std::make_unique<Input>();
    ServiceLocator::Provide<Input>(m_upInput.get());
    Input::SethWnd(m_hWnd);

	// 仮想パッドの構築(アクションマッピング).
    m_upVirtualPad = std::make_unique<VirtualPad>();
    ServiceLocator::Provide<VirtualPad>(m_upVirtualPad.get());
    m_upVirtualPad->SetupDefaultBindings();

	// DirectX12の構築.
    m_pDx12 = std::make_shared<DirectX12>();
    if (!m_pDx12->Create(m_hWnd)) {
        _ASSERT_EXPR(false, _T("DirectX12の初期化に失敗しました"));
        return E_FAIL;
    }
    m_IsGraphicsReady = true;
    ServiceLocator::Provide<DirectX12>(m_pDx12.get());

#if _DEBUG
    // 当たり判定コライダーのワイヤーフレーム描画(Debugビルドのみ. Character/Playerが毎フレーム利用する).
    m_upDebugColliderRenderer = std::make_unique<DebugColliderRenderer>(*m_pDx12);
    ServiceLocator::Provide<DebugColliderRenderer>(m_upDebugColliderRenderer.get());
#endif

    // ImGuiの構築・登録(DirectX12構築後でないとデバイスが取得できない).
    m_upImGuiManager = std::make_unique<ImGuiManager>();
    ServiceLocator::Provide<ImGuiManager>(m_upImGuiManager.get());
    if (FAILED(m_upImGuiManager->Init(m_hWnd, *m_pDx12))) {
        _ASSERT_EXPR(false, _T("ImGuiの初期化に失敗しました"));
        return E_FAIL;
    }

	// ImGui初期化後にシーン表示用のカラーバッファを作成.
	m_pDx12->CreateSceneColorTarget(*m_upImGuiManager);
	m_pDx12->CreateEditorSceneColorTarget(*m_upImGuiManager);

	// ポストプロセス(Bloom)パイプラインを初期化する.
	m_upPostProcess = std::make_unique<PostProcessPipeline>();
	if (!m_upPostProcess->Create(*m_pDx12)) {
		m_upPostProcess.reset();
	}
	ServiceLocator::Provide<PostProcessPipeline>(m_upPostProcess.get());

	// ログ管理を構築し、DebugConsoleから参照できるよう登録する.
	m_upDebugLog = std::make_unique<DebugLog>();
	ServiceLocator::Provide<DebugLog>(m_upDebugLog.get());

    // カメラマネージャーを構築(カメラの登録・有効化は各シーンが行う).
    m_upCameraManager = std::make_unique<CameraManager>();
    ServiceLocator::Provide<CameraManager>(m_upCameraManager.get());

    // SE再生マネージャーを構築(Data\Sound以下のWAVを読み込む).
    m_upSoundManager = std::make_unique<SoundManager>();
    ServiceLocator::Provide<SoundManager>(m_upSoundManager.get());
    m_upSoundManager->LoadSounds();

    // 当たり判定検出器を構築(各シーン・GameObjectがコライダーを登録する).
    m_upCollisionDetector = std::make_unique<CollisionDetector>();
    ServiceLocator::Provide<CollisionDetector>(m_upCollisionDetector.get());

    // 戦闘演出の仲介役を構築(Player/Bossの実体はまだ無いため、シーン側がInitialize()を呼ぶまで空のまま).
    m_upCombatCoordinator = std::make_unique<CombatCoordinator>();
    ServiceLocator::Provide<CombatCoordinator>(m_upCombatCoordinator.get());

    // 汎用イベントバスを構築(UI/サウンド等がゲーム内イベントを購読するための共通基盤).
    m_upEventBus = std::make_unique<EventBus>();
    ServiceLocator::Provide<EventBus>(m_upEventBus.get());

#if _DEBUG
    StartDebugBridge();
#endif

    // Combat基礎SEの購読登録(ヒット/パリィ/被弾の3種. Mainと同じアプリ寿命のため解除は不要).
    // 音源は仮素材(Data\Sound\SE\*.wav).
    if (EventBus* p_event_bus = ServiceLocator::Get<EventBus>()) {
        p_event_bus->Subscribe<CombatHitEvent>([](const CombatHitEvent&) {
            if (SoundManager* p_sound_manager = ServiceLocator::Get<SoundManager>()) {
                p_sound_manager->Play("se_combat_hit");
            }
        });
        p_event_bus->Subscribe<ParrySuccessEvent>([](const ParrySuccessEvent&) {
            if (SoundManager* p_sound_manager = ServiceLocator::Get<SoundManager>()) {
                p_sound_manager->Play("se_parry_success");
            }
        });
        p_event_bus->Subscribe<PlayerDamagedEvent>([](const PlayerDamagedEvent&) {
            if (SoundManager* p_sound_manager = ServiceLocator::Get<SoundManager>()) {
                p_sound_manager->Play("se_player_damaged");
            }
        });
    }

    // シーンマネージャーを構築し、タイトルを読み込む.
    m_upSceneManager = std::make_unique<SceneManager>();
    ServiceLocator::Provide<SceneManager>(m_upSceneManager.get());
    m_upSceneManager->LoadData(SceneManager::eList::Title);

#if _DEBUG
    RegisterDebugReplay();
#endif

    return S_OK;
}

// データロード処理.
HRESULT Main::LoadData()
{
    // 必要に応じてデータロード処理を追加.
    return S_OK;
}

// 更新処理.
void Main::Update()
{
    Profiler::ScopedTimer cpu_timer("CPU:Update");

#if _DEBUG
    UpdateDebug();
#endif

    // 最終斬撃のキューを更新する前に進め、発火したコマは時間を消費しない.
    if (m_upPostProcess) {
        m_upPostProcess->AdvanceFinisherImpact(GameTime::GetUnscaledDeltaTime());
    }

    if (m_upSceneManager) {
        Profiler::TraceScope trace_scene{ Profiler::eTraceStage::SceneManagerUpdate };
        m_upSceneManager->Update();
    }

    if (m_upPostProcess) {
        Player* p_player = ServiceLocator::Get<Player>();
        Boss* p_boss = ServiceLocator::Get<Boss>();
        bool clear_circle = !p_player || !p_boss
            || !p_player->GetHealth().IsAlive() || !p_boss->GetHealth().IsAlive()
            || (m_pDx12 && m_pDx12->IsRewindActive());
#if _DEBUG
        clear_circle = clear_circle || (m_upSceneManager && m_upSceneManager->IsAnimationTuningActive());
#endif
        if (clear_circle) {
            m_upPostProcess->ClearJustDodgeCircle();
        }
        m_upPostProcess->Update(GameTime::GetDeltaTime());
    }

    // シーン更新後(位置が確定した後)に、この1フレーム分の当たり判定を実行する.
    if (m_upCollisionDetector && (!m_upSceneManager || !m_upSceneManager->IsTitleActive())) {
        Profiler::TraceScope trace_collision{ Profiler::eTraceStage::CollisionDetection };
        m_upCollisionDetector->ExecuteCollisionDetection();
    }

    if (m_upSoundManager) {
        Profiler::TraceScope trace_sound{ Profiler::eTraceStage::SoundUpdate };
        m_upSoundManager->Update();
    }
}

// 描画処理.
void Main::Draw()
{
    if (!m_pDx12) return;

    const bool is_rewind_frame = m_pDx12->IsRewindActive();
    const bool is_title_scene = m_upSceneManager && m_upSceneManager->IsTitleActive();

    Profiler::ScopedTimer cpu_timer("CPU:Draw");

#if _DEBUG
    const bool is_standalone_state_editor = m_upSceneManager && m_upSceneManager->IsStandaloneStateEditorActive();
    const bool is_editor_scene = m_upSceneManager && m_upSceneManager->IsAnimationTuningActive();
    const bool is_dev_scene = m_upSceneManager && m_upSceneManager->IsDevelopmentSceneActive();
    const bool is_fixed_qa = m_upSceneManager && (m_upSceneManager->GetDebugFixedReplay() != nullptr);
    const bool show_rewind_in_game_view = is_rewind_frame && (is_dev_scene || is_fixed_qa) && GameView::IsOpen();
#else
    constexpr bool is_standalone_state_editor = false;
    constexpr bool is_editor_scene = false;
    constexpr bool is_dev_scene = false;
    constexpr bool show_rewind_in_game_view = false;
#endif

    // 巻き戻りの保存画と専用ステートエディターにはポストプロセスを重ねない.
    const bool use_post_process = (m_upPostProcess != nullptr) && !is_rewind_frame && !is_standalone_state_editor;
    m_pDx12->BeginDraw(is_editor_scene || use_post_process || show_rewind_in_game_view);

    // コマンドリストのリセット後にGPU計測を開始する.
    Profiler::Instance().GpuBegin("GPU:Frame");

	if (is_dev_scene && !is_standalone_state_editor
#if _DEBUG
		&& GetEnvironmentVariableW(L"SENZAN_PARRY_PREVIEW", nullptr, 0) <= 1
#endif
	) {
		DebugConsole::Draw();
		Profiler::Instance().DrawImGui();
	}
	if (is_editor_scene) {
		GameView::Draw();
	}
	if (m_upSceneManager) {
        Profiler::Instance().GpuBegin("GPU:Scene");
        m_upSceneManager->Draw();
        Profiler::Instance().GpuEnd("GPU:Scene");
    }

	if (use_post_process && !is_editor_scene) {
		// シーンカラーを後処理してバックバッファへ出力.
		Profiler::Instance().GpuBegin("GPU:PostProcess");
		m_upPostProcess->Apply();
		Profiler::Instance().GpuEnd("GPU:PostProcess");
	}
	else if (is_editor_scene || show_rewind_in_game_view) {
		// 3DシーンをオフスクリーンからPIXEL_SHADER_RESOURCEへ、実際のバックバッファをImGui用のRENDER_TARGETへ.
		m_pDx12->PrepareUIRenderTarget();
	}
	if (is_title_scene && m_upSceneManager) { m_upSceneManager->DrawTitleOverlay(); }

	// 後処理後、ImGui描画前の画面を巻き戻し用に保存する.
	m_pDx12->CaptureForRewind();

    // ImGuiの描画コマンドを積む(他の描画がすべて終わった後、EndDraw前).
    Profiler::Instance().GpuBegin("GPU:UI");
    ImGuiManager::Render();
    Profiler::Instance().GpuEnd("GPU:UI");

    // 終了処理.
    // GPU:Frameは並列リストを含む終端で閉じる(EndDraw内).
    m_pDx12->EndDraw();
}

// 解放処理.
void Main::Release()
{
#if _DEBUG
    // シーンを解放する前に通信スレッドを停止する.
    if (m_upDebugBridgeServer) {
        m_upDebugBridgeServer->Stop();
        m_upDebugBridgeServer.reset();
    }
#endif

    ServiceLocator::Provide<PostProcessPipeline>(nullptr);

    // シーンとポストプロセスが所有するGPU資源の使用完了を待つ.
    if (m_pDx12 && m_IsGraphicsReady) {
        m_pDx12->WaitForGPU();
    }

    // DirectX12/CameraManagerへの参照を各シーンが持ちうるため、それらより先に解放する.
    if (m_upSceneManager) {
        ServiceLocator::Provide<SceneManager>(nullptr);
        m_upSceneManager.reset();
    }
    m_upPostProcess.reset();

    if (m_upCollisionDetector) {
        ServiceLocator::Provide<CollisionDetector>(nullptr);
        m_upCollisionDetector.reset();
    }

#if _DEBUG
    if (m_upDebugColliderRenderer) {
        ServiceLocator::Provide<DebugColliderRenderer>(nullptr);
        m_upDebugColliderRenderer.reset();
    }
#endif

    if (m_upCombatCoordinator) {
        m_upCombatCoordinator->Clear();
        ServiceLocator::Provide<CombatCoordinator>(nullptr);
        m_upCombatCoordinator.reset();
    }

    if (m_upEventBus) {
        ServiceLocator::Provide<EventBus>(nullptr);
        m_upEventBus.reset();
    }

    if (m_upSoundManager) {
        ServiceLocator::Provide<SoundManager>(nullptr);
        m_upSoundManager.reset();
    }

    if (m_upCameraManager) {
        ServiceLocator::Provide<CameraManager>(nullptr);
        m_upCameraManager.reset();
    }

    if (m_upMeshManager) {
        ServiceLocator::Provide<MeshManager>(nullptr);
        m_upMeshManager.reset();
    }

    if (m_upImGuiManager) {
        ServiceLocator::Provide<ImGuiManager>(nullptr);
        m_upImGuiManager->Shutdown();
        m_upImGuiManager.reset();
    }

	if (m_upDebugLog) {
		ServiceLocator::Provide<DebugLog>(nullptr);
		m_upDebugLog.reset();
	}

    // 描画とシーンの解放後に、フォントのGPU資源と参照IDを解放する.
    TextRenderer::SetActiveFont(-1);
    FontRegistry::ResetResolvedFonts();
    FontLoader::Clear();

#if _DEBUG
    // DirectX12の資源を解放する間、診断用の参照を保持する.
    MyComPtr<ID3D12DebugDevice> debug_device{};
    const bool can_report_live_objects = m_pDx12 && m_pDx12->GetDevice() &&
        SUCCEEDED(m_pDx12->GetDevice()->QueryInterface(IID_PPV_ARGS(debug_device.GetAddressOf())));
#endif  // _DEBUG

    if (m_pDx12) {
        ServiceLocator::Provide<DirectX12>(nullptr);
        m_pDx12.reset();
    }
    m_IsGraphicsReady = false;

#if _DEBUG
    if (can_report_live_objects) {
        debug_device->ReportLiveDeviceObjects(D3D12_RLDO_DETAIL);
        debug_device.Reset();
    }
#endif

    if (m_upVirtualPad) {
        ServiceLocator::Provide<VirtualPad>(nullptr);
        m_upVirtualPad.reset();
    }

    if (m_upInput) {
        ServiceLocator::Provide<Input>(nullptr);
        m_upInput.reset();
    }

    if (m_upMouse) {
        ServiceLocator::Provide<Mouse>(nullptr);
        m_upMouse.reset();
    }

    if (m_upKeyInput) {
        ServiceLocator::Provide<KeyInput>(nullptr);
        m_upKeyInput.reset();
    }

    // GameTimeは一番最後に破棄する(他の解放処理がデルタタイムを参照する可能性があるため).
    if (m_upGameTime) {
        ServiceLocator::Provide<GameTime>(nullptr);
        m_upGameTime.reset();
    }
}

#if _DEBUG
// ウィンドウを動かさず、バックバッファの再生成を確認する.
namespace {

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : バックバッファのサイズ変更検証の状態.
**********************************************************************************/
struct BackBufferResizeProbeState final
{
    BackBufferResizeProbeState()
        : Initialized         { false }
        , Enabled             { false }
        , ShrinkDone          { false }
        , RestoreDone         { false }
        , OriginalWidth       { 0 }
        , OriginalHeight      { 0 }
        , OriginalFlags       { 0 }
        , OriginalBufferCount { 0 }
        , Window              { nullptr }
        , CsvPath             { }
        , SummaryPath         { }
    {
    }

    bool Initialized; // 初期設定済みか.
    bool Enabled;     // 検証が有効か.
    bool ShrinkDone;  // 縮小済みか.
    bool RestoreDone; // 元のサイズに復元済みか.

    unsigned int OriginalWidth;       // 元の幅.
    unsigned int OriginalHeight;      // 元の高さ.
    unsigned int OriginalFlags;       // 元のスワップチェーン設定.
    unsigned int OriginalBufferCount; // 元のバッファ数.
    HWND Window; // 検証対象のウィンドウ.

    std::filesystem::path CsvPath;     // 計測結果の保存先.
    std::filesystem::path SummaryPath; // 集計結果の保存先.
};

// バックバッファの縮小・復元を検証.
void RunBackBufferResizeProbe(DirectX12& Dx12, unsigned long long CompletedFrames, bool Finished)
{
    static BackBufferResizeProbeState s_State{};

    // 実際のサイズを確認して記録.
    auto append_row = [&Dx12](const BackBufferResizeProbeState& State, unsigned long long Completed, const char* Phase, unsigned long long RequestedWidth, unsigned long long RequestedHeight) {
        MyComPtr<IDXGISwapChain4> swap_chain = Dx12.GetSwapChain();
        if (swap_chain.Get() == nullptr) {
            throw std::runtime_error("Swapchain is unavailable for the backbuffer resize probe.");
        }
        DXGI_SWAP_CHAIN_DESC1 actual = {};
        if (FAILED(swap_chain->GetDesc1(&actual))) {
            throw std::runtime_error("Failed to read the swapchain description for the backbuffer resize probe.");
        }
        ID3D12Resource* p_back_buffer = Dx12.GetBackBuffer(0);
        if (p_back_buffer == nullptr) {
            throw std::runtime_error("Backbuffer 0 is unavailable for the backbuffer resize probe.");
        }
        const D3D12_RESOURCE_DESC back_buffer_desc = p_back_buffer->GetDesc();
        RECT client = {};
        if (!GetClientRect(State.Window, &client)) { throw std::runtime_error("Failed to read the test window client area."); }
        if (actual.Width != RequestedWidth || actual.Height != RequestedHeight
            || actual.BufferCount != State.OriginalBufferCount || actual.Flags != State.OriginalFlags
            || back_buffer_desc.Width != RequestedWidth || back_buffer_desc.Height != RequestedHeight) {
            throw std::runtime_error("Backbuffer resize did not produce the expected swapchain state.");
        }

        std::ofstream csv(State.CsvPath, std::ios::out | std::ios::app);
        if (!csv) {
            throw std::runtime_error("Failed to append to backbuffer_resize.csv.");
        }
        csv << Completed << ',' << Phase << ','
            << RequestedWidth << ',' << RequestedHeight << ','
            << actual.Width << ',' << actual.Height << ','
            << actual.Flags << ',' << actual.BufferCount << ','
            << back_buffer_desc.Width << ',' << back_buffer_desc.Height << ','
            << client.right - client.left << ',' << client.bottom - client.top << '\n';
    };

    // 自プロセスの非表示ウィンドウだけをリサイズ.
    auto resize_hidden_window = [](const BackBufferResizeProbeState& State, UINT Width, UINT Height) {
        DWORD process_id = 0;
        const DWORD thread_id = GetWindowThreadProcessId(State.Window, &process_id);
        if (process_id != GetCurrentProcessId() || thread_id != GetCurrentThreadId() || IsWindowVisible(State.Window)) {
            throw std::runtime_error("Resize probe requires its own hidden window on this thread.");
        }
        const HWND foreground = GetForegroundWindow();
        if (foreground == State.Window) { throw std::runtime_error("Resize probe window must not be foreground."); }
        RECT outer = { 0, 0, static_cast<LONG>(Width), static_cast<LONG>(Height) };
        const DWORD style = static_cast<DWORD>(GetWindowLongPtr(State.Window, GWL_STYLE));
        const DWORD extended_style = static_cast<DWORD>(GetWindowLongPtr(State.Window, GWL_EXSTYLE));
        if (!AdjustWindowRectEx(&outer, style, FALSE, extended_style)) { throw std::runtime_error("Failed to adjust test client size."); }
        // 隠れた自プロセスだけをリサイズし、WM_SIZE経由で描画領域も揃える.
        if (!SetWindowPos(State.Window, nullptr, 0, 0, outer.right - outer.left, outer.bottom - outer.top,
            SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOOWNERZORDER)) {
            throw std::runtime_error("Failed to resize the hidden test window.");
        }
        RECT client = {};
        if (IsWindowVisible(State.Window) || GetForegroundWindow() != foreground || !GetClientRect(State.Window, &client)
            || client.right - client.left != static_cast<LONG>(Width) || client.bottom - client.top != static_cast<LONG>(Height)) {
            throw std::runtime_error("Hidden resize changed visibility/focus or did not produce the requested client size.");
        }
    };

    // 環境変数と検証対象を確認.
    if (!s_State.Initialized) {
        s_State.Initialized = true;

        char resize_value[2] = {};
        const DWORD resize_len = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_BACKBUFFER_RESIZE", resize_value, sizeof(resize_value));
        if (resize_len >= sizeof(resize_value)) {
            throw std::runtime_error("SENZAN_GAMEPLAY_REPLAY_BACKBUFFER_RESIZE is too long.");
        }
        if (resize_len == 0 || (resize_len == 1 && resize_value[0] == '0')) {
            s_State.Enabled = false;
            return;
        }
        if (!(resize_len == 1 && resize_value[0] == '1')) {
            throw std::runtime_error("SENZAN_GAMEPLAY_REPLAY_BACKBUFFER_RESIZE must be 0 or 1.");
        }

        char replay_dir[1024] = {};
        const DWORD replay_len = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY", replay_dir, sizeof(replay_dir));
        std::error_code dir_error{};
        if (replay_len == 0 || replay_len >= sizeof(replay_dir)
            || !std::filesystem::is_directory(replay_dir, dir_error) || dir_error) {
            throw std::runtime_error("SENZAN_GAMEPLAY_REPLAY must name an existing directory.");
        }

        char capture_value[2] = {};
        const DWORD capture_len = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_CAPTURE", capture_value, sizeof(capture_value));
        if (capture_len != 1 || capture_value[0] != '0') {
            throw std::runtime_error("The backbuffer resize probe requires SENZAN_GAMEPLAY_REPLAY_CAPTURE=0.");
        }

        MyComPtr<IDXGISwapChain4> swap_chain = Dx12.GetSwapChain();
        if (swap_chain.Get() == nullptr) {
            throw std::runtime_error("Swapchain is unavailable for the backbuffer resize probe.");
        }
        DXGI_SWAP_CHAIN_DESC1 desc = {};
        if (FAILED(swap_chain->GetDesc1(&desc))) {
            throw std::runtime_error("Failed to read the swapchain description for the backbuffer resize probe.");
        }
        if (desc.Width < 4 || desc.Height < 4) {
            throw std::runtime_error("The swapchain is too small for the backbuffer resize probe.");
        }
        if (FAILED(swap_chain->GetHwnd(&s_State.Window))) { throw std::runtime_error("Failed to obtain the test window."); }
        DWORD process_id = 0;
        if (GetWindowThreadProcessId(s_State.Window, &process_id) != GetCurrentThreadId()
            || process_id != GetCurrentProcessId() || IsWindowVisible(s_State.Window)) {
            throw std::runtime_error("Backbuffer probe is restricted to its own hidden window.");
        }

        s_State.Enabled = true;
        s_State.OriginalWidth = desc.Width;
        s_State.OriginalHeight = desc.Height;
        s_State.OriginalFlags = desc.Flags;
        s_State.OriginalBufferCount = desc.BufferCount;
        s_State.CsvPath = std::filesystem::path(replay_dir) / "backbuffer_resize.csv";
        s_State.SummaryPath = std::filesystem::path(replay_dir) / "backbuffer_resize_summary.json";

        std::ofstream csv(s_State.CsvPath, std::ios::out | std::ios::trunc);
        if (!csv) {
            throw std::runtime_error("Failed to open backbuffer_resize.csv.");
        }
        csv << "global_completed_frames,phase,requested_width,requested_height,actual_width,actual_height,flags,buffer_count,backbuffer_width,backbuffer_height,client_width,client_height\n";
        csv.close();
        append_row(s_State, CompletedFrames, "initial", s_State.OriginalWidth, s_State.OriginalHeight);
    }

    if (!s_State.Enabled) {
        return;
    }

    // GPUの処理完了後にエラーを集計.
    if (Finished) {
        if (!s_State.ShrinkDone || !s_State.RestoreDone) {
            throw std::runtime_error("The backbuffer resize probe did not complete both resize phases.");
        }

        Dx12.WaitForGPU();

        MyComPtr<ID3D12Device> device = Dx12.GetDevice();
        if (device.Get() == nullptr) {
            throw std::runtime_error("Device is unavailable for the backbuffer resize probe.");
        }
        MyComPtr<ID3D12InfoQueue> info_queue{};
        if (FAILED(device->QueryInterface(IID_PPV_ARGS(info_queue.GetAddressOf())))) {
            throw std::runtime_error("Failed to query ID3D12InfoQueue for the backbuffer resize probe.");
        }

        const UINT64 stored_messages = info_queue->GetNumStoredMessages();
        const UINT64 retrievable_messages = info_queue->GetNumStoredMessagesAllowedByRetrievalFilter();
        if (stored_messages != retrievable_messages) { throw std::runtime_error("D3D12 retrieval filter hides stored messages."); }
        unsigned long long gpu_messages = 0;
        unsigned long long gpu_corruption = 0;
        unsigned long long gpu_errors = 0;
        unsigned long long gpu_warnings = 0;
        std::vector<std::string> message_details{};
        for (UINT64 i = 0; i < stored_messages; ++i) {
            SIZE_T message_length = 0;
            if (FAILED(info_queue->GetMessage(i, nullptr, &message_length)) || message_length == 0) {
                throw std::runtime_error("Failed to size a stored D3D12 message.");
            }
            std::vector<unsigned long long> message_buffer((message_length + sizeof(unsigned long long) - 1) / sizeof(unsigned long long));
            D3D12_MESSAGE* p_message = reinterpret_cast<D3D12_MESSAGE*>(message_buffer.data());
            SIZE_T fetched_length = message_length;
            if (FAILED(info_queue->GetMessage(i, p_message, &fetched_length))) {
                throw std::runtime_error("Failed to read a stored D3D12 message.");
            }
            ++gpu_messages;
            const bool is_detail = p_message->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION
                || p_message->Severity == D3D12_MESSAGE_SEVERITY_ERROR
                || p_message->Severity == D3D12_MESSAGE_SEVERITY_WARNING;
            if (p_message->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION) { ++gpu_corruption; }
            else if (p_message->Severity == D3D12_MESSAGE_SEVERITY_ERROR) { ++gpu_errors; }
            else if (p_message->Severity == D3D12_MESSAGE_SEVERITY_WARNING) { ++gpu_warnings; }
            if (is_detail) {
                const char* p_text = p_message->pDescription ? p_message->pDescription : "";
                message_details.push_back(std::to_string(static_cast<int>(p_message->ID)) + ": " + p_text);
            }
        }
        const UINT64 gpu_discarded = info_queue->GetNumMessagesDiscardedByMessageCountLimit();

        auto escape_json = [](const std::string& Text) {
            std::string escaped{};
            escaped.reserve(Text.size());
            for (const char ch : Text) {
                switch (ch) {
                case '"': escaped += "\\\""; break;
                case '\\': escaped += "\\\\"; break;
                case '\n': escaped += "\\n"; break;
                case '\r': escaped += "\\r"; break;
                case '\t': escaped += "\\t"; break;
                default:
                    escaped += (static_cast<unsigned char>(ch) < 0x20) ? ' ' : ch;
                    break;
                }
            }
            return escaped;
        };

        std::ofstream summary(s_State.SummaryPath, std::ios::out | std::ios::trunc);
        if (!summary) {
            throw std::runtime_error("Failed to open backbuffer_resize_summary.json.");
        }
        summary << "{\n"
            << "  \"original_width\": " << s_State.OriginalWidth << ",\n"
            << "  \"original_height\": " << s_State.OriginalHeight << ",\n"
            << "  \"original_flags\": " << s_State.OriginalFlags << ",\n"
            << "  \"resize_count\": 2,\n"
            << "  \"global_completed_frames\": " << CompletedFrames << ",\n"
            << "  \"gpu_messages\": " << gpu_messages << ",\n"
            << "  \"gpu_retrievable_messages\": " << retrievable_messages << ",\n"
            << "  \"gpu_corruption\": " << gpu_corruption << ",\n"
            << "  \"gpu_errors\": " << gpu_errors << ",\n"
            << "  \"gpu_warnings\": " << gpu_warnings << ",\n"
            << "  \"gpu_discarded\": " << gpu_discarded << ",\n"
            << "  \"internal_resource_resize\": true,\n"
            << "  \"hidden_window_client_resize\": true,\n"
            << "  \"foreground_unchanged\": true,\n"
            << "  \"native_input\": false,\n"
            << "  \"capture\": false,\n"
            << "  \"gpu_message_details\": [";
        for (std::size_t i = 0; i < message_details.size(); ++i) {
            if (i != 0) { summary << ','; }
            summary << "\n    \"" << escape_json(message_details[i]) << "\"";
        }
        if (!message_details.empty()) { summary << "\n  "; }
        summary << "]\n}\n";
        summary.close();

        if (gpu_corruption != 0 || gpu_errors != 0 || gpu_warnings != 0 || gpu_discarded != 0) {
            throw std::runtime_error("GPU messages were produced during the backbuffer resize probe.");
        }
        return;
    }

    // 縮小・復元後も、同じ待機オブジェクトで描画を続ける.
    if (CompletedFrames == 90 && !s_State.ShrinkDone) {
        const unsigned long long requested_width = static_cast<unsigned long long>(s_State.OriginalWidth) * 3 / 4;
        const unsigned long long requested_height = static_cast<unsigned long long>(s_State.OriginalHeight) * 3 / 4;
        s_State.ShrinkDone = true;
        resize_hidden_window(s_State, static_cast<UINT>(requested_width), static_cast<UINT>(requested_height));
        append_row(s_State, CompletedFrames, "shrink", requested_width, requested_height);
    }

    if (CompletedFrames == 150 && !s_State.RestoreDone) {
        s_State.RestoreDone = true;
        resize_hidden_window(s_State, s_State.OriginalWidth, s_State.OriginalHeight);
        append_row(s_State, CompletedFrames, "restore", s_State.OriginalWidth, s_State.OriginalHeight);
    }
}

} // namespace
#endif

// メッセージループ.

int Main::Loop()
{
#if _DEBUG
    unsigned long long completed_frames = 0;
    char title_probe_buffer[1024] = {};
    const DWORD title_probe_length = GetEnvironmentVariableA("SENZAN_TITLE_PROBE", title_probe_buffer, sizeof(title_probe_buffer));
    const bool title_probe = title_probe_length > 1 && title_probe_length < sizeof(title_probe_buffer);
    const bool title_exit_probe = title_probe && GetEnvironmentVariableA("SENZAN_TITLE_EXIT_PROBE", nullptr, 0) > 1;
    const bool title_move_probe = title_probe && !title_exit_probe && GetEnvironmentVariableA("SENZAN_TITLE_MOVE_PROBE", nullptr, 0) > 1;
    const std::filesystem::path title_probe_dir = title_probe ? std::filesystem::path{ title_probe_buffer } : std::filesystem::path{};
    if (title_probe) {
        std::ofstream ready_file(title_probe_dir / "loop_ready.txt");
        ready_file << "ready\n";
    }
#endif
    MSG msg = {};
    while (msg.message != WM_QUIT) {
        // メッセージを処理しきってから更新・描画する.
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
            if (msg.message == WM_QUIT) { break; }
        }

        if (msg.message != WM_QUIT) {
#if _DEBUG
            if (title_probe && !std::filesystem::exists(title_probe_dir / "start.txt")) { Sleep(1); continue; }
            if (title_probe && completed_frames == 0) { GameTime::SetDebugFixedDeltaTime(1.0f / 30.0f); }
            GameplayReplayScene* p_fixed_replay = m_upSceneManager ? m_upSceneManager->GetDebugFixedReplay() : nullptr;
            if (p_fixed_replay && p_fixed_replay->IsFixedQaReady() && !p_fixed_replay->IsFixedQaPending()) {
                if (m_upDebugBridgeServer) { m_upDebugBridgeServer->Pump(); }
                if (!p_fixed_replay->IsFixedQaPending()) { Sleep(1); continue; }
            }
            // 準備待ちより前にリサイズを済ませ、新しいバッファを通常の待機経路へ通す。
            RunBackBufferResizeProbe(*m_pDx12, completed_frames, false);
#endif
            Profiler::Instance().BeginFrame();
            // 待ちだけ切り分ける(挙動は変えない).
            const auto wait_start = std::chrono::steady_clock::now();
            // 準備完了までメッセージを捌きながら待つ(ここでWM_QUITが来たらこのフレームは描かない).
            while (!m_pDx12->WaitForPresentReady()) {
                while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
                    TranslateMessage(&msg);
                    DispatchMessage(&msg);
                    if (msg.message == WM_QUIT) { break; }
                }
                if (msg.message == WM_QUIT) { break; }
            }
            if (msg.message == WM_QUIT) { break; }
            // アニメーション・TransformのUpload書き込みはDrawより先に発生する.
            m_pDx12->WaitForFrameResources();
            const auto wait_end = std::chrono::steady_clock::now();
            const auto pacing_start = std::chrono::steady_clock::now();
            GameTime::MaintainFPS();
            const auto pacing_end = std::chrono::steady_clock::now();
            {
                Profiler::TraceScope trace_preparation{ Profiler::eTraceStage::FramePreparation };
                {
                    Profiler::TraceScope trace_time_update{ Profiler::eTraceStage::TimeUpdate };
                    GameTime::Update();
                }
                {
                    Profiler::TraceScope trace_input_update{ Profiler::eTraceStage::InputUpdate };
                    Input::Update();
#if _DEBUG
                    // ポーリング終了の時刻だけを残す(入力内容は記録しない).
                    m_pDx12->TraceInputPollEnd();
#endif
                }
                {
                    Profiler::TraceScope trace_imgui_new_frame{ Profiler::eTraceStage::ImGuiNewFrame };
                    ImGuiManager::NewFrame();
                }
            }

#if _DEBUG
            if (title_probe) { SetTitleProbeInput(completed_frames, title_exit_probe, title_move_probe); }
#endif
            Update();
            Draw();

#if _DEBUG
            if (title_probe) { CaptureTitleProbe(title_probe_dir, completed_frames, title_exit_probe, title_move_probe); }
            FinishDebugReplay();
#endif

            const float resource_wait_ms = std::chrono::duration<float, std::milli>(wait_end - wait_start).count();
            const float frame_pacing_ms = std::chrono::duration<float, std::milli>(pacing_end - pacing_start).count();
            Profiler::Instance().EndFrame(resource_wait_ms, frame_pacing_ms);
#if _DEBUG
            ++completed_frames;
#endif
        }
    }
#if _DEBUG
    RunBackBufferResizeProbe(*m_pDx12, completed_frames, true);
#endif
    return static_cast<int>(msg.wParam);
}

// ウィンドウ初期化関数.
HRESULT Main::InitWindow(HINSTANCE hInstance, int x, int y, int width, int height)
{
    DWORD extended_style = 0;
#if _DEBUG
    bool is_noactivate_probe = false;
    bool is_fixed_qa = false;
    STARTUPINFOA replay_startup = {};
    GetStartupInfoA(&replay_startup);
    const bool is_hidden_hrc_preview = GetEnvironmentVariableW(L"SENZAN_HRC_PREVIEW", nullptr, 0) > 1;
    if (is_hidden_hrc_preview) {
        if ((replay_startup.dwFlags & STARTF_USESHOWWINDOW) == 0 ||
            replay_startup.wShowWindow != SW_HIDE) { return E_INVALIDARG; }
        // 非表示QAで初期化エラーが起きてもダイアログを開かない.
        _CrtSetReportMode(_CRT_ERROR, _CRTDBG_MODE_DEBUG | _CRTDBG_MODE_FILE);
        _CrtSetReportFile(_CRT_ERROR, _CRTDBG_FILE_STDERR);
        _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_DEBUG | _CRTDBG_MODE_FILE);
        _CrtSetReportFile(_CRT_ASSERT, _CRTDBG_FILE_STDERR);
    }
    const bool is_hidden_replay =
        GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY", nullptr, 0) > 1 &&
        (replay_startup.dwFlags & STARTF_USESHOWWINDOW) != 0 && replay_startup.wShowWindow == SW_HIDE;
    const bool is_hidden_parry_preview =
        (GetEnvironmentVariableW(L"SENZAN_PARRY_PREVIEW", nullptr, 0) > 1 ||
         GetEnvironmentVariableW(L"SENZAN_STATE_EDITOR_PROBE", nullptr, 0) > 1) &&
        (replay_startup.dwFlags & STARTF_USESHOWWINDOW) != 0 && replay_startup.wShowWindow == SW_HIDE;
    const bool is_hidden_title_probe =
        GetEnvironmentVariableA("SENZAN_TITLE_PROBE", nullptr, 0) > 1 &&
        (replay_startup.dwFlags & STARTF_USESHOWWINDOW) != 0 && replay_startup.wShowWindow == SW_HIDE;
    {
        char probe_value[16] = {};
        const DWORD probe_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_NOACTIVATE", probe_value, sizeof(probe_value));
        if (probe_len >= sizeof(probe_value)) {
            return E_INVALIDARG;
        }
        if (probe_len == 0) {
            is_noactivate_probe = false;
        }
        else if (probe_len == 1 && probe_value[0] == '0') {
            is_noactivate_probe = false;
        }
        else if (probe_len == 1 && probe_value[0] == '1') {
            is_noactivate_probe = true;
        }
        else {
            return E_INVALIDARG;
        }
    }
    const bool is_hidden_motionbricks =
        GetEnvironmentVariableW(L"SENZAN_MB_FIXED", nullptr, 0) > 1 &&
        GetEnvironmentVariableW(L"SENZAN_MB_MAP", nullptr, 0) > 1 &&
        (replay_startup.dwFlags & STARTF_USESHOWWINDOW) != 0 && replay_startup.wShowWindow == SW_HIDE;
    if (is_hidden_replay || is_hidden_title_probe || is_hidden_parry_preview || is_hidden_hrc_preview || is_hidden_motionbricks) { is_noactivate_probe = true; }
    if (is_noactivate_probe) {
        is_fixed_qa = GetEnvironmentVariableA("SENZAN_QA_FIXED_STEP_HZ", nullptr, 0) > 1 &&
            GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY", nullptr, 0) > 1;
        if (GetEnvironmentVariableA("SENZAN_PLAYER_PROBE", nullptr, 0) <= 1 && !is_hidden_replay && !is_hidden_title_probe && !is_hidden_parry_preview && !is_hidden_hrc_preview && !is_hidden_motionbricks) {
            return E_INVALIDARG;
        }
        STARTUPINFOA startup_info = {};
        GetStartupInfoA(&startup_info);
        if ((startup_info.dwFlags & STARTF_USESHOWWINDOW) == 0) {
            return E_INVALIDARG;
        }
        if (startup_info.wShowWindow != SW_HIDE) {
            return E_INVALIDARG;
        }
        extended_style = WS_EX_NOACTIVATE;
    }
#endif
    WNDCLASSEX wc = {};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = MsgProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)GetStockObject(LTGRAY_BRUSH);
    wc.lpszClassName = APP_NAME;

    if (!RegisterClassEx(&wc)) {
        return E_FAIL;
    }

    RECT rect = { 0, 0, width, height };
    AdjustWindowRect(&rect, WS_OVERLAPPEDWINDOW, FALSE);

    int winWidth = rect.right - rect.left;
    int winHeight = rect.bottom - rect.top;
    int winX = (GetSystemMetrics(SM_CXSCREEN) - winWidth) / 2;
    int winY = (GetSystemMetrics(SM_CYSCREEN) - winHeight) / 2;

    m_hWnd = CreateWindowEx(
        extended_style, APP_NAME, WND_TITLE,
        WS_OVERLAPPEDWINDOW,
        winX, winY, winWidth, winHeight,
        nullptr, nullptr, hInstance, this
    );

    if (!m_hWnd) {
        return E_FAIL;
    }

#if _DEBUG
    if (is_noactivate_probe) {
        // 初回のShowWindowにはランチャーの非表示指定が優先される.
        ShowWindow(m_hWnd, SW_HIDE);
        if (!is_fixed_qa && !is_hidden_replay && !is_hidden_title_probe && !is_hidden_parry_preview && !is_hidden_hrc_preview && !is_hidden_motionbricks) { ShowWindow(m_hWnd, SW_SHOWNOACTIVATE); }
    }
    else {
        ShowWindow(m_hWnd, SW_SHOW);
    }
#else
    ShowWindow(m_hWnd, SW_SHOW);
#endif
    UpdateWindow(m_hWnd);

    return S_OK;
}

// ウィンドウ関数（メッセージ毎の処理）.
LRESULT CALLBACK Main::MsgProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    // ウィンドウ作成前は関連付け先がない.
    Main* pMain = reinterpret_cast<Main*>(GetWindowLongPtr(hWnd, GWLP_USERDATA));

    // ウィンドウが初めて作成された時.
    if (uMsg == WM_NCCREATE) {
        CREATESTRUCT* pCreateStruct = reinterpret_cast<CREATESTRUCT*>(lParam);
        SetWindowLongPtr(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(pCreateStruct->lpCreateParams));
        return DefWindowProc(hWnd, uMsg, wParam, lParam);
    }

    // ImGuiへメッセージを転送(未初期化なら内部で何もしない).
    ImGuiManager::WndProcHandler(hWnd, uMsg, wParam, lParam);

    if (pMain) {
        switch (uMsg) {
            // ウィンドウが破棄されるとき.
        case WM_DESTROY:
            // GPUの終了を待ってからウィンドウを閉じる.
            pMain->m_pDx12->WaitForGPU();
            PostQuitMessage(0);
            break;

        case WM_SIZE:
            if (pMain->m_pDx12) {
                const UINT width = LOWORD(lParam);
                const UINT height = HIWORD(lParam);
                pMain->m_pDx12->OnWindowResize(width, height);
            }
            break;

        case WM_MOUSEWHEEL:
            // 1フレーム中に複数ノッチ分のメッセージが届くことがあるため、上書きではなく積算する
            // (DebugCamera側が1フレームに1回読み取ってリセットする).
            Input::SetWheelDirection(Input::GetWheelDirection() + (GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? 1 : -1));
            break;

            // キーボードが押されたとき.
        case WM_KEYDOWN:
            // ポーズ操作と区別するため、ESCの0.5秒以内の2連打で終了する.
            if (wParam == VK_ESCAPE && (lParam & 0x40000000) == 0) {
                static ULONGLONG s_last_esc_tick{ 0 };
                const ULONGLONG now_tick{ GetTickCount64() };
                if (s_last_esc_tick != 0 && now_tick - s_last_esc_tick <= 500) {
                    DestroyWindow(hWnd);
                }
                s_last_esc_tick = now_tick;
            }
            break;

        default:
            return DefWindowProc(hWnd, uMsg, wParam, lParam);
        }
    }

    return DefWindowProc(hWnd, uMsg, wParam, lParam);
}

#if _DEBUG
// デバッグ通信を開始.
void Main::StartDebugBridge()
{
    // 外部エディタへ状態を通知する.
    m_upDebugBridgeServer = std::make_unique<DebugBridgeServer>();
    m_upDebugBridgeServer->SetRuntimeInfoResolver([]() -> nlohmann::json {
        nlohmann::json info{};
        if (Player* p_player = ServiceLocator::Get<Player>()) {
            info["player"] = {
                { "hp", p_player->GetHealth().GetHP() },
                { "maxHp", p_player->GetHealth().GetMaxHP() },
                { "stateId", static_cast<int>(p_player->GetCurrentStateID()) }, // State名はCombatDebugHudの対応表参照.
                { "combo", p_player->GetCombo() },
            };
        }
        if (Boss* p_boss = ServiceLocator::Get<Boss>()) {
            info["boss"] = {
                { "hp", p_boss->GetHealth().GetHP() },
                { "maxHp", p_boss->GetHealth().GetMaxHP() },
                { "stateId", static_cast<int>(p_boss->GetCurrentStateID()) },
            };
        }
        info["timeScale"] = GameTime::GetTimeScale();
        info["paused"] = GameTime::IsPaused();
        return info;
    });
    m_upDebugBridgeServer->Start(L"\\\\.\\pipe\\senzan.debugbridge.control.v1");
}

// 固定ステップ検証用の要求を登録.
void Main::RegisterDebugReplay()
{
    if (m_upDebugBridgeServer) {
        m_upDebugBridgeServer->GetRegistry().Register("qa.fixed_status", "Fixed-step replay status",
            [this](const nlohmann::json&) -> nlohmann::json {
                GameplayReplayScene* p_replay = m_upSceneManager ? m_upSceneManager->GetDebugFixedReplay() : nullptr;
                return p_replay ? p_replay->GetFixedQaStatus() : nlohmann::json{ { "available", false } };
            });
        m_upDebugBridgeServer->GetRegistry().Register("qa.fixed_step", "Run and save one fixed replay step",
            [this](const nlohmann::json& payload) -> nlohmann::json {
                GameplayReplayScene* p_replay = m_upSceneManager ? m_upSceneManager->GetDebugFixedReplay() : nullptr;
                return p_replay ? p_replay->QueueFixedQaStep(payload) : nlohmann::json{ { "deferred", false }, { "reason", "fixed replay unavailable" } };
            });
        m_upDebugBridgeServer->GetRegistry().Register("qa.fixed_quit", "Exit a fixed-step replay",
            [this](const nlohmann::json& payload) -> nlohmann::json {
                GameplayReplayScene* p_replay = m_upSceneManager ? m_upSceneManager->GetDebugFixedReplay() : nullptr;
                if (!p_replay || p_replay->IsFixedQaPending()) { return { { "accepted", false } }; }
                const bool defer_exit = payload.value("deferExit", false);
                if (!defer_exit) { PostQuitMessage(0); }
                return { { "accepted", true }, { "exitDeferred", defer_exit } };
            });
    }
}

// タイトル検証用の入力を設定.
void Main::SetTitleProbeInput(unsigned long long Frame, bool ExitProbe, bool MoveProbe)
{
    if (m_upVirtualPad) {
        const float axis = Frame == 16 || Frame == 25 ? -1.0f :
            (!ExitProbe && (Frame == 34 || Frame == 37) ? 1.0f : 0.0f);
        const VirtualPad::eGameAction held = Frame == 55 ? VirtualPad::eGameAction::Cancel : VirtualPad::eGameAction::None;
        const float move_x = MoveProbe && Frame >= 75 ? 1.0f : 0.0f;
        m_upVirtualPad->SetReplayInput(held, { move_x, axis });
    }
}

// タイトル検証の画像と移動位置を保存.
void Main::CaptureTitleProbe(const std::filesystem::path& Directory, unsigned long long Frame, bool ExitProbe, bool MoveProbe)
{
    try {
        if (MoveProbe && (Frame == 75 || Frame == 91 || Frame == 110)) {
            Player* p_player = ServiceLocator::Get<Player>();
            if (!p_player || !m_upSceneManager) { throw std::runtime_error("Title move probe has no player"); }
            std::ofstream positions(Directory / "movement.csv", std::ios::app);
            if (Frame == 75) { positions << "frame,x,y,z,title\n"; }
            const DirectX::XMFLOAT3 position = p_player->GetPosition();
            positions << Frame << ',' << position.x << ',' << position.y << ',' << position.z << ','
                << (m_upSceneManager->IsTitleActive() ? 1 : 0) << '\n';
        }
        GameplayReplayScene::CaptureTitleProbe(Directory, static_cast<unsigned int>(Frame),
            static_cast<double>(Frame + 1) / 30.0);
        if (Frame >= (ExitProbe ? 74 : (MoveProbe ? 110 : 96))) {
            PostQuitMessage(!ExitProbe && m_upSceneManager && !m_upSceneManager->IsTitleActive() ? 0 : 1);
        }
    }
    catch (const std::exception& error) {
        std::ofstream error_file(Directory / "capture_error.txt");
        error_file << error.what();
        PostQuitMessage(1);
    }
}

// 固定ステップ検証の結果を通知.
void Main::FinishDebugReplay()
{
    GameplayReplayScene* p_fixed_replay = m_upSceneManager ? m_upSceneManager->GetDebugFixedReplay() : nullptr;
    if (p_fixed_replay && p_fixed_replay->IsFixedQaPending()) {
        try {
            const nlohmann::json result = p_fixed_replay->FinishFixedQaStep();
            if (m_upDebugBridgeServer) { m_upDebugBridgeServer->CompleteFixedStep(result, true); }
        }
        catch (const std::exception& error) {
            p_fixed_replay->FailFixedQaStep(error.what());
            if (m_upDebugBridgeServer) { m_upDebugBridgeServer->CompleteFixedStep({ { "message", error.what() } }, false); }
        }
    }
    else if (m_upDebugBridgeServer && m_upDebugBridgeServer->HasDeferredFixedStep()) {
        m_upDebugBridgeServer->CompleteFixedStep({ { "message", "fixed replay scene changed" } }, false);
        PostQuitMessage(1);
    }
    if (p_fixed_replay && !p_fixed_replay->GetFixedQaError().empty() && !p_fixed_replay->IsFixedQaReady()) {
        PostQuitMessage(1);
    }
}

// デバッグ要求とドッキングホストを更新.
void Main::UpdateDebug()
{
    // ゲーム状態に触れる要求はメインスレッドで処理する.
    if (m_upDebugBridgeServer) {
        Profiler::TraceScope trace_bridge{ Profiler::eTraceStage::DebugBridgePump };
        m_upDebugBridgeServer->Pump();
    }

    // 各パネルのBeginより先にドッキングホストを描画する(通常プレイ時は描画しない).
    const bool use_dock_host = m_upSceneManager &&
        (m_upSceneManager->IsDevelopmentSceneActive() || m_upSceneManager->GetDebugFixedReplay() != nullptr);
    if (use_dock_host) {
        Profiler::TraceScope trace_dock{ Profiler::eTraceStage::DockHost };
        DebugDockSpace::Draw();
    }
}
#endif
