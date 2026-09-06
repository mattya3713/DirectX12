#pragma once

/**********************************************************************************
* @author    : Coder(閃斬 Game View / Scene View同時表示).
* @date      : 2026/09/06.
* @brief     : DebugCamera視点の2系統目オフスクリーンテクスチャをImGuiパネル内に
*            : 表示する(UnityのSceneビューに相当. GameViewと対).
*            : パネル上のホバー状態を公開し、MainScene側がDebugCameraの入力有無に使う.
**********************************************************************************/

#include "ImGui/imgui.h"

class EditorSceneView final
{
public:
	EditorSceneView() = default;
	~EditorSceneView() = default;

	// 毎フレーム描画(ImGuiManager::NewFrame()〜Render()の間.
	// オフスクリーンバッファがPIXEL_SHADER_RESOURCE状態になっている必要があるため).
	static void Draw();

	// Draw()で計測したパネル表示可能領域のサイズ(px)を返す.
	static ImVec2 GetContentSize() noexcept;

	// 画像部分がホバーされているか(DebugCameraの入力有無に使う. 閉じている間はfalse).
	static bool IsViewportHovered() noexcept;

	// 表示中か(閉じている間、MainScene側は2パス目の描画を丸ごと省く).
	static bool IsOpen() noexcept;

	// 表示状態への参照(Windowメニューのチェックボックスから直接束縛する).
	static bool& OpenRef() noexcept;
};
