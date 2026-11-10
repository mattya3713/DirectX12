#pragma once

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : ParticleSystemの発生パラメータを編集し、プリセット保存/読込/
*            : プレビュー再生を行うImGuiツール(_DEBUG限定).
**********************************************************************************/

#include <string>

#include "10_Ggraphic/20_Render/Particle/ParticleSystem.h"

class ParticleSystemEditor final
{
public:
	ParticleSystemEditor();
	~ParticleSystemEditor() = default;

	// 毎フレーム呼ぶ(DebugビルドのMainSceneから). m_bOpenがfalseの間は即returnする.
	void Draw();

	// 表示状態への参照(Debug Windowsパネルのチェックボックスから直接束縛する).
	bool& OpenRef() noexcept { return m_bOpen; }

private:
	ParticleSystem::EmitterParams m_Params;      // 編集中のパラメータ.
	std::string m_PresetName; // プリセット名.
	bool m_bOpen;        // 表示中か.
	bool m_IsSaveFailed; // 保存失敗を表示中か.
	bool m_IsLoadFailed; // 読込失敗を表示中か.
};
