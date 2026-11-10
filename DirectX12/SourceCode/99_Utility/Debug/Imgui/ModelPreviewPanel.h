#pragma once

#include <memory>
#include <string>
#include <vector>

class MmdlRenderer;
class MmdlActor;
class AnimationEditor;
class ActionTimelineEditor;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/12.
* @brief     : ランタイムモデルとアニメーションをプレビューする.
**********************************************************************************/

class ModelPreviewPanel final
{
public:
	explicit ModelPreviewPanel(MmdlRenderer& Renderer);
	~ModelPreviewPanel();

	ModelPreviewPanel(const ModelPreviewPanel&)            = delete;
	ModelPreviewPanel& operator=(const ModelPreviewPanel&) = delete;

	void Update();
	void Draw();

private:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/12.
	* @brief     : プレビュー用モデルの表示名とパス.
	**********************************************************************************/
	struct ModelEntry final
	{
		std::string DisplayName; // ドロップダウンに表示する名前.
		std::string FilePath;    // ロード時に使うMSKNのパス.
	};

	// ランタイムモデルを探す.
	void ScanModels();

	// Indexのランタイムモデルへ切り替える.
	void LoadModel(int Index);

private:
	MmdlRenderer& m_Renderer; // モデル描画.

	std::unique_ptr<MmdlActor> m_upActor; // ランタイムモデル選択中のみ有効.
	std::unique_ptr<AnimationEditor> m_upAnimationEditor; // アニメーション編集.
	std::unique_ptr<ActionTimelineEditor> m_upActionTimelineEditor; // 攻撃アクションJSONのタイムライン編集.

	std::vector<ModelEntry> m_ModelList; // 検出したモデル.
	std::vector<std::string> m_ModelDisplayNames; // m_ModelListと対応するDisplayNameの一覧(Combo用).
	std::string m_SelectedDisplayName; // 選択中のモデル名.
	float       m_ActionFrame;         // 外部駆動確認用のフレーム.
};
