#include "stdafx.h"
#include "SoundEventEditor.h"

#include <filesystem>
#include <fstream>
#include <utility>

#include "ImGuiManager.h"
#include "99_Utility/Debug/Log/DebugLog.h"
#include "99_Utility/FileManager/FileManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/Sound/SoundManager.h"

namespace {

	constexpr const char* JSON_DIRECTORY = "Data/Json/SoundEvent"; // プリセットの保存先.

	// ファイル名だけを受け付け、プリセットフォルダ内のパスを作る.
	std::filesystem::path PresetPath(const std::string& Name)
	{
		if (Name.empty() || Name.find_first_of("/\\:") != std::string::npos) { return {}; }
		return std::filesystem::path{ JSON_DIRECTORY } / (Name + ".json");
	}

	// イベントの設定をJSONに変換する.
	nlohmann::json EventToJson(const SoundEventEditor::SoundEventData& Event)
	{
		return {
			{ "Name",       Event.Name },
			{ "FileName",   Event.FileName },
			{ "Volume",     Event.Volume },
			{ "Pitch",      Event.Pitch },
			{ "MaxVoices",  Event.MaxVoices },
			{ "Cooldown",   Event.Cooldown },
			{ "IsLoop",     Event.IsLoop },
		};
	}

	// JSONからイベントの設定を読み取る.
	SoundEventEditor::SoundEventData EventFromJson(const nlohmann::json& JsonData)
	{
		SoundEventEditor::SoundEventData event{};
		event.Name      = JsonData.value("Name", "");
		event.FileName  = JsonData.value("FileName", "");
		event.Volume    = JsonData.value("Volume", 1.0f);
		event.Pitch     = JsonData.value("Pitch", 1.0f);
		event.MaxVoices = JsonData.value("MaxVoices", 1);
		event.Cooldown  = JsonData.value("Cooldown", 0.1f);
		event.IsLoop    = JsonData.value("IsLoop", false);
		return event;
	}

	// デバッグログが利用できる場合にメッセージを出す.
	void LogToConsole(const std::string& Message)
	{
		if (DebugLog* p_debug_log = ServiceLocator::Get<DebugLog>()) {
			p_debug_log->LogInfo(Message);
		}
	}

}

// 初期化.
SoundEventEditor::SoundEventEditor()
	: m_Events       {}
	, m_Selected     { -1 }
	, m_PresetName   { "sound_events" }
	, m_LastPlayed   {}
	, m_bOpen        { false }
	, m_IsSaveFailed { false }
	, m_IsLoadFailed { false }
{
	LoadDefaultPresets();
}

// 既定のプリセットファイルが存在する場合に読み込む.
bool SoundEventEditor::LoadDefaultPresets()
{
	const auto path{ PresetPath(m_PresetName) };
	if (path.empty()) { return false; }

	std::error_code error{};
	if (!std::filesystem::exists(path, error) || error) { return false; }
	return LoadPresets();
}

// 編集画面を表示する.
void SoundEventEditor::Draw()
{
	if (!m_bOpen) { return; }
	if (!ImGui::Begin(IMGUI_JP("効果音エディター###Sound Event Editor"), &m_bOpen)) {
		ImGui::End();
		return;
	}

	// イベント一覧.
	if (ImGui::BeginListBox("##Events", ImVec2(-1.0f, 120.0f))) {
		for (size_t i = 0; i < m_Events.size(); ++i) {
			const bool is_selected = (static_cast<int>(i) == m_Selected);
			if (ImGui::Selectable(m_Events[i].Name.c_str(), is_selected)) {
				m_Selected = static_cast<int>(i);
			}
		}
		ImGui::EndListBox();
	}

	if (ImGui::Button(IMGUI_JP("イベント追加"))) {
		SoundEventData event{};
		char buffer[32]{};
		std::snprintf(buffer, sizeof(buffer), "event_%zu", m_Events.size());
		event.Name = buffer;
		m_Events.push_back(std::move(event));
		m_Selected = static_cast<int>(m_Events.size()) - 1;
	}
	ImGui::SameLine();
	if (m_Selected >= 0 && static_cast<std::size_t>(m_Selected) < m_Events.size() && ImGui::Button(IMGUI_JP("イベント削除"))) {
		m_Events.erase(m_Events.begin() + m_Selected);
		m_Selected = -1;
	}

	// 選択中イベントの編集.
	if (m_Selected >= 0 && m_Selected < static_cast<int>(m_Events.size()))
	{
		SoundEventData& event = m_Events[m_Selected];

		ImGui::Separator();

		char name_buffer[64]{};
		event.Name.copy(name_buffer, sizeof(name_buffer) - 1);
		if (ImGui::InputText(IMGUI_JP("イベント名"), name_buffer, sizeof(name_buffer))) { event.Name = name_buffer; }

		char file_buffer[128]{};
		event.FileName.copy(file_buffer, sizeof(file_buffer) - 1);
		if (ImGui::InputText(IMGUI_JP("音声ファイル(拡張子無し)"), file_buffer, sizeof(file_buffer))) { event.FileName = file_buffer; }

		ImGui::SliderFloat(IMGUI_JP("音量"), &event.Volume, 0.0f, 1.0f, "%.2f");
		ImGui::SliderFloat(IMGUI_JP("ピッチ(戦闘再生)"), &event.Pitch, 0.5f, 2.0f, "%.2f");
		ImGui::InputInt(IMGUI_JP("同時再生数上限(戦闘再生)"), &event.MaxVoices);
		ImGui::DragFloat(IMGUI_JP("クールダウン(秒)"), &event.Cooldown, 0.01f, 0.0f, 10.0f, "%.2f");
		ImGui::Checkbox(IMGUI_JP("ループ"), &event.IsLoop);

		if (ImGui::Button(IMGUI_JP("試聴")) && !event.FileName.empty())
		{
			if (SoundManager* p_sound_manager = ServiceLocator::Get<SoundManager>()) {
				p_sound_manager->Play(event.FileName, event.IsLoop, event.Volume);
			}
		}
		ImGui::SameLine();
		if (ImGui::Button(IMGUI_JP("停止")) && !event.FileName.empty())
		{
			if (SoundManager* p_sound_manager = ServiceLocator::Get<SoundManager>()) {
				p_sound_manager->Stop(event.FileName);
			}
		}
	}

	ImGui::Separator();

	// プリセット保存/読込.
	char preset_buffer[128]{};
	m_PresetName.copy(preset_buffer, sizeof(preset_buffer) - 1);
	if (ImGui::InputText(IMGUI_JP("プリセット名"), preset_buffer, sizeof(preset_buffer))) {
		m_PresetName = preset_buffer;
	}

	if (ImGui::Button(IMGUI_JP("プリセット保存"))) {
		m_IsSaveFailed = !SavePresets();
	}
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("プリセット読込"))) {
		m_IsLoadFailed = !LoadPresets();
	}

	if (m_IsSaveFailed) {
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), IMGUI_JP("保存失敗"));
	}
	if (m_IsLoadFailed) {
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f), IMGUI_JP("読込失敗"));
	}

	ImGui::End();
}

// Combat等からイベント名指定で再生する(Cooldown判定込み. 未定義なら何もしない).
void SoundEventEditor::PlayCombatEvent(const char* Name)
{
	if (!Name) { return; }
	SoundEventEditor* p_editor = ServiceLocator::Get<SoundEventEditor>();
	if (!p_editor) { return; }

	for (SoundEventData& event : p_editor->m_Events)
	{
		if (event.Name == Name)
		{
			p_editor->PlayEvent(event);
			return;
		}
	}
}

// イベント名を指定して再生中の音を停止する.
void SoundEventEditor::StopCombatEvent(const char* Name)
{
	if (!Name) { return; }
	SoundEventEditor* p_editor = ServiceLocator::Get<SoundEventEditor>();
	if (!p_editor) { return; }

	for (const SoundEventData& event : p_editor->m_Events)
	{
		if (event.Name == Name)
		{
			if (SoundManager* p_sound_manager = ServiceLocator::Get<SoundManager>()) {
				p_sound_manager->Stop(event.FileName);
			}
			return;
		}
	}
}

// 戦闘イベントを再生し、再生要求の間隔と同時再生数を制限する.
void SoundEventEditor::PlayEvent(const SoundEventData& Event)
{
	const auto now{ std::chrono::steady_clock::now() };

	// クールダウン判定(経過不十分ならスキップ).
	const auto it = m_LastPlayed.find(Event.Name);
	if (it != m_LastPlayed.end())
	{
		const float elapsed = std::chrono::duration<float>(now - it->second).count();
		if (elapsed < Event.Cooldown)
		{
			LogToConsole("SoundEvent: cooldown skip: " + Event.Name);
			return;
		}
	}

	SoundManager* p_sound_manager = ServiceLocator::Get<SoundManager>();

	if (!Event.FileName.empty() && p_sound_manager)
	{
		// 同時再生数上限(SoundManagerのアクティブボイスカウントで判定).
		if (p_sound_manager->GetActiveVoiceCount(Event.FileName) >= Event.MaxVoices)
		{
			LogToConsole("SoundEvent: max voices reached: " + Event.Name);
		}
		else
		{
			p_sound_manager->PlayEx(Event.FileName, Event.Volume, Event.Pitch, Event.IsLoop);
		}
	}

	// 再生できなかった場合も、次の要求まで間隔を空ける.
	m_LastPlayed.insert_or_assign(Event.Name, now);
}

// プリセットを保存する.
bool SoundEventEditor::SavePresets() const
{
	const auto path{ PresetPath(m_PresetName) };
	if (path.empty()) { return false; }

	std::error_code error{};
	std::filesystem::create_directories(path.parent_path(), error);
	if (error) { return false; }

	nlohmann::json events = nlohmann::json::array();
	for (const SoundEventData& event : m_Events) {
		events.push_back(EventToJson(event));
	}

	const nlohmann::json data = { { "Events", std::move(events) } };
	return FileManager::JsonSave(path, data);
}

// プリセットを読み込む.
bool SoundEventEditor::LoadPresets()
{
	const auto path{ PresetPath(m_PresetName) };
	if (path.empty()) { return false; }

	std::ifstream file{ path };
	if (!file) { return false; }

	// 構文エラーも画面上の読み込み失敗として扱う.
	const nlohmann::json data = nlohmann::json::parse(file, nullptr, false);
	const auto entries{ data.find("Events") };
	if (entries == data.end() || !entries->is_array()) { return false; }

	std::vector<SoundEventData> events{};
	try {
		for (const nlohmann::json& event_json : *entries) {
			events.push_back(EventFromJson(event_json));
		}
	}
	catch (const nlohmann::json::exception&) {
		return false;
	}
	m_Events = std::move(events);
	m_Selected = -1;

	return true;
}
