#include "MainScene.h"

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "99_Utility/Profiling/Profiler.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#if _DEBUG
#include "99_Utility/Debug/Imgui/EditorSceneView.h"
#endif

// 初期化.
MainScene::MainScene()
	: m_BattleRuntime     {}
#if _DEBUG
	, m_UseGameViewAspect { false }
#endif
{
}

MainScene::~MainScene() = default;

void MainScene::Initialize()
{
#if _DEBUG
	m_UseGameViewAspect = false;
	EditorSceneView::OpenRef() = false;
#endif
	m_BattleRuntime.Initialize();
}

void MainScene::Create()
{
#if _DEBUG
	EditorSceneView::OpenRef() = false;
	if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
		p_pad->SetDebugMoveOverride(std::nullopt);
	}
#endif
	m_BattleRuntime.Create(true);
}

void MainScene::BeginTitlePresentation()
{
	m_BattleRuntime.BeginTitlePresentation();
}

bool MainScene::AreBattleModelsReady() const noexcept
{
	return m_BattleRuntime.AreBattleModelsReady();
}

void MainScene::UpdateTitlePresentation(float ConfirmMs, bool IsConfirming, bool IsHitStop)
{
	m_BattleRuntime.UpdateTitlePresentation(ConfirmMs, IsConfirming, IsHitStop);
}

void MainScene::EndTitlePresentation()
{
	m_BattleRuntime.EndTitlePresentation();
}

void MainScene::Update()
{
	if (m_BattleRuntime.IsRetrySceneQueued() || m_BattleRuntime.IsTitleSceneQueued()) { return; }

	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();

#if _DEBUG
	const bool use_game_view_aspect = m_UseGameViewAspect;
#else
	constexpr bool use_game_view_aspect = false;
#endif
	m_BattleRuntime.UpdateSceneCamera(p_dx12, use_game_view_aspect);
	m_BattleRuntime.UpdateSceneLight(p_dx12, false);

	if (p_dx12) {
		Profiler::TraceScope trace_device{ Profiler::eTraceStage::DeviceUpdate };
		p_dx12->Update();
	}

	// Pauseアクション(ESC/コントローラーStart)でGameTimeの一時停止をトグルする.
	if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
		if (!m_BattleRuntime.IsGameOver() && p_pad->IsActionDown(VirtualPad::eGameAction::Pause)) {
			GameTime::SetPaused(!GameTime::IsPaused());
		}
	}

	if (m_BattleRuntime.UpdateBattleResult(p_dx12, true)) { return; }

	m_BattleRuntime.UpdateCombatFrame(p_dx12, GameTime::IsPaused());
}

void MainScene::LateUpdate()
{
	m_BattleRuntime.LateUpdate();
}

void MainScene::Draw()
{
	m_BattleRuntime.Draw(true);
}

void MainScene::NotifyFinisherCutsceneFinished()
{
	m_BattleRuntime.NotifyFinisherCutsceneFinished();
}

#if _DEBUG
void MainScene::DebugStartFinisherSequence()
{
	m_BattleRuntime.DebugStartFinisherSequence();
}
#endif
