#include "CombatTuningEditor.h"

#include <cstring>
#include <filesystem>

#include "00_Game/60_Combat/CombatTuning.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/Localization/LocalizationTable.h"

namespace {
	constexpr const char* kPresetDir = "Data\\Json\\Combat";

	// 項目テーブルの内容をスライダーとして並べて編集する.
	void DrawFieldGroup(const std::vector<CombatTuningFieldRule>& Rules)
	{
		CombatTuningData& tuning = CombatTuning::Get();
		for (const CombatTuningFieldRule& rule : Rules)
		{
			ImGuiManager::Tweak(rule.Label, tuning.*rule.Field, rule.Min, rule.Max);
		}
	}

	// Boss攻撃1種分のタイミング+威力をまとめて編集するUI.
	void DrawBossAttack(const char* Label, const std::vector<CombatTuningFieldRule>& Rules)
	{
		if (!ImGui::CollapsingHeader(Label)) { return; }
		DrawFieldGroup(Rules);
	}

	// プリセット名が安全か(空文字・パス区切り・".."は任意ディレクトリ読み書きになるため拒否).
	bool IsPresetNameValid(const char* Name)
	{
		if (Name == nullptr || Name[0] == '\0') { return false; }

		const std::string name{ Name };
		if (name.find("..") != std::string::npos) { return false; }
		if (name.find('/') != std::string::npos) { return false; }
		if (name.find('\\') != std::string::npos) { return false; }
		if (name.find(':') != std::string::npos) { return false; }

		return true;
	}
}

// 初期化.
CombatTuningEditor::CombatTuningEditor()
	: m_PresetName                 { "tuning" }
	, m_WasLoadedFromMissingFile   { false }
	, m_HasFeelBaseline            { false }
	, m_FeelBaseAttackSpeed        { 1.0f }
	, m_FeelBaseRushRatio          { 1.0f }
	, m_FeelBaseHitStopScale       { 0.05f }
	, m_FeelBaseHitStopDuration    { 0.08f }
	, m_FeelTrialName              {}
	, m_InvalidInputLog            {}
	, m_WasSaveBlocked             { false }
	, m_WasSaveFailed              { false }
	, m_bOpen                      { false }
{
}

void CombatTuningEditor::Draw()
{
	if (!m_bOpen) { return; }
	ImGui::SetNextWindowPos(ImVec2(520.0f, 20.0f), ImGuiCond_FirstUseEver);
	ImGui::SetNextWindowSize(ImVec2(420.0f, 640.0f), ImGuiCond_FirstUseEver);
	// ウィンドウタイトルはローカライゼーション経由(lang ja/enで切替デモ).
	if (!ImGui::Begin(LocalizationTable::Instance().GetText("combat_tuning.title").c_str(), &m_bOpen)) { ImGui::End(); return; }

	// スライダーの直接入力(Ctrl+クリック等)で混入した負値/NaN/範囲外の値を毎フレーム検査する.
	// 弾いた項目は表示に残しつつ実値はその場で丸めるため、ゲーム参照中・保存先とも不正値は載らない.
	const CombatTuningValidationReport input_check = CombatTuningRules::Validate(CombatTuning::Get());
	if (!input_check.IsClean())
	{
		m_InvalidInputLog.clear();
		for (const CombatTuningIssue& issue : input_check.Issues)
		{
			m_InvalidInputLog += issue.Path;
			m_InvalidInputLog += ": ";
			m_InvalidInputLog += issue.Message;
			m_InvalidInputLog += '\n';
		}
		CombatTuningRules::Sanitize(CombatTuning::Get());
	}

	if (!m_InvalidInputLog.empty())
	{
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.3f, 1.0f), IMGUI_JP("直近の不正入力(自動補正済み)"));
		ImGuiManager::Text(m_InvalidInputLog.c_str());
	}

	// ----- プリセット操作 -----
	// 通常のリセットは比較の退避を捨てる(古い基準を戻さない).
	if (ImGui::Button(IMGUI_JP("既定値へリセット"))) {
		CombatTuning::ResetToDefaults();
		m_WasLoadedFromMissingFile = false;
		m_InvalidInputLog.clear();
		m_WasSaveBlocked = false;
		m_WasSaveFailed = false;
		m_HasFeelBaseline = false;
		m_FeelTrialName.clear();
	}

	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("保存")) && m_PresetName[0] != '\0' && IsPresetNameValid(m_PresetName)) {
		std::string name = m_PresetName;
		if (name.find(".json") == std::string::npos) { name += ".json"; }
		const std::filesystem::path path = std::filesystem::path(kPresetDir) / name;

		// 書き出す直前にもう一度全項目を検証する. 不正値が残っているなら保存しない.
		if (CombatTuningRules::Validate(CombatTuning::Get()).IsClean()) {
			std::error_code error{};
			std::filesystem::create_directories(path.parent_path(), error);
			m_WasSaveFailed = error || !CombatTuning::Save(path);
			if (!m_WasSaveFailed) { m_InvalidInputLog.clear(); }
			m_WasSaveBlocked = false;
		}
		else {
			m_WasSaveBlocked = true;
			m_WasSaveFailed = false;
		}
	}

	ImGui::SameLine();
	if (ImGui::Button(IMGUI_JP("読込")) && m_PresetName[0] != '\0' && IsPresetNameValid(m_PresetName)) {
		std::string name = m_PresetName;
		if (name.find(".json") == std::string::npos) { name += ".json"; }
		m_WasLoadedFromMissingFile = !CombatTuning::Load(std::filesystem::path(kPresetDir) / name);
		if (!m_WasLoadedFromMissingFile) {
			// 読み込んだ値の検査は次フレームの先頭で行われる.
			m_InvalidInputLog.clear();
			m_WasSaveBlocked = false;
			m_WasSaveFailed = false;
			// 新設定へ古い基準を戻さない.
			m_HasFeelBaseline = false;
			m_FeelTrialName.clear();
		}
	}
	if (m_WasLoadedFromMissingFile) {
		ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.2f, 1.0f), IMGUI_JP("プリセットが見つかりません"));
	}
	if (m_WasSaveBlocked) {
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.3f, 1.0f), IMGUI_JP("値が不正なため保存を中止しました"));
	}
	if (m_WasSaveFailed) {
		ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.3f, 1.0f), IMGUI_JP("プリセットの保存に失敗しました"));
	}

	// プリセット名の不正文字チェック(保存/読込ボタン押下時に表示).
	if (m_PresetName[0] != '\0' && !IsPresetNameValid(m_PresetName)) {
		ImGui::TextColored(ImVec4(1.0f, 0.3f, 0.3f, 1.0f), IMGUI_JP("プリセット名に使えない文字があります(\\ / : ..)"));
	}

	ImGui::InputText(IMGUI_JP("プリセット名"), m_PresetName, sizeof(m_PresetName));

	// 手触り比較(試験値は候補扱い. 次攻撃から反映、HSは次ヒット).
	{
		CombatTuningData& tuning = CombatTuning::Get();
		auto begin_trial = [&]() {
			if (!m_HasFeelBaseline) {
				m_FeelBaseAttackSpeed = tuning.AttackBaseSpeed;
				m_FeelBaseRushRatio = tuning.ComboRushPhaseRatio;
				m_FeelBaseHitStopScale = tuning.HitStopScale;
				m_FeelBaseHitStopDuration = tuning.HitStopDuration;
				m_HasFeelBaseline = true;
			}
			// 単独試験へ他trialを残さない.
			tuning.AttackBaseSpeed = m_FeelBaseAttackSpeed;
			tuning.ComboRushPhaseRatio = m_FeelBaseRushRatio;
			tuning.HitStopScale = m_FeelBaseHitStopScale;
			tuning.HitStopDuration = m_FeelBaseHitStopDuration;
		};
		if (ImGui::Button(IMGUI_JP("Tempo trial"))) {
			begin_trial();
			tuning.AttackBaseSpeed = 1.6f;
			m_FeelTrialName = "tempo";
		}
		ImGui::SameLine();
		if (ImGui::Button(IMGUI_JP("Lunge trial"))) {
			begin_trial();
			tuning.ComboRushPhaseRatio = 0.45f;
			m_FeelTrialName = "lunge";
		}
		ImGui::SameLine();
		if (ImGui::Button(IMGUI_JP("Impact trial"))) {
			begin_trial();
			tuning.HitStopScale = 0.02f;
			tuning.HitStopDuration = 0.07f;
			m_FeelTrialName = "impact";
		}
		if (ImGui::Button(IMGUI_JP("Combined trial"))) {
			begin_trial();
			tuning.AttackBaseSpeed = 1.6f;
			tuning.ComboRushPhaseRatio = 0.45f;
			tuning.HitStopScale = 0.02f;
			tuning.HitStopDuration = 0.07f;
			m_FeelTrialName = "combined";
		}
		ImGui::SameLine();
		if (ImGui::Button(IMGUI_JP("Restore feel"))) {
			if (m_HasFeelBaseline) {
				tuning.AttackBaseSpeed = m_FeelBaseAttackSpeed;
				tuning.ComboRushPhaseRatio = m_FeelBaseRushRatio;
				tuning.HitStopScale = m_FeelBaseHitStopScale;
				tuning.HitStopDuration = m_FeelBaseHitStopDuration;
				m_HasFeelBaseline = false;
			}
			m_FeelTrialName.clear();
		}
		if (m_HasFeelBaseline && !m_FeelTrialName.empty()) {
			ImGui::Text("Trial: %s", m_FeelTrialName.c_str());
			ImGui::TextUnformatted(IMGUI_JP("次の攻撃から(HSは次ヒット)"));
		}
		else {
			ImGui::Text(IMGUI_JP("比較trial未試験"));
		}
		ImGui::TextUnformatted(IMGUI_JP("比較用の候補値(見た目は未確認)"));
	}

	ImGui::Separator();

	// ----- Player攻撃(コンボ) -----
	if (ImGui::CollapsingHeader(IMGUI_JP("Player: コンボ"), ImGuiTreeNodeFlags_DefaultOpen))
	{
		DrawFieldGroup(CombatTuningRules::PlayerCombo());
	}

	// ----- Player防御 -----
	if (ImGui::CollapsingHeader(IMGUI_JP("Player: パリィ/回避")))
	{
		DrawFieldGroup(CombatTuningRules::ParryDodge());
	}

	// ----- 演出 -----
	if (ImGui::CollapsingHeader(IMGUI_JP("ヒットストップ/スロー")))
	{
		DrawFieldGroup(CombatTuningRules::HitStopSlow());
	}

	// ----- Boss攻撃 -----
	DrawBossAttack(IMGUI_JP("Boss: 攻撃1(boss_attack1)"), CombatTuningRules::BossAttack1());

	DrawBossAttack(IMGUI_JP("Boss: 攻撃2(boss_attack2)"), CombatTuningRules::BossAttack2());

	DrawBossAttack(IMGUI_JP("Boss: ビーム"), CombatTuningRules::BossBeam());

	if (ImGui::CollapsingHeader(IMGUI_JP("Boss: 跳躍攻撃")))
	{
		DrawFieldGroup(CombatTuningRules::BossJump());
	}

	DrawBossAttack(IMGUI_JP("Boss: 回転攻撃"), CombatTuningRules::BossSpin());

	ImGui::End();
}
