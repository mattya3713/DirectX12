#include "ModelPreviewPanel.h"

#include <algorithm>
#include <filesystem>

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/20_Render/Sprite/SpriteRenderer.h"
#include "10_Ggraphic/20_Render/Sprite/TextRenderer.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MmdlRenderer.h"
#include "99_Utility/Debug/Imgui/ActionTimelineEditor.h"
#include "PlayerClipAuthoring.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

// 専用エディター用のプレイヤーを準備する.
ModelPreviewPanel::ModelPreviewPanel(MmdlRenderer& Renderer, SpriteRenderer& Sprites, TextRenderer& Text)
	: m_Renderer{Renderer}
	, m_Sprites{Sprites}
	, m_Text{Text}
	, m_cpWhiteTexture{}
	, m_upActor{}
	, m_upActionTimelineEditor{}
#if _DEBUG
	, m_upClipAuthoring{}
#endif
{
	DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
	if (!p_dx12) { return; }

	m_cpWhiteTexture = p_dx12->GetTextureByPath("Data/Image/LegacyResult/White.png");
	if (m_cpWhiteTexture) { m_Sprites.PrepareTexture(m_cpWhiteTexture.Get()); }

	const std::filesystem::path player_path{"Data/Model/mmdl/mskin/player.mskn"};
	m_upActor = std::make_unique<MmdlActor>(player_path, m_Renderer);
	const float local_height = m_upActor->GetLocalHeight();
	const float preview_scale = local_height > 0.0001f
		? std::clamp(2.0f / local_height, 0.1f, 100.0f) : 1.0f;
	m_upActor->SetWorldMatrix(DirectX::XMMatrixScaling(preview_scale, preview_scale, preview_scale) *
		DirectX::XMMatrixRotationY(DirectX::XM_PIDIV2));

	m_upActionTimelineEditor = std::make_unique<ActionTimelineEditor>();
#if _DEBUG
	m_upClipAuthoring = std::make_unique<PlayerClipAuthoring>("PlayerClipAuthoring");
#endif
}

// 終了.
ModelPreviewPanel::~ModelPreviewPanel() = default;

// アクション編集とプレビュー姿勢を更新する.
void ModelPreviewPanel::Update()
{
	if (!m_upActor || !m_upActionTimelineEditor) { return; }
#if _DEBUG
	if (m_upActionTimelineEditor->IsClipAuthoring())
	{
		if (!m_upClipAuthoring->IsOpen()) { m_upClipAuthoring->Open(*m_upActor); }
		m_upClipAuthoring->Update(*m_upActor);
		if (m_upClipAuthoring->IsOpen())
		{
			m_upActionTimelineEditor->UpdateClipAuthoringCamera();
		}
		else
		{
			m_upActionTimelineEditor->SetClipAuthoring(false);
			m_upActionTimelineEditor->SetScrubSeconds(m_upActionTimelineEditor->GetScrubSeconds(), *m_upActor);
		}
		m_upActor->Update();
		return;
	}
#endif
	m_upActionTimelineEditor->UpdateStandalone(*m_upActor, true);
	m_upActor->Update();
}

// プレイヤーとタイムライン画面を描画する.
void ModelPreviewPanel::Draw()
{
	if (m_upActor) {
		m_upActor->Draw();
#if _DEBUG
		if (m_upClipAuthoring && m_upClipAuthoring->IsOpen())
		{
			if (const auto* p_device{ ServiceLocator::Get<DirectX12>() })
			{
				m_upClipAuthoring->DrawSkeleton(*m_upActor, *p_device);
			}
			return;
		}
#endif
		if (m_upActionTimelineEditor) { m_upActionTimelineEditor->DrawPreviewOverlay(*m_upActor); }
	}
	if (!m_upActionTimelineEditor || !m_cpWhiteTexture) { return; }
	m_Sprites.BeginFrame();
	m_upActionTimelineEditor->DrawStandalone(m_Sprites, m_Text, m_cpWhiteTexture.Get());
}
