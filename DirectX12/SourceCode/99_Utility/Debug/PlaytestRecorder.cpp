#include "PlaytestRecorder.h"

#if _DEBUG

#include "PlaytestRecorderCsv.h"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <sstream>

#include "ImGui/imgui.h"

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateID.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/BossStateID.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

namespace {

	const char* ToString(PlayerState::eID Id)
	{
		switch (Id)
		{
		case PlayerState::eID::None:          return "None";
		case PlayerState::eID::Idle:          return "Idle";
		case PlayerState::eID::Run:           return "Run";
		case PlayerState::eID::AttackCombo_0: return "AttackCombo_0";
		case PlayerState::eID::AttackCombo_1: return "AttackCombo_1";
		case PlayerState::eID::AttackCombo_2: return "AttackCombo_2";
		case PlayerState::eID::Parry:         return "Parry";
		case PlayerState::eID::DodgeExecute:  return "DodgeExecute";
		case PlayerState::eID::KnockBack:     return "KnockBack";
		case PlayerState::eID::SpecialMove:   return "SpecialMove";
		default:                              return "(Unknown)";
		}
	}

	const char* ToString(BossState::eID Id)
	{
		switch (Id)
		{
		case BossState::eID::None:          return "None";
		case BossState::eID::Idle:          return "Idle";
		case BossState::eID::Move:          return "Move";
		case BossState::eID::Attack:        return "Attack";
		case BossState::eID::Attack2:       return "Attack2";
		case BossState::eID::BeamAttack:    return "BeamAttack";
		case BossState::eID::JumpAttack:    return "JumpAttack";
		case BossState::eID::SpinAttack:    return "SpinAttack";
		case BossState::eID::ParryReaction: return "ParryReaction";
		case BossState::eID::Dead:          return "Dead";
		case BossState::eID::MoveContinue:  return "MoveContinue";
		case BossState::eID::Shout:         return "Shout";
		case BossState::eID::JumpOnly:      return "JumpOnly";
		case BossState::eID::Throwing:      return "Throwing";
		default:                            return "(Unknown)";
		}
	}

	// 現在時刻から保存ファイル名を生成する.
	std::string MakeSavePath()
	{
		const std::time_t now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
		std::tm local_time{};
		localtime_s(&local_time, &now);

		std::ostringstream stream;
		stream << "PlaytestLogs/Playtest_"
			<< std::put_time(&local_time, "%Y%m%d_%H%M%S");
		return stream.str();
	}


} // namespace

// 初期化.
PlaytestRecorder::PlaytestRecorder()
	: m_CsvLines        {}
	, m_Events          {}
	, m_Frame           { 0 }
	, m_ElapsedTime     { 0.0f }
	, m_PrevPlayerHp    { -1.0f }
	, m_PrevBossHp      { -1.0f }
	, m_PrevPlayerState { "?" }
	, m_PrevBossState   { "?" }
	, m_LastSavePath    {}
	, m_IsRecording     { false }
	, m_IsSavePending   { false }
	, m_IsOpen          { false }
{
}

// 記録機能を取得する.
PlaytestRecorder& PlaytestRecorder::Instance()
{
	static PlaytestRecorder instance;
	return instance;
}

// 記録を開始または停止する.
void PlaytestRecorder::Toggle()
{
	if (!m_IsRecording)
	{
		// 未保存の記録を消さないよう、先に保存し直す.
		if (m_IsSavePending) {
			if (!SaveToCsv()) { return; }
			m_IsSavePending = false;
		}
		m_IsRecording  = true;
		m_Frame        = 0;
		m_ElapsedTime  = 0.0f;
		m_PrevPlayerHp = -1.0f;
		m_PrevBossHp   = -1.0f;
		m_PrevPlayerState = "?";
		m_PrevBossState   = "?";
		m_CsvLines.clear();
		m_Events.clear();
		m_CsvLines.emplace_back("frame,time,pstate,bstate,php,bhp,combo,ult,timescale,move_x,move_y,attack,dodge,parry,cam_x,cam_y,cam_z");
		m_Events.emplace_back("RECORD START");
	}
	else
	{
		m_IsRecording = false;
		m_Events.emplace_back("RECORD STOP");
		m_IsSavePending = !SaveToCsv();
	}
}

// プレイ中の状態を記録する.
void PlaytestRecorder::Tick()
{
	if (!m_IsRecording) { return; }

	Player* p_player = ServiceLocator::Get<Player>();
	Boss* p_boss = ServiceLocator::Get<Boss>();
	VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
	CameraManager* p_camera_manager = ServiceLocator::Get<CameraManager>();

	const float delta_time = GameTime::GetDeltaTime();
	m_ElapsedTime += delta_time;
	++m_Frame;

	// 各種状態を取得する.
	const auto player_state = p_player ? p_player->GetCurrentStateID() : PlayerState::eID::None;
	const auto boss_state   = p_boss ? p_boss->GetCurrentStateID() : BossState::eID::None;
	const float player_hp = p_player ? p_player->GetHealth().GetHP() : -1.0f;
	const float boss_hp   = p_boss ? p_boss->GetHealth().GetHP() : -1.0f;

	DirectX::XMFLOAT2 move{ 0.0f, 0.0f };
	bool attack{ false };
	bool dodge{ false };
	bool parry{ false };
	if (p_pad)
	{
		move    = p_pad->GetAxisInput(VirtualPad::eGameAxisAction::Move);
		attack  = p_pad->IsActionDown(VirtualPad::eGameAction::Attack);
		dodge   = p_pad->IsActionDown(VirtualPad::eGameAction::Dodge);
		parry   = p_pad->IsActionDown(VirtualPad::eGameAction::Parry);
	}

	DirectX::XMFLOAT3 cam_pos{ 0.0f, 0.0f, 0.0f };
	if (p_camera_manager)
	{
		if (CameraBase* p_active = p_camera_manager->GetActive()) { cam_pos = p_active->GetPosition(); }
	}

	// 状態遷移とHP変化を記録する.
	const char* const player_state_name = p_player ? ToString(player_state) : "-";
	const char* const boss_state_name   = p_boss ? ToString(boss_state) : "-";

	if (m_PrevPlayerState != "?" && m_PrevPlayerState != player_state_name)
	{
		m_Events.push_back("[" + std::to_string(m_Frame) + "] P " + m_PrevPlayerState + " -> " + player_state_name);
	}
	if (m_PrevBossState != "?" && m_PrevBossState != boss_state_name)
	{
		m_Events.push_back("[" + std::to_string(m_Frame) + "] B " + m_PrevBossState + " -> " + boss_state_name);
	}
	if (m_PrevPlayerHp >= 0.0f && player_hp < m_PrevPlayerHp)
	{
		m_Events.push_back("[" + std::to_string(m_Frame) + "] P HP -" + std::to_string(m_PrevPlayerHp - player_hp));
	}
	if (m_PrevBossHp >= 0.0f && boss_hp < m_PrevBossHp)
	{
		m_Events.push_back("[" + std::to_string(m_Frame) + "] B HP -" + std::to_string(m_PrevBossHp - boss_hp));
	}
	m_PrevPlayerState = player_state_name;
	m_PrevBossState   = boss_state_name;
	m_PrevPlayerHp    = player_hp;
	m_PrevBossHp      = boss_hp;

	// 1フレーム分のCSV行を作る.
	std::ostringstream row{};
	row << m_Frame << ','
		<< std::fixed << std::setprecision(3) << m_ElapsedTime << ','
		<< player_state_name << ',' << boss_state_name << ','
		<< std::setprecision(1) << player_hp << ',' << boss_hp << ','
		<< (p_player ? p_player->GetCombo() : -1) << ','
		<< std::fixed << std::setprecision(2) << (p_player ? p_player->GetCurrentUltValue() : -1.0f) << ','
		<< GameTime::GetTimeScale() << ','
		<< std::setprecision(3) << move.x << ',' << move.y << ','
		<< (attack ? 1 : 0) << ',' << (dodge ? 1 : 0) << ',' << (parry ? 1 : 0) << ','
		<< cam_pos.x << ',' << cam_pos.y << ',' << cam_pos.z;
	m_CsvLines.push_back(row.str());
}

// 記録画面を表示する.
void PlaytestRecorder::DrawImGui()
{
	if (!m_IsOpen) { return; }
	ImGui::SetNextWindowPos(ImVec2(20.0f, 480.0f), ImGuiCond_FirstUseEver);
	if (!ImGui::Begin(IMGUI_JP("Playtest Recorder"), &m_IsOpen)) { ImGui::End(); return; }

	ImGui::TextColored(
		m_IsRecording ? ImVec4(1.0f, 0.3f, 0.3f, 1.0f) : ImVec4(0.6f, 0.6f, 0.6f, 1.0f),
		m_IsRecording ? "[REC] %d frames (%.1fs)" : "[IDLE] (F9 to record)",
		m_Frame, m_ElapsedTime);
	if (m_IsSavePending) {
		ImGui::TextUnformatted(IMGUI_JP("未保存の記録があります。記録開始時に保存を再試行します。"));
	}

	if (ImGui::Button(m_IsRecording ? IMGUI_JP("停止して保存") : IMGUI_JP("記録開始")))
	{
		Toggle();
	}

	if (!m_LastSavePath.empty())
	{
		ImGui::TextUnformatted(IMGUI_JP("保存先: "));
		ImGui::SameLine();
		ImGui::TextUnformatted(m_LastSavePath.c_str());
	}

	ImGui::Separator();

	// 状態遷移とHP変化の履歴を表示する.
	// NOTE: BeginChildの第3引数はImGuiChildFlags. WindowFlagsは第4引数へ(誤渡しするとアサート).
	ImGui::BeginChild("events", ImVec2(0.0f, 200.0f), ImGuiChildFlags_Border, ImGuiWindowFlags_HorizontalScrollbar);
	for (auto it{ m_Events.crbegin() }; it != m_Events.crend(); ++it)
	{
		ImGui::TextUnformatted(it->c_str());
	}
	ImGui::EndChild();

	ImGui::End();
}

// 記録をCSVへ保存する.
bool PlaytestRecorder::SaveToCsv()
{
	const std::string base_path = MakeSavePath();

	// 保存先ディレクトリを用意する.
	std::error_code error;
	std::filesystem::create_directories(std::filesystem::path(base_path).parent_path(), error);
	if (error) {
		m_Events.emplace_back("SAVE FAILED: " + base_path);
		return false;
	}

	std::string path{};
	std::FILE* p_file = PlaytestRecorderCsv::OpenUnique(base_path, path);
	if (!p_file)
	{
		m_Events.emplace_back("SAVE FAILED: " + base_path);
		return false;
	}

	const bool written = PlaytestRecorderCsv::WriteLines(p_file, m_CsvLines);
	const bool closed = std::fclose(p_file) == 0;
	if (!written || !closed) {
		// 不完全なCSVを片付け、記録は再保存できるよう保持する.
		if (std::remove(path.c_str()) != 0) {
			m_Events.emplace_back("SAVE FAILED (CSV CLEANUP FAILED): " + path);
		}
		else {
			m_Events.emplace_back("SAVE FAILED: " + path);
		}
		return false;
	}

	m_LastSavePath = path;
	m_Events.push_back("SAVED: " + path);
	return true;
}

#endif // _DEBUG
