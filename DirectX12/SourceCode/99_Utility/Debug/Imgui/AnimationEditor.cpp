#include "AnimationEditor.h"

#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "10_Ggraphic/90_Legacy/PMX/PMXActor.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"

// 初期化.
AnimationEditor::AnimationEditor()
	: m_IsActive		{ false }
	, m_IsSaveFailed	{ false }
	, m_ClipTable		{}
	, m_ClipName		{ "Idle" }
{
	// クリップファイルがまだない場合は空のまま始める.
	m_ClipTable.Load(AnimationClipTable::DEFAULT_FILE_PATH);
}

// PMXの編集画面を描画.
bool AnimationEditor::Draw(PMXActor& Actor)
{
	if (!m_IsActive) { return false; }

	bool step_requested = false;

	// 常に同じ初期位置に置き、他のデバッグウィンドウと重ならないようにする(初回起動時のみ).
	ImGui::SetNextWindowPos(ImVec2(500.0f, 110.0f), ImGuiCond_FirstUseEver);
	ImGui::Begin(IMGUI_JP("アニメーションエディター###Animation Editor"));

	ImGui::Text(IMGUI_JP("フレーム: %.1f / %u"), Actor.GetCurrentAnimationTime(), Actor.GetMaxFrame());

	ImGui::Separator();

	// 再生範囲・速度の調整.
	float start_frame = Actor.GetStartFrame();
	float end_frame   = Actor.GetEndFrame();
	float speed       = Actor.GetAnimationSpeed();

	ImGuiManager::Input("開始フレーム", start_frame);
	ImGuiManager::Input("終了フレーム", end_frame);
	ImGuiManager::Tweak("再生倍率", speed, 0.0f, 60.0f);

	Actor.SetPlaybackRange(start_frame, end_frame);
	Actor.SetAnimationSpeed(speed);

	ImGui::Separator();

	// 名前付きクリップとしての保存・読込.
	ImGuiManager::Input("クリップ名", m_ClipName);

	if (ImGui::Button(IMGUI_JP("クリップを保存")))
	{
		m_ClipTable.Set(m_ClipName, AnimationClipData{ start_frame, end_frame, speed });
		m_IsSaveFailed = !m_ClipTable.Save(AnimationClipTable::DEFAULT_FILE_PATH);
	}

	ImGui::SameLine();

	if (ImGui::Button(IMGUI_JP("クリップを読み込む")))
	{
		if (const AnimationClipData* p_clip = m_ClipTable.Find(m_ClipName))
		{
			Actor.SetPlaybackRange(p_clip->StartFrame, p_clip->EndFrame);
			Actor.SetAnimationSpeed(p_clip->Speed);
		}
	}

	if (m_IsSaveFailed) { ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), IMGUI_JP("クリップの保存に失敗しました。")); }

	ImGui::Separator();

	if (ImGui::Button(IMGUI_JP("1フレーム進める")))
	{
		step_requested = true;
	}

	ImGui::End();

	return step_requested;
}

// Mmdlの編集画面を描画.
void AnimationEditor::Draw(MmdlActor& Actor)
{
	if (!m_IsActive) { return; }

	// モデルを隠さないよう、開いたときだけ右へ寄せる.
	ImGui::SetNextWindowPos(ImVec2(900.0f, 110.0f), ImGuiCond_Appearing);
	ImGui::Begin(IMGUI_JP("アニメーションエディター###Animation Editor"));

	ImGuiManager::Text("クリップを選ぶと再生します(常時再生).");

	ImGui::Separator();

	const auto& clips = Actor.GetClips();
	for (size_t i = 0; i < clips.size(); ++i)
	{
		ImGui::PushID(static_cast<int>(i));
		const bool is_current = (static_cast<int>(i) == Actor.GetCurrentClipIndex());
		if (is_current) { ImGui::Text("> "); ImGui::SameLine(); }
		if (ImGui::Button(clips[i].Name.c_str()))
		{
			Actor.PlayAnimation(clips[i].Name);
		}
		ImGui::PopID();
	}

	ImGui::End();
}
