#pragma once

#include <filesystem>
#include <memory>
#include <string>

#include "00_Game/00_Scene/00_Base/SceneBase.h"

class DirectX12;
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
* @brief     : モデルとプレイヤーステートの調整用シーン.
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

#if _DEBUG
	// 刀の接触プレビューを表示中か.
	bool IsParryPreviewOpen() const noexcept { return m_IsParryPreviewOpen; }
#endif

private:
#if _DEBUG
	// 非表示プローブ実行時の段階検証と画面保存を進める.
	void AdvanceEditorProbe(DirectX12& Device);
#endif

private:
	std::shared_ptr<MmdlRenderer>      m_pMmdlRenderer;       // モデル描画.
	std::unique_ptr<SpriteRenderer>    m_upSpriteRenderer;    // エディターのパネル描画.
	std::unique_ptr<TextRenderer>      m_upTextRenderer;      // エディターの文字描画.
	std::unique_ptr<ModelPreviewPanel> m_upModelPreviewPanel; // モデルのプレビューとステート編集.
#if _DEBUG
	std::unique_ptr<DebugGrid>           m_upDebugGrid;        // 座標確認用のグリッド.
	std::unique_ptr<ParryContactPreview> m_upParryPreview;     // 二体の接触プレビュー.
	bool                                 m_IsParryPreviewOpen; // 接触プレビューを表示するか.
	std::filesystem::path                m_ProbeOutputDir;     // ステートエディター検証の出力先.
	std::string                          m_Attack1Backup;      // 検証後に復元する2段目JSON原本.
	std::string                          m_Attack2Backup;      // 検証後に復元する3段目JSON原本.
	int                                  m_ProbeWarmupFrames;  // 初回描画安定待ちフレーム数.
	int                                  m_ProbeStage;         // 検証ステージ番号.
	bool                                 m_ProbeFrameRendered; // 直前フレームの描画が完了したか.
	bool                                 m_ProbeFinished;      // 検証完了済みか.
	bool                                 m_ProbeDodgeExistedBefore; // 開始前に回避JSONが存在したか.
#endif
};
