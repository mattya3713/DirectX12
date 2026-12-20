#pragma once

#include <d3d12.h>
#include <memory>

#include "99_Utility/ComPtr/ComPtr.h"

class ActionTimelineEditor;
class MmdlActor;
class MmdlRenderer;
class PlayerClipAuthoring;
class SpriteRenderer;
class TextRenderer;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/25.
* @brief     : 専用タイムライン画面の3Dキャラクタープレビューを管理する.
**********************************************************************************/

class ModelPreviewPanel final
{
public:
	ModelPreviewPanel(MmdlRenderer& Renderer, SpriteRenderer& Sprites, TextRenderer& Text);
	~ModelPreviewPanel();

	ModelPreviewPanel(const ModelPreviewPanel&) = delete;
	ModelPreviewPanel& operator=(const ModelPreviewPanel&) = delete;

	void Update();
	void Draw();

	// 内部のエディターとプレビューアクターの取得.
	ActionTimelineEditor* GetEditor() noexcept { return m_upActionTimelineEditor.get(); }
	const ActionTimelineEditor* GetEditor() const noexcept { return m_upActionTimelineEditor.get(); }
	MmdlActor* GetActor() noexcept { return m_upActor.get(); }
	const MmdlActor* GetActor() const noexcept { return m_upActor.get(); }
#if _DEBUG
	PlayerClipAuthoring* GetClipAuthoring() noexcept { return m_upClipAuthoring.get(); }
#endif

private:
	MmdlRenderer& m_Renderer; // キャラクター描画.
	SpriteRenderer& m_Sprites; // エディターUI描画.
	TextRenderer& m_Text; // エディターUIの文字描画.
	MyComPtr<ID3D12Resource> m_cpWhiteTexture; // UIの単色パネルに使う白テクスチャ.
	std::unique_ptr<MmdlActor> m_upActor; // 調整対象のプレイヤー.
	std::unique_ptr<ActionTimelineEditor> m_upActionTimelineEditor; // アクションとタイミングの編集.
#if _DEBUG
	std::unique_ptr<PlayerClipAuthoring> m_upClipAuthoring; // モーション制作.
#endif
};
