#include "DebugDockSpace.h"

#include "99_Utility\Debug\Imgui\ImGuiManager.h"
#include "99_Utility/Localization/LocalizationTable.h"
#include "ImGui/imgui_internal.h"

void DebugDockSpace::Draw()
{
	const ImGuiViewport* viewport = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(viewport->WorkPos);
	ImGui::SetNextWindowSize(viewport->WorkSize);
	ImGui::SetNextWindowViewport(viewport->ID);

	ImGuiWindowFlags host_flags =
		ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
		ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
		ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
		ImGuiWindowFlags_NoBackground;

	ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
	ImGui::Begin("DockSpaceHost", nullptr, host_flags);
	ImGui::PopStyleVar(3);

	const ImGuiID dockspace_id = ImGui::GetID("MainDockSpace");

	// 保存済みレイアウトがない初回だけ、各デバッグウィンドウの標準配置を構築する.
	if (ImGui::DockBuilderGetNode(dockspace_id) == nullptr)
	{
		ImGui::DockBuilderRemoveNode(dockspace_id);
		ImGui::DockBuilderAddNode(
			dockspace_id,
			ImGuiDockNodeFlags_DockSpace | ImGuiDockNodeFlags_PassthruCentralNode);
		ImGui::DockBuilderSetNodeSize(dockspace_id, viewport->WorkSize);

		// Unityの既定レイアウト(Hierarchy=左、Inspector=右、Project/Console=下段が画面幅いっぱい、
		// 中央がScene/Game view)に合わせ、まず下段を画面幅いっぱいに切り出してから左右を分割する.
		// MainSceneとAnimationTuningSceneは同時に存在しないため、各シーン固有のツールは
		// 役割が対応する同じ枠へ割り当て、常に「決まった場所にある」統合エンジンの見た目にする.
		ImGuiID top_area = dockspace_id;
		ImGuiID bottom   = ImGui::DockBuilderSplitNode(top_area, ImGuiDir_Down, 0.25f, nullptr, &top_area);

		ImGuiID center = top_area;
		ImGuiID left   = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left,  0.18f, nullptr, &center);
		ImGuiID right  = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.22f, nullptr, &center);
		ImGuiID left_top     = ImGui::DockBuilderSplitNode(left, ImGuiDir_Up, 0.35f, nullptr, &left);
		ImGuiID right_top    = ImGui::DockBuilderSplitNode(right, ImGuiDir_Up, 0.50f, nullptr, &right);
		ImGuiID bottom_left  = ImGui::DockBuilderSplitNode(bottom, ImGuiDir_Left, 0.35f, nullptr, &bottom);

		// 左上: 常時参照する計測パネル.
		ImGui::DockBuilderDockWindow("Profiler", left_top);

		// 左下: シーン固有のワールド/階層ツール(役割対応).
		ImGui::DockBuilderDockWindow("Scene", left);
		ImGui::DockBuilderDockWindow("Level Hierarchy", left);

		// 右上: シーン固有のアクター調整ツール(役割対応).
		ImGui::DockBuilderDockWindow("Level Inspector", right_top);
		ImGui::DockBuilderDockWindow("Animation Editor", right_top);
		ImGui::DockBuilderDockWindow(LocalizationTable::Instance().GetText("combat_tuning.title").c_str(), right_top);

		// 右下: アセット系ツール(タブでまとめる).
		ImGui::DockBuilderDockWindow("Sound Event Editor", right);
		ImGui::DockBuilderDockWindow("Particle Editor", right);

		// 下段左: ログ/コンソール系.
		ImGui::DockBuilderDockWindow("Console", bottom_left);

		// 下段右: シーン固有の選択/演出ツール(役割対応)+中央にViewport.
		ImGui::DockBuilderDockWindow("Model Select", bottom);
		ImGui::DockBuilderDockWindow("Cut Scene Editor", bottom);
		ImGui::DockBuilderDockWindow("Game View", center);
		ImGui::DockBuilderDockWindow("Scene View", center);

		ImGui::DockBuilderFinish(dockspace_id);
	}

	ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_PassthruCentralNode);
	ImGui::End();
}
