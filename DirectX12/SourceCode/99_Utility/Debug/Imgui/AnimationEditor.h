#pragma once

#include <string>

#include "10_Ggraphic/90_Legacy/PMX/AnimationClipTable.h"

class PMXActor;
class MmdlActor;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : アニメーションの再生とクリップを編集する.
**********************************************************************************/
class AnimationEditor final
{
public:
	AnimationEditor();
	~AnimationEditor() = default;

	// 起動中かどうかを切り替える.
	void Toggle() noexcept { m_IsActive = !m_IsActive; }
	// 起動中かどうか.
	bool IsActive() const noexcept { return m_IsActive; }

	// 起動中のみUIを描画する. Stepボタンが押されたらtrueを返す.
	bool Draw(PMXActor& Actor);

	// 起動中のみUIを描画する(MmdlActor用. クリップ切り替えボタンのみ、常時再生のためStepは無い).
	void Draw(MmdlActor& Actor);

private:
	bool m_IsActive;                  // 起動中.
	bool m_IsSaveFailed;              // 保存失敗の表示.
	AnimationClipTable m_ClipTable;   // 名前付きクリップ.
	std::string m_ClipName;           // 編集中のクリップ名.
};