#include "AnimationTuningScene.h"

#include <cmath>

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MmdlRenderer.h"
#include "10_Ggraphic/20_Render/Sprite/SpriteRenderer.h"
#include "10_Ggraphic/20_Render/Sprite/TextRenderer.h"
#if _DEBUG
#include "10_Ggraphic/20_Render/Debug/DebugGrid.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "ParryContactPreview.h"
#endif
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/30_Camera/30_Debug/DebugCamera.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/50_Input/Input.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/Debug/Imgui/ModelPreviewPanel.h"
#include "00_Game/00_Scene/SceneManager.h"

// 初期化.
AnimationTuningScene::AnimationTuningScene()
	: m_pMmdlRenderer       {}
	, m_upSpriteRenderer    {}
	, m_upTextRenderer      {}
	, m_upModelPreviewPanel {}
#if _DEBUG
	, m_upDebugGrid         {}
	, m_upParryPreview      {}
	, m_IsParryPreviewOpen  { false }
#endif
{
}

// 終了.
AnimationTuningScene::~AnimationTuningScene()
{
}

// 初期化.
void AnimationTuningScene::Initialize()
{
}

// シーンの生成.
void AnimationTuningScene::Create()
{
	DirectX12* p_dx12{ ServiceLocator::Get<DirectX12>() };

	// カメラを登録・有効化.
	if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>()) {
		auto up_camera = std::make_unique<DebugCamera>();
		up_camera->SetPosition({ 0.0f, 2.0f, -6.0f });
		up_camera->SetLook({ 0.0f, 1.0f, 0.0f });
		up_camera->SetPitch(std::atan2(1.0f, 6.0f));
		up_camera->UpdateViewProjection();
		p_camera_manager->Register("Debug", std::move(up_camera));
		p_camera_manager->SetActive("Debug");
	}

	m_pMmdlRenderer = std::make_shared<MmdlRenderer>(*p_dx12);
	m_upSpriteRenderer = std::make_unique<SpriteRenderer>(*p_dx12);
	m_upTextRenderer = std::make_unique<TextRenderer>(*m_upSpriteRenderer);
#if _DEBUG
	m_upDebugGrid = std::make_unique<DebugGrid>(*p_dx12);
	m_IsParryPreviewOpen = GetEnvironmentVariableW(L"SENZAN_PARRY_PREVIEW", nullptr, 0) > 1;
#endif
	m_upModelPreviewPanel = std::make_unique<ModelPreviewPanel>(
		*m_pMmdlRenderer, *m_upSpriteRenderer, *m_upTextRenderer);
	Input::SetCenterMouseCursor(false);
	Input::SetMouseGrab(false);
	Input::SetShowCursor(true);
}

// 更新.
void AnimationTuningScene::Update()
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
#if _DEBUG
	// F1で開発シーンへ戻る.
	if (Input::IsKeyDown(VK_F1)) {
		if (SceneManager* p_scene_manager = ServiceLocator::Get<SceneManager>()) {
			p_scene_manager->LoadScene(SceneManager::eList::DevelopMain);
			return;
		}
	}

	if (GetEnvironmentVariableW(L"SENZAN_PARRY_PREVIEW", nullptr, 0) <= 1)
	{
		if (ImGui::Begin(IMGUI_JP("アニメーション調整メニュー")))
		{
			if (ImGui::Button(m_IsParryPreviewOpen ? IMGUI_JP("タイムラインへ戻る") : IMGUI_JP("刀の接触プレビュー")))
			{
				m_IsParryPreviewOpen = !m_IsParryPreviewOpen;
			}
		}
		ImGui::End();
	}
	if (m_IsParryPreviewOpen && p_dx12)
	{
		if (!m_upParryPreview) { m_upParryPreview = std::make_unique<ParryContactPreview>(*m_pMmdlRenderer); }
		m_upParryPreview->Update(*p_dx12);
		p_dx12->Update();
		return;
	}
#endif
	// タイムラインが使うホイール入力を先に処理し、残った入力だけカメラへ渡す.
	if (m_upModelPreviewPanel) {
		m_upModelPreviewPanel->Update();
	}

	if (CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>()) {
		p_camera_manager->Update();

		if (CameraBase* active_camera = p_camera_manager->GetActive()) {
			p_dx12->SetCamera(
				active_camera->GetViewMatrix(),
				active_camera->GetProjMatrix(),
				active_camera->GetPosition());
		}
	}

	if (p_dx12) {
		p_dx12->Update();
	}
}

// 更新後処理.
void AnimationTuningScene::LateUpdate()
{
}

// 描画.
void AnimationTuningScene::Draw()
{
	DirectX12* p_dx12{ ServiceLocator::Get<DirectX12>() };
	if (!p_dx12) { return; }

#if _DEBUG
	if (m_upDebugGrid) {
		m_upDebugGrid->Draw();
	}
#endif

	m_pMmdlRenderer->BindMainPipeline();
	p_dx12->GetCommandList()->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_TRIANGLELIST);

#if _DEBUG
	if (m_IsParryPreviewOpen && m_upParryPreview)
	{
		m_upParryPreview->Draw(*p_dx12);
		return;
	}
#endif
	if (m_upModelPreviewPanel) {
		m_upModelPreviewPanel->Draw();
	}
}
