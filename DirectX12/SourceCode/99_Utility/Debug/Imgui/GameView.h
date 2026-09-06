#pragma once

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/14.
* @brief     : ゲームカメラ視点のオフスクリーンテクスチャをImGuiパネル内に表示する
*            : (UnityのGameビューに相当. 旧SceneViewの改名).
**********************************************************************************/

#include "ImGui/imgui.h"

class GameView final
{
public:
	GameView() = default;
	~GameView() = default;

	// 毎フレーム描画(ImGuiManager::NewFrame()〜Render()の間.
	// オフスクリーンバッファがPIXEL_SHADER_RESOURCE状態になっている必要があるため).
	static void Draw();

	// Draw()で計測したパネル表示可能領域のサイズ(px)を返す.
	static ImVec2 GetContentSize() noexcept;

	// 表示中か.
	static bool IsOpen() noexcept;

	// 表示状態への参照(Windowメニューのチェックボックスから直接束縛する).
	static bool& OpenRef() noexcept;
};
