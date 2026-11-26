#pragma once

#include <memory>

#include "00_Game/00_Scene/00_Base/SceneBase.h"

class MmdlRenderer;
class ModelPreviewPanel;
class SpriteRenderer;
class TextRenderer;
#if _DEBUG
class DebugGrid;
class ParryContactPreview;
#endif

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : モデルとアニメーションの調整用シーン.
**********************************************************************************/

class AnimationTuningScene final : public SceneBase
{
public:
	AnimationTuningScene();
	~AnimationTuningScene() override;

	void Initialize() override;
	void Create() override;
	void Update() override;
	void LateUpdate() override;
	void Draw() override;

private:
	std::shared_ptr<MmdlRenderer>      m_pMmdlRenderer;       // モデル描画.
	std::unique_ptr<SpriteRenderer>    m_upSpriteRenderer;    // エディターのパネル描画.
	std::unique_ptr<TextRenderer>      m_upTextRenderer;      // エディターの文字描画.
	std::unique_ptr<ModelPreviewPanel> m_upModelPreviewPanel; // モデルのプレビュー.
#if _DEBUG
	std::unique_ptr<DebugGrid> m_upDebugGrid; // 座標確認用のグリッド.
	std::unique_ptr<ParryContactPreview> m_upParryPreview; // 二体の接触プレビュー.
	bool m_IsParryPreviewOpen; // 接触プレビューを表示するか.
#endif
};
