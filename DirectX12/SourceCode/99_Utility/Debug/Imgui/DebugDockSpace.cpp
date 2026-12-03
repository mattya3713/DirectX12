#include "DebugDockSpace.h"

#include "99_Utility\Debug\Imgui\ImGuiManager.h"
#include "ImGui/imgui_internal.h"

namespace
{
	struct TabDrag
	{
		ImGuiID WindowId; // 移動するウィンドウ.
		int Order;        // ドラッグを始めた位置.
		int Frame;        // ドラッグを確認したフレーム.
	};

	TabDrag s_TabDrag{};

	// マウス位置にある表示中のドック枠を探す.
	ImGuiDockNode* FindDropNode(ImGuiDockNode* pNode)
	{
		if (!pNode || !pNode->IsVisible || !pNode->Rect().Contains(ImGui::GetIO().MousePos)) { return nullptr; }
		if (pNode->IsLeafNode()) { return pNode; }
		if (auto* p_node = FindDropNode(pNode->ChildNodes[0])) { return p_node; }
		return FindDropNode(pNode->ChildNodes[1]);
	}

	// ドロップ先の枠がある場合だけ、タブを移す.
	void FinishTabDrag(ImGuiDockNode* pRoot)
	{
		if (s_TabDrag.WindowId == 0) { return; }

		ImGuiContext& context{ *ImGui::GetCurrentContext() };
		auto* p_window{ ImGui::FindWindowByID(s_TabDrag.WindowId) };
		if (s_TabDrag.Frame != context.FrameCount - 1 || !p_window || !p_window->DockNode ||
			ImGui::DockNodeGetRootNode(p_window->DockNode) != pRoot)
		{
			s_TabDrag = {};
			return;
		}
		if (!ImGui::IsMouseReleased(ImGuiMouseButton_Left)) { return; }

		const int original_order{ s_TabDrag.Order };
		s_TabDrag = {};
		if (!ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left, -1.0f)) { return; }

		auto* p_source{ p_window->DockNode };
		auto* p_target{ FindDropNode(pRoot) };
		if (p_target && p_target != p_source)
		{
			// 元枠が空になる場合も、移動先の枠を消さずに付け替える.
			ImGui::DockContextProcessUndockWindow(&context, p_window, false);
			ImGui::DockBuilderDockWindow(p_window->Name, p_target->ID);
			p_target->SelectedTabId = p_window->TabId;
			if (p_target->TabBar) { p_target->TabBar->NextSelectedTabId = p_window->TabId; }
			ImGui::MarkIniSettingsDirty();
		}
		else if (!p_target && p_source->TabBar)
		{
			// 枠外なら、並べ替え途中のタブもドラッグ前の位置へ戻す.
			auto* p_bar{ p_source->TabBar };
			p_bar->ReorderRequestTabId = 0;
			auto* p_tab{ ImGui::TabBarFindTabByID(p_bar, p_window->TabId) };
			if (p_tab)
			{
				const int offset{ original_order - ImGui::TabBarGetTabOrder(p_bar, p_tab) };
				if (offset != 0) { ImGui::TabBarQueueReorder(p_bar, p_tab, offset); }
			}
		}
	}

	// ドック枠のタブをつかんだときだけ、移動先を表示する.
	void TrackTabDrag(ImGuiDockNode* pRoot)
	{
		ImGuiContext& context{ *ImGui::GetCurrentContext() };
		auto* p_window{ context.ActiveIdWindow };
		if (!ImGui::IsMouseDown(ImGuiMouseButton_Left) || context.ActiveIdMouseButton != ImGuiMouseButton_Left ||
			!p_window || context.ActiveId != p_window->TabId || !p_window->DockNode ||
			!p_window->DockNode->TabBar || (p_window->Flags & ImGuiWindowFlags_NoMove) != 0 ||
			ImGui::DockNodeGetRootNode(p_window->DockNode) != pRoot)
		{
			s_TabDrag = {};
			return;
		}

		auto* p_bar{ p_window->DockNode->TabBar };
		auto* p_tab{ ImGui::TabBarFindTabByID(p_bar, p_window->TabId) };
		if (!p_tab) { return; }
		if (s_TabDrag.WindowId != p_window->ID)
		{
			s_TabDrag.WindowId = p_window->ID;
			s_TabDrag.Order = ImGui::TabBarGetTabOrder(p_bar, p_tab);
		}
		s_TabDrag.Frame = context.FrameCount;

		const auto* p_target{ FindDropNode(pRoot) };
		if (p_target && p_target != p_window->DockNode && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
		{
			const ImRect rect{ p_target->Rect() };
			ImGui::GetForegroundDrawList()->AddRect(rect.Min, rect.Max, ImGui::GetColorU32(ImGuiCol_DragDropTarget), 0.0f, 0, 2.0f);
		}
	}
}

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

	constexpr ImGuiDockNodeFlags DOCK_FLAGS{ ImGuiDockNodeFlags_PassthruCentralNode | ImGuiDockNodeFlags_NoUndocking };
	FinishTabDrag(ImGui::DockBuilderGetNode(dockspace_id));
	ImGui::DockSpace(dockspace_id, ImVec2(0.0f, 0.0f), DOCK_FLAGS);
	TrackTabDrag(ImGui::DockBuilderGetNode(dockspace_id));
	ImGui::End();
}
