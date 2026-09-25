#include "EditorSceneView.h"

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace
{
	ImVec2 s_ContentSize = { 0.0f, 0.0f };
	// 既定で閉じておく: Scene Viewが開いていると毎フレーム2回(Game View分+Scene View分)
	// シーン全体を描画するコストが常時かかり、通常プレイ中も60fps予算ギリギリの描画時間
	// (実測15〜17ms/フレーム)が張り付いてアニメーションが常時ガタつく原因になっていた.
	// エディター用途で使う時だけWindow/Layoutメニューから開く運用にする.
	bool s_IsOpen = false;
	bool s_IsHovered = false;
}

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
	ImGui::Begin("Scene View", &s_IsOpen);

	const D3D12_GPU_DESCRIPTOR_HANDLE gpu_handle = p_imgui_manager->GetEditorSceneTextureGpuHandle();
	const ImTextureID texture_id = reinterpret_cast<ImTextureID>(gpu_handle.ptr);

	bool is_image_hovered = false;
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

ImVec2 EditorSceneView::GetContentSize() noexcept
{
	return s_ContentSize;
}

bool EditorSceneView::IsViewportHovered() noexcept
{
	return s_IsOpen && s_IsHovered;
}

bool EditorSceneView::IsOpen() noexcept
{
	return s_IsOpen;
}

bool& EditorSceneView::OpenRef() noexcept
{
	return s_IsOpen;
}
