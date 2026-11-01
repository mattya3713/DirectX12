#pragma once

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/14.
* @brief     : ゲームカメラの描画結果を表示するパネル.
**********************************************************************************/

#include "ImGui/imgui.h"

class GameView final
{
public:
	GameView() = default;
	~GameView() = default;

	// テクスチャをPIXEL_SHADER_RESOURCEへ遷移させた後に呼ぶ.
	static void Draw();

	// 画像の表示サイズ(px).
	static ImVec2 GetContentSize() noexcept;

	// 表示中か.
	static bool IsOpen() noexcept;

	// 表示状態への参照(Windowメニューのチェックボックスから直接束縛する).
	static bool& OpenRef() noexcept;
};
