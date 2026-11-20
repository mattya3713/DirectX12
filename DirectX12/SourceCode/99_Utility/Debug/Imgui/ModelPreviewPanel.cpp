#include "ModelPreviewPanel.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <utility>

#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MmdlRenderer.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"
#include "99_Utility/Debug/Imgui/AnimationEditor.h"
#include "99_Utility/Debug/Imgui/ActionTimelineEditor.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/String/String.h"

namespace {
	// 拡張子を小文字化して比較する.
	bool HasExtension(const std::filesystem::path& FilePath, const std::string& LowerExt)
	{
		std::string ext = FilePath.extension().string();
		std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return ext == LowerExt;
	}
}

// 初期化.
ModelPreviewPanel::ModelPreviewPanel(MmdlRenderer& Renderer)
	: m_Renderer               { Renderer }
	, m_upActor                {}
	, m_upAnimationEditor      {}
	, m_upActionTimelineEditor {}
	, m_ModelList              {}
	, m_ModelDisplayNames      {}
	, m_SelectedDisplayName    {}
	, m_ActionFrame            { 0.0f }
{
	ScanModels();
	if (!m_ModelList.empty()) {
		LoadModel(0);
	}

	m_upAnimationEditor = std::make_unique<AnimationEditor>();
	m_upAnimationEditor->Toggle(); // 常時表示する(トグルではなくデフォルトON扱い).

	m_upActionTimelineEditor = std::make_unique<ActionTimelineEditor>();
}

// 終了.
ModelPreviewPanel::~ModelPreviewPanel() = default;

// 選択画面とモデルを更新する.
void ModelPreviewPanel::Update()
{
	// モデル切り替え用のドロップダウン(見つかった全モデルが対象).
	// 他のデバッグウィンドウと重ならない初期位置(初回起動時のみ).
	ImGui::SetNextWindowPos(ImVec2(500.0f, 20.0f), ImGuiCond_FirstUseEver);
	ImGui::Begin(IMGUI_JP("プレビューモデル選択###Model Select"));
	if (!m_ModelList.empty()) {
		std::string requested_name{ m_SelectedDisplayName };
		ImGuiManager::Combo("モデル", requested_name, m_ModelDisplayNames, true);

		if (requested_name != m_SelectedDisplayName) {
			for (int i = 0; i < static_cast<int>(m_ModelList.size()); ++i) {
				if (m_ModelList[i].DisplayName == requested_name) {
					LoadModel(i);
					break;
				}
			}
		}
	}
	else {
		ImGuiManager::Text("Data\\Model\\mmdl\\mskinにMSKNが見つかりませんでした.");
	}

	const float previous_action_frame = m_ActionFrame;
	ImGuiManager::Tweak("確認フレーム", m_ActionFrame, 0.0f, 120.0f);
	ImGui::End();

	if (m_ActionFrame != previous_action_frame)
	{
		if (m_upActor) { m_upActor->SetCurrentFrame(m_ActionFrame); }
	}

	if (m_upActor) {
		// タイムラインで決めた時刻と移動を同じフレームの姿勢に反映.
		m_upAnimationEditor->Draw(*m_upActor);
		m_upActionTimelineEditor->Draw(*m_upActor, m_SelectedDisplayName == "player.mskn");
		m_upActor->Update();
	}
}

// モデルを描画する.
void ModelPreviewPanel::Draw()
{
	if (m_upActor) {
		m_upActor->Draw();
		m_upActionTimelineEditor->DrawPreviewOverlay(*m_upActor);
	}
}

// Data\Model\mmdl\mskin配下の.msknだけを再帰的に探す.
void ModelPreviewPanel::ScanModels()
{
	namespace fs = std::filesystem;

	m_ModelList.clear();
	m_ModelDisplayNames.clear();

	const fs::path mskin_root = "Data\\Model\\mmdl\\mskin";
	try {
		if (fs::exists(mskin_root)) {
			for (const auto& entry : fs::recursive_directory_iterator(mskin_root)) {
				if (!entry.is_regular_file() || !HasExtension(entry.path(), ".mskn")) { continue; }

				ModelEntry model{};
				model.FilePath    = entry.path().string();
				model.DisplayName = fs::relative(entry.path(), mskin_root).string();
				m_ModelDisplayNames.push_back(model.DisplayName);
				m_ModelList.push_back(std::move(model));
			}
		}
	}
	catch (const fs::filesystem_error& Error) {
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogError("ModelPreviewPanel: モデル検索に失敗しました: " + std::string(Error.what()));
		}
	}
}

// 選択したモデルを読み込む.
void ModelPreviewPanel::LoadModel(int Index)
{
	if (Index < 0 || Index >= static_cast<int>(m_ModelList.size())) { return; }

	// 描画済みのモデルを破棄する前に、そのモデルを使うGPU処理を待つ.
	m_Renderer.GetDirectX12().WaitForGPU();

	const ModelEntry& model{ m_ModelList[Index] };

	try {
		// 読み込みと初期設定が済むまで、表示中のモデルを保持する.
		std::string selected_name{ model.DisplayName };
		auto up_actor{ std::make_unique<MmdlActor>(std::filesystem::path{ model.FilePath }, m_Renderer) };
		const float local_height{ up_actor->GetLocalHeight() };
		const float preview_scale{ local_height > 0.0001f ? std::clamp(2.0f / local_height, 0.1f, 100.0f) : 1.0f };
		up_actor->SetWorldMatrix(DirectX::XMMatrixScaling(preview_scale, preview_scale, preview_scale));
		const auto& clips{ up_actor->GetClips() };
		if (!clips.empty()) {
			up_actor->PlayAnimation(clips.front().Name);
		}

		m_upActor = std::move(up_actor);
		m_SelectedDisplayName.swap(selected_name);
	}
	catch (const std::runtime_error& Msg) {
		// 読み込みに失敗した場合は、表示中のモデルのままにする.
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogError("ModelPreviewPanel: モデル読込に失敗しました: " + std::string(Msg.what()));
		}
	}
}
