#include "DebugDockSpace.h"

#include "99_Utility\Debug\Imgui\ImGuiManager.h"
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

		// 「基本の開発がしやすい画面」= 常時使う最小限のパネルだけを固定配置し、
		// 残りは全部埋め尽くさない. 以前は全ツール(12枠)を6領域に事前配置していたが、
		// 既定で開くパネルが多すぎて画面が細切れタブの塊になり、逆に使いづらかった
		// (「これが見やすいわけない」フィードバック). 個別ツールは既定で閉じておき
		// (LevelEditor/CombatTuningEditor/SoundEventEditor/ParticleSystemEditor/
		// CutSceneEditor. 各.h参照)、Windowメニューから開いた時だけフロート表示され、
		// 使う人が好きな位置へドラッグして固定すればそれ以降その配置が記憶される.
		ImGuiID top_area = dockspace_id;
		ImGuiID bottom = ImGui::DockBuilderSplitNode(top_area, ImGuiDir_Down, 0.22f, nullptr, &top_area);
		ImGuiID left   = ImGui::DockBuilderSplitNode(top_area, ImGuiDir_Left, 0.18f, nullptr, &top_area);
		ImGuiID center = top_area;

		// 左: 常時参照する計測パネル.
		ImGui::DockBuilderDockWindow("Profiler", left);

		// 下: ログ/コンソール.
		ImGui::DockBuilderDockWindow("Console", bottom);

		// 中央: ゲーム/シーンのビューポート.
		ImGui::DockBuilderDockWindow("Game View", center);
		ImGui::DockBuilderDockWindow("Scene View", center);

		ImGui::DockBuilderFinish(dockspace_id);
	}

	ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_PassthruCentralNode);
	ImGui::End();
}
