#include "stdafx.h"
#include "ParticleSystemEditor.h"

#include <filesystem>
#include <fstream>
#include <utility>

#include "ImGuiManager.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "99_Utility/FileManager/FileManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {
	constexpr const char* JSON_DIRECTORY = "Data/Json/Particle"; // プリセットの保存先.

	// ファイル名だけを受け付け、プリセットフォルダ内のパスを作る.
	std::filesystem::path PresetPath(const std::string& Name)
	{
		if (Name.empty() || Name.find_first_of("/\\:") != std::string::npos) { return {}; }
		return std::filesystem::path{ JSON_DIRECTORY } / (Name + ".json");
	}

	nlohmann::json ParamsToJson(const ParticleSystem::EmitterParams& Params)
	{
		return {
			{ "Count",        Params.Count },
			{ "SpeedMin",     Params.SpeedMin },
			{ "SpeedMax",     Params.SpeedMax },
			{ "LifeTimeMin",  Params.LifeTimeMin },
			{ "LifeTimeMax",  Params.LifeTimeMax },
			{ "Size",         Params.Size },
			{ "GravityScale", Params.GravityScale },
			{ "Color",        nlohmann::json::array({ Params.Color.x, Params.Color.y, Params.Color.z, Params.Color.w }) },
			{ "TextureName",  Params.TextureName },
		};
	}

	bool ParamsFromJson(const nlohmann::json& JsonData, ParticleSystem::EmitterParams& OutParams)
	{
		ParticleSystem::EmitterParams params = OutParams;
		try {
			params.Count        = JsonData.value("Count", params.Count);
			params.SpeedMin     = JsonData.value("SpeedMin", params.SpeedMin);
			params.SpeedMax     = JsonData.value("SpeedMax", params.SpeedMax);
			params.LifeTimeMin  = JsonData.value("LifeTimeMin", params.LifeTimeMin);
			params.LifeTimeMax  = JsonData.value("LifeTimeMax", params.LifeTimeMax);
			params.Size         = JsonData.value("Size", params.Size);
			params.GravityScale = JsonData.value("GravityScale", params.GravityScale);

			if (JsonData.contains("Color") && JsonData["Color"].is_array() && JsonData["Color"].size() >= 4) {
				params.Color.x = JsonData["Color"][0].get<float>();
				params.Color.y = JsonData["Color"][1].get<float>();
				params.Color.z = JsonData["Color"][2].get<float>();
				params.Color.w = JsonData["Color"][3].get<float>();
			}
			params.TextureName = JsonData.value("TextureName", "");
		}
		catch (const nlohmann::json::exception&) {
			return false;
		}
		OutParams = std::move(params);
		return true;
	}

	/**********************************************************
	* @brief     : パーティクル設定をプリセットへ保存する.
	* @param[in] : Name   拡張子を付ける前のプリセット名.
	* @param[in] : Params 保存する設定.
	* @return    : bool   保存に成功した場合はtrue.
	**********************************************************/
	bool SavePreset(const std::string& Name, const ParticleSystem::EmitterParams& Params)
	{
		const auto path{ PresetPath(Name) };
		if (path.empty()) { return false; }

		std::error_code error{};
		std::filesystem::create_directories(path.parent_path(), error);
		return !error && FileManager::JsonSave(path, ParamsToJson(Params));
	}

	/**********************************************************
	* @brief     : プリセットの読み込みに成功した場合だけ設定を反映する.
	* @param[in] : Name      拡張子を付ける前のプリセット名.
	* @param[out]: OutParams 読み込んだ設定.
	* @return    : bool      読み込みに成功した場合はtrue.
	**********************************************************/
	bool LoadPreset(const std::string& Name, ParticleSystem::EmitterParams& OutParams)
	{
		const auto path{ PresetPath(Name) };
		if (path.empty()) { return false; }

		std::ifstream file{ path };
		if (!file) { return false; }

		// 構文エラーも画面上の読み込み失敗として扱う.
		const nlohmann::json data = nlohmann::json::parse(file, nullptr, false);
		return data.is_object() && ParamsFromJson(data, OutParams);
	}
}

// 初期化.
ParticleSystemEditor::ParticleSystemEditor()
	: m_Params       {}
	, m_PresetName   { "default_hit" }
	, m_bOpen        { false }
	, m_IsSaveFailed { false }
	, m_IsLoadFailed { false }
{
}

// 編集画面を表示する.
void ParticleSystemEditor::Draw()
{
	if (!m_bOpen) { return; }
	if (!ImGui::Begin("Particle Editor", &m_bOpen)) {
		ImGui::End();
		return;
	}

	ParticleSystem::EmitterParams params = m_Params;

	// 発生パラメータ.
	ImGui::SliderInt(IMGUI_JP("発生数"), &params.Count, 1, 64);
	ImGui::DragFloat(IMGUI_JP("速度(最小)"), &params.SpeedMin, 0.05f, 0.0f, 20.0f, "%.2f");
	ImGui::DragFloat(IMGUI_JP("速度(最大)"), &params.SpeedMax, 0.05f, 0.0f, 30.0f, "%.2f");
	if (params.SpeedMax < params.SpeedMin) { params.SpeedMax = params.SpeedMin; }
	ImGui::DragFloat(IMGUI_JP("寿命(最小秒)"), &params.LifeTimeMin, 0.01f, 0.05f, 5.0f, "%.2f");
	ImGui::DragFloat(IMGUI_JP("寿命(最大秒)"), &params.LifeTimeMax, 0.01f, 0.05f, 10.0f, "%.2f");
	if (params.LifeTimeMax < params.LifeTimeMin) { params.LifeTimeMax = params.LifeTimeMin; }
	ImGui::DragFloat(IMGUI_JP("サイズ"), &params.Size, 0.005f, 0.01f, 1.0f, "%.3f");
	ImGui::DragFloat(IMGUI_JP("重力係数"), &params.GravityScale, 0.02f, 0.0f, 5.0f, "%.2f");
	ImGui::ColorEdit4(IMGUI_JP("色"), &params.Color.x);

	char texture_buffer[128] = {};
	params.TextureName.copy(texture_buffer, sizeof(texture_buffer) - 1);
	if (ImGui::InputText(IMGUI_JP("テクスチャ名(保存のみ)"), texture_buffer, sizeof(texture_buffer))) {
		params.TextureName = texture_buffer;
	}

	m_Params = std::move(params);

	ImGui::Separator();

	// プレビュー操作.
	if (ImGui::Button(IMGUI_JP("プレビュー再生"))) {
		if (ParticleSystem* p_particle_system = ServiceLocator::Get<ParticleSystem>()) {
			p_particle_system->SetEmitterParams(m_Params);

			DirectX::XMFLOAT3 position = { 0.0f, 1.0f, 0.0f };
			if (Player* p_player = ServiceLocator::Get<Player>()) { position = p_player->GetPosition(); position.y += 1.0f; }
			p_particle_system->SpawnHitEffect(position);
		}
	}
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("停止"))) {
		if (ParticleSystem* p_particle_system = ServiceLocator::Get<ParticleSystem>()) {
			p_particle_system->ClearParticles();
		}
	}

	ImGui::Separator();

	// プリセット保存/読込.
	char name_buffer[128] = {};
	m_PresetName.copy(name_buffer, sizeof(name_buffer) - 1);
	if (ImGui::InputText(IMGUI_JP("プリセット名"), name_buffer, sizeof(name_buffer))) {
		m_PresetName = name_buffer;
	}

	if (ImGui::Button(IMGUI_JP("プリセット保存")) && !m_PresetName.empty()) {
		m_IsSaveFailed = !SavePreset(m_PresetName, m_Params);
	}
	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("プリセット読込")) && !m_PresetName.empty()) {
		const bool is_loaded{ LoadPreset(m_PresetName, m_Params) };
		m_IsLoadFailed = !is_loaded;
		if (is_loaded) {
			if (ParticleSystem* p_particle_system = ServiceLocator::Get<ParticleSystem>()) {
				p_particle_system->SetEmitterParams(m_Params);
			}
		}
	}

	if (m_IsSaveFailed) { ImGui::TextColored({ 1.0f, 0.4f, 0.4f, 1.0f }, IMGUI_JP("保存に失敗しました")); }
	if (m_IsLoadFailed) { ImGui::TextColored({ 1.0f, 0.4f, 0.4f, 1.0f }, IMGUI_JP("読込に失敗しました")); }

	ImGui::End();
}
