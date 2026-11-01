#pragma once

/**********************************************************************************
* @author    : Coder(閃斬 Game View / Scene View同時表示).
* @date      : 2026/09/06.
* @brief     : 編集用カメラの描画結果を表示するパネル.
**********************************************************************************/

#include "ImGui/imgui.h"

class EditorSceneView final
{
public:
	EditorSceneView() = default;
	~EditorSceneView() = default;

	// テクスチャをPIXEL_SHADER_RESOURCEへ遷移させた後に呼ぶ.
	static void Draw();

	// 画像の表示サイズ(px).
	static ImVec2 GetContentSize() noexcept;

	// 画像部分がホバーされているか(DebugCameraの入力有無に使う. 閉じている間はfalse).
	static bool IsViewportHovered() noexcept;

	// 表示中か(閉じている間、MainScene側は2パス目の描画を丸ごと省く).
	static bool IsOpen() noexcept;

	// 表示状態への参照(Windowメニューのチェックボックスから直接束縛する).
	static bool& OpenRef() noexcept;
};
