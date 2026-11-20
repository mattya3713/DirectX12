#include "DebugDockSpace.h"

#include "99_Utility\Debug\Imgui\ImGuiManager.h"
#include "ImGui/imgui_internal.h"

// デバッグウィンドウのドック領域を描画.
void DebugDockSpace::Draw()
{
	const ImGuiViewport* viewport{ ImGui::GetMainViewport() };
	ImGui::SetNextWindowPos(viewport->WorkPos);
	ImGui::SetNextWindowSize(viewport->WorkSize);
	ImGui::SetNextWindowViewport(viewport->ID);

	const ImGuiWindowFlags host_flags{
		ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
		ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
		ImGuiWindowFlags_NoBackground };

	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::Begin("DockSpaceHost", nullptr, host_flags);
	ImGui::PopStyleVar(3);

	const ImGuiID dockspace_id{ ImGui::GetID("MainDockSpace") };

	// 保存済みレイアウトがない初回だけ、各デバッグウィンドウの標準配置を構築する.
	if (ImGui::DockBuilderGetNode(dockspace_id) == nullptr)
	{
		ImGui::DockBuilderRemoveNode(dockspace_id);
		ImGui::DockBuilderAddNode(
			dockspace_id,
			ImGuiDockNodeFlags_DockSpace | ImGuiDockNodeFlags_PassthruCentralNode);
		ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->WorkSize);

		// 常用パネルだけを配置し、他のツールは必要に応じて開く.
		ImGuiID top_area{ dockspace_id };
		const ImGuiID bottom{ ImGui::DockBuilderSplitNode(top_area, ImGuiDir_Down, 0.22f, nullptr, &top_area) };
		const ImGuiID left{ ImGui::DockBuilderSplitNode(top_area, ImGuiDir_Left, 0.18f, nullptr, &top_area) };
		const ImGuiID center{ top_area };

		// 左: 常時参照する計測パネル.
		ImGui::DockBuilderDockWindow("Profiler", left);

		// 下: ログ/コンソール.
		ImGui::DockBuilderDockWindow("Console", bottom);

		// 中央: ゲーム/シーンのビューポート.
		ImGui::DockBuilderDockWindow("Game View", center);
		ImGui::DockBuilderDockWindow(IMGUI_JP("シーンビュー###Scene View"), center);

		ImGui::DockBuilderFinish(dockspace_id);
	}

	ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_PassthruCentralNode);
	ImGui::End();
}
