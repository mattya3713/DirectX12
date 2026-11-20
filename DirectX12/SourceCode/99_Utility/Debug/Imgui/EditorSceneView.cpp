#include "EditorSceneView.h"

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace
{
	ImVec2 s_ContentSize{ 0.0f, 0.0f };
	// 二重描画を避け、使うときだけ開く.
	bool s_IsOpen{ false };
	bool s_IsHovered{ false };
}

// 編集用カメラの画面を表示.
void EditorSceneView::Draw()
{
	if (!s_IsOpen)
	{
		s_IsHovered = false;
		return;
	}

	ImGuiManager* p_imgui_manager = ServiceLocator::Get<ImGuiManager>();
	if (!p_imgui_manager) { return; }

	ImGui::SetNextWindowSize(ImVec2(640.0f, 360.0f), ImGuiCond_FirstUseEver);
	ImGui::Begin(IMGUI_JP("シーンビュー###Scene View"), &s_IsOpen);

	const D3D12_GPU_DESCRIPTOR_HANDLE gpu_handle = p_imgui_manager->GetEditorSceneTextureGpuHandle();
	const ImTextureID texture_id = reinterpret_cast<ImTextureID>(gpu_handle.ptr);

	bool is_image_hovered{ false };
	const ImVec2 available = ImGui::GetContentRegionAvail();
	if (available.x > 0.0f && available.y > 0.0f)
	{
		DirectX12* p_dx12 = ServiceLocator::Get<DirectX12>();
		if (p_dx12)
		{
			p_dx12->RequestEditorSceneColorResize(
				static_cast<UINT>(available.x), static_cast<UINT>(available.y));
		}

		s_ContentSize = available;

		ImGui::Image(texture_id, available);
		is_image_hovered = ImGui::IsItemHovered();
	}

	s_IsHovered = is_image_hovered;

	ImGui::End();
}

// 画像の表示サイズを取得.
ImVec2 EditorSceneView::GetContentSize() noexcept
{
	return s_ContentSize;
}

// 画像上にカーソルがあるか確認.
bool EditorSceneView::IsViewportHovered() noexcept
{
	return s_IsOpen && s_IsHovered;
}

// パネルの表示状態を取得.
bool EditorSceneView::IsOpen() noexcept
{
	return s_IsOpen;
}

// メニュー操作用の表示状態を取得.
bool& EditorSceneView::OpenRef() noexcept
{
	return s_IsOpen;
}
