#pragma once

#if _DEBUG
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <cstring>
#include <cmath>
#include <algorithm>
#include <vector>
#include <memory>
#include <cstdio>
#include <DirectXTex.h>
#include <d3d12sdklayers.h>
#include "00_Game/00_Scene/10_Main/MainScene.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/40_Third/ThirdPersonCamera.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossStomp.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/20_Render/Particle/ParticleSystem.h"
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "99_Utility/Debug/Imgui/EditorSceneView.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/Math/Random/Random.h"
#include "99_Utility/FileManager/FileManager.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : プレイヤーの動きと戦闘を自動で検証する.
**********************************************************************************/
class PlayerAnimationProbeScene final : public SceneBase
{
	/**********************************************************
	* @brief     : 出力ファイルを開く.
	* @param[in] : Path 保存先.
	* @param[in] : Mode ファイルのオープンモード.
	* @return    : 出力ストリーム.
	**********************************************************/
	static std::ofstream OpenOutput(const std::filesystem::path& Path, std::ios::openmode Mode = std::ios::out)
	{
		std::ofstream output;
		output.exceptions(std::ios::failbit | std::ios::badbit);
		output.open(Path, Mode);
		return output;
	}
	// 出力を確定して閉じる.
	static void CloseOutput(std::ofstream& Output)
	{
		Output.flush();
		Output.close();
	}
	/**********************************************************
	* @brief     : 文字列をファイルへ保存する.
	* @param[in] : Path 保存先.
	* @param[in] : Text 保存する文字列.
	**********************************************************/
	static void WriteText(const std::filesystem::path& Path, const std::string& Text)
	{
		std::ofstream output = OpenOutput(Path);
		output << Text;
		CloseOutput(output);
	}
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : CPU計測結果を保持しCSVに保存する.
	**********************************************************************************/
	class CpuTraceRecorder final
	{
	public:
		static constexpr unsigned int kCapacity = 4096;
		/**********************************************************************************
		* @author    : mattya3713.
		* @date      : 2026/11/02.
		* @brief     : CPU計測の開始・終了情報.
		**********************************************************************************/
		struct Record final
		{
			Record() noexcept
				: EventIndex  { 0 }
				, Stage       { nullptr }
				, SceneFrame  { 0 }
				, BeginTick   { 0 }
				, EndTick     { 0 }
				, Frequency   { 0 }
				, BeginCycles { 0 }
				, EndCycles   { 0 }
				, CyclesValid { 0 }
			{
			}

			unsigned long long EventIndex;  // 記録順の番号.
			const char*        Stage;       // 計測区間名(非所有).
			unsigned int       SceneFrame;  // シーンのフレーム番号.
			long long          BeginTick;   // 開始時刻.
			long long          EndTick;     // 終了時刻.
			long long          Frequency;   // 時刻の周波数.
			unsigned long long BeginCycles; // 開始時のスレッドサイクル数.
			unsigned long long EndCycles;   // 終了時のスレッドサイクル数.
			int                CyclesValid; // サイクル数が有効なら1.
		};
		// 計測結果の保存先を設定する.
		explicit CpuTraceRecorder(const std::wstring& Path)
			: m_Records   {}
			, m_Path      { Path }
			, m_Frequency { 0 }
			, m_Count     { 0 }
			, m_Dropped   { 0 }
			, m_NextIndex { 0 }
			, m_Error     { false }
			, m_Finished  { false }
		{
			LARGE_INTEGER frequency{};
			if (!QueryPerformanceFrequency(&frequency) || frequency.QuadPart <= 0) { m_Error = true; }
			else { m_Frequency = frequency.QuadPart; }
		}
		~CpuTraceRecorder() noexcept
		{
			try { Finish(); }
			catch (...) { std::fprintf(stderr, "SENZAN_PLAYER_PROBE_CPU_TRACE save failed\n"); }
		}
		void Finish()
		{
			if (m_Finished) { return; }
			m_Finished = true;
			FILE* p_file = nullptr;
			if (_wfopen_s(&p_file, m_Path.c_str(), L"wb") != 0 || !p_file) {
				OutputDebugStringA("SENZAN_PLAYER_PROBE_CPU_TRACE open failed\n");
				std::fprintf(stderr, "SENZAN_PLAYER_PROBE_CPU_TRACE open failed\n");
				throw std::runtime_error("CPU trace open failed");
			}
			bool io_failed = false;
			if (std::fprintf(p_file, "event_index,stage,scene_frame,begin_tick,end_tick,qpc_frequency,begin_cycles,end_cycles,cycles_valid\n") < 0) { io_failed = true; }
			for (unsigned int index = 0; index < m_Count && !io_failed; ++index) {
				const Record& record = m_Records[index];
				if (std::fprintf(p_file, "%llu,%s,%u,%lld,%lld,%lld,%llu,%llu,%d\n",
					record.EventIndex, record.Stage, record.SceneFrame, record.BeginTick, record.EndTick,
					record.Frequency, record.BeginCycles, record.EndCycles, record.CyclesValid) < 0) { io_failed = true; }
			}
			if (std::ferror(p_file) != 0) { io_failed = true; }
			const int error = (m_Error || io_failed) ? 1 : 0;
			if (std::fprintf(p_file, "#rows=%u,capacity=%u,dropped=%u,error=%d\n", m_Count, kCapacity, m_Dropped, error) < 0) { io_failed = true; }
			if (std::fflush(p_file) != 0) { io_failed = true; }
			if (std::fclose(p_file) != 0) { io_failed = true; }
			if (io_failed) {
				OutputDebugStringA("SENZAN_PLAYER_PROBE_CPU_TRACE write failed\n");
				std::fprintf(stderr, "SENZAN_PLAYER_PROBE_CPU_TRACE write failed\n");
				throw std::runtime_error("CPU trace write failed");
			}
		}
		CpuTraceRecorder(const CpuTraceRecorder&) = delete;
		CpuTraceRecorder& operator=(const CpuTraceRecorder&) = delete;
		CpuTraceRecorder(CpuTraceRecorder&&) = delete;
		CpuTraceRecorder& operator=(CpuTraceRecorder&&) = delete;
		Record* Reserve(const char* p_stage, unsigned int SceneFrame) noexcept
		{
			if (m_Finished) { return nullptr; }
			if (m_Count >= kCapacity) { ++m_Dropped; return nullptr; }
			Record* p_record = &m_Records[m_Count++];
			p_record->EventIndex = m_NextIndex++;
			p_record->Stage = p_stage;
			p_record->SceneFrame = SceneFrame;
			p_record->Frequency = m_Frequency;
			return p_record;
		}
		void MarkError() noexcept { m_Error = true; }
	private:
		Record             m_Records[kCapacity]; // 計測結果.
		std::wstring       m_Path;               // 保存先.
		long long          m_Frequency;          // タイマーの周波数.
		unsigned int       m_Count;              // 記録数.
		unsigned int       m_Dropped;            // 容量超過で記録できなかった数.
		unsigned long long m_NextIndex;          // 次の記録番号.
		bool               m_Error;              // 計測エラーの有無.
		bool               m_Finished;           // 保存処理の完了状態.
	};
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : スコープ内のCPU処理時間を計測する.
	* @pattern   : Scope Guard.
	**********************************************************************************/
	class CpuTraceScope final
	{
	public:
		/**********************************************************
		* @brief     : CPU処理時間の計測を開始する.
		* @param[in] : p_recorder 記録先.
		* @param[in] : p_stage    計測箇所の名前.
		* @param[in] : SceneFrame 計測するフレーム.
		**********************************************************/
		CpuTraceScope(CpuTraceRecorder* p_recorder, const char* p_stage, unsigned int SceneFrame) noexcept
			: m_pRecorder         { nullptr }
			, m_pRecord           { nullptr }
			, m_BeginCyclesValid  { false }
		{
			if (!p_recorder) { return; }
			CpuTraceRecorder::Record* p_record = p_recorder->Reserve(p_stage, SceneFrame);
			if (!p_record) { return; }
			m_pRecorder = p_recorder;
			m_pRecord = p_record;
			LARGE_INTEGER begin_tick{};
			if (!QueryPerformanceCounter(&begin_tick) || begin_tick.QuadPart <= 0) { p_recorder->MarkError(); }
			p_record->BeginTick = begin_tick.QuadPart;
			ULONG64 begin_cycles = 0;
			const BOOL cycles_ok = QueryThreadCycleTime(GetCurrentThread(), &begin_cycles);
			p_record->BeginCycles = static_cast<unsigned long long>(begin_cycles);
			m_BeginCyclesValid = cycles_ok != FALSE;
			if (!m_BeginCyclesValid) { p_recorder->MarkError(); }
		}
		~CpuTraceScope() noexcept
		{
			if (!m_pRecord) { return; }
			LARGE_INTEGER end_tick{};
			if (!QueryPerformanceCounter(&end_tick) || end_tick.QuadPart < m_pRecord->BeginTick) { m_pRecorder->MarkError(); }
			m_pRecord->EndTick = end_tick.QuadPart;
			ULONG64 end_cycles = 0;
			const BOOL cycles_ok = QueryThreadCycleTime(GetCurrentThread(), &end_cycles);
			m_pRecord->EndCycles = static_cast<unsigned long long>(end_cycles);
			m_pRecord->CyclesValid = (m_BeginCyclesValid && cycles_ok != FALSE && end_cycles >= m_pRecord->BeginCycles) ? 1 : 0;
			if (m_pRecord->CyclesValid == 0) { m_pRecorder->MarkError(); }
		}
		CpuTraceScope(const CpuTraceScope&) = delete;
		CpuTraceScope& operator=(const CpuTraceScope&) = delete;
		CpuTraceScope(CpuTraceScope&&) = delete;
		CpuTraceScope& operator=(CpuTraceScope&&) = delete;
	private:
		CpuTraceRecorder*         m_pRecorder;        // 記録先(非所有).
		CpuTraceRecorder::Record* m_pRecord;          // 計測結果の書き込み先(非所有).
		bool                      m_BeginCyclesValid; // 開始時のサイクル数を取得できたか.
	};
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 検証用CSVを開いたまま追記する.
	**********************************************************************************/
	class BufferedProbeLogs final
	{
	public:
		enum class eTarget { States, FeetWorld, GameplayCamera, Realtime };
		static const char* FileName(eTarget Target) noexcept
		{
			switch (Target) {
			case eTarget::States: return "states.csv";
			case eTarget::FeetWorld: return "feet_world.csv";
			case eTarget::GameplayCamera: return "gameplay_camera.csv";
			case eTarget::Realtime: return "realtime.csv";
			}
			return "states.csv";
		}
		/**********************************************************
		* @brief     : 検証用CSVを開く.
		* @param[in] : Directory   保存先フォルダ.
		* @param[in] : UseRealTime リアルタイム計測を行うか.
		**********************************************************/
		BufferedProbeLogs(const std::filesystem::path& Directory, bool UseRealTime)
			: m_States         {}
			, m_FeetWorld      {}
			, m_GameplayCamera {}
			, m_Realtime       {}
		{
			m_States.open(Directory / FileName(eTarget::States), std::ios::app);
			if (!m_States) { throw std::runtime_error("Buffered states.csv open failed"); }
			m_FeetWorld.open(Directory / FileName(eTarget::FeetWorld), std::ios::app);
			if (!m_FeetWorld) { throw std::runtime_error("Buffered feet_world.csv open failed"); }
			m_GameplayCamera.open(Directory / FileName(eTarget::GameplayCamera), std::ios::app);
			if (!m_GameplayCamera) { throw std::runtime_error("Buffered gameplay_camera.csv open failed"); }
			if (UseRealTime) {
				m_Realtime.open(Directory / FileName(eTarget::Realtime), std::ios::app);
				if (!m_Realtime) { throw std::runtime_error("Buffered realtime.csv open failed"); }
			}
		}
		~BufferedProbeLogs() noexcept
		{
			if (!CloseAll()) {
				OutputDebugStringA("SENZAN_PLAYER_PROBE_BUFFERED_LOGS flush or close failed\n");
				std::fprintf(stderr, "SENZAN_PLAYER_PROBE_BUFFERED_LOGS flush or close failed\n");
			}
		}
		void Finish()
		{
			if (!CloseAll()) { throw std::runtime_error("Buffered probe log completion failed"); }
		}
		BufferedProbeLogs(const BufferedProbeLogs&) = delete;
		BufferedProbeLogs& operator=(const BufferedProbeLogs&) = delete;
		BufferedProbeLogs(BufferedProbeLogs&&) = delete;
		BufferedProbeLogs& operator=(BufferedProbeLogs&&) = delete;
		std::ostream& Stream(eTarget Target) noexcept
		{
			switch (Target) {
			case eTarget::States: return m_States;
			case eTarget::FeetWorld: return m_FeetWorld;
			case eTarget::GameplayCamera: return m_GameplayCamera;
			case eTarget::Realtime: return m_Realtime;
			}
			return m_States;
		}
		void Check(eTarget Target)
		{
			if (!Stream(Target)) { throw std::runtime_error(std::string("Buffered probe log write failed: ") + FileName(Target)); }
		}
	private:
		// 開いたログをすべて閉じる.
		bool CloseAll() noexcept
		{
			bool failed = false;
			CloseAndCheck(m_States, failed);
			CloseAndCheck(m_FeetWorld, failed);
			CloseAndCheck(m_GameplayCamera, failed);
			CloseAndCheck(m_Realtime, failed);
			return !failed;
		}

		static void CloseAndCheck(std::ofstream& Stream, bool& Failed) noexcept
		{
			if (!Stream.is_open()) { return; }
			Stream.flush();
			if (!Stream) { Failed = true; }
			Stream.close();
			if (Stream.fail()) { Failed = true; }
		}
		std::ofstream m_States;         // 状態.
		std::ofstream m_FeetWorld;      // 足の位置.
		std::ofstream m_GameplayCamera; // カメラ.
		std::ofstream m_Realtime;       // 実時間計測.
	};
public:
	/**********************************************************
	* @brief     : 検証シーンを作成する.
	* @param[in] : Directory     計測結果の保存先.
	* @param[in] : IsolateDamage 被弾を分離するか.
	* @param[in] : MovementProbe 移動を検証するか.
	**********************************************************/
	explicit PlayerAnimationProbeScene(const std::filesystem::path& Directory, bool IsolateDamage, bool MovementProbe)
		: m_Main                      {}
		, m_EditorViewOverride        { false }
		, m_PreviousEditorView        { false }
		, m_Directory                 { Directory }
		, m_CpuTrace                  {}
		, m_BufferedLogs              {}
		, m_Frame                     { 0 }
		, m_TotalFrames               { 0 }
		, m_Ready                     { false }
		, m_IsComputeLongRun          { false }
		, m_Rendered                  { false }
		, m_Finished                  { false }
		, m_CompletionPending         { false }
		, m_CaptureFrames             { true }
		, m_PresentStatistics         { false }
		, m_IsGameplayCamera          { false }
		, m_IsMovementLockOn          { false }
		, m_LockOnFramingCompare      {}
		, m_CameraFramingRequested    { false }
		, m_CollisionShapes           { -1 }
		, m_CameraShakeProbe          { false }
		, m_ShakeTriggered            { false }
		, m_ShakeRequested            { false }
		, m_IsolateDamage             { IsolateDamage }
		, m_MovementProbe             { MovementProbe }
		, m_NeutralStart              { false }
		, m_DodgeInspection           { false }
		, m_CombatDodge               { false }
		, m_ParryInspection           { false }
		, m_HitInspection             { false }
		, m_DodgeContact              { false }
		, m_ContactControl            { false }
		, m_ContactParry              { false }
		, m_ParryCounterAttack        { false }
		, m_ParryCounterReacted       { false }
		, m_ParryCounterAttackSent    { false }
		, m_ContactInputSent          { false }
		, m_FixedContactSeed          { false }
		, m_ContactSeedApplied        { false }
		, m_FootInspection            { false }
		, m_FootMetrics               { false }
		, m_SpecialInspection         { false }
		, m_SpecialContact            { false }
		, m_FinisherPause             { false }
		, m_StepJitter                { false }
		, m_UseRealTime               { false }
		, m_PriorityCompetingAttack   { true }
		, m_CombatEntry               { eCombatEntry::None }
		, m_CombatEntryInterrupt      { eCombatEntryInterrupt::None }
		, m_CombatEntryFrame          { 20u }
		, m_ComboProbe                { eComboProbe::None }
		, m_RecoveryCase              { eRecoveryCase::None }
		, m_DodgeDirection            { eDodgeDirection::Right }
		, m_DodgeDirectionSet         { false }
		, m_DodgeExitAction           { eDodgeExitAction::Control }
		, m_DodgeExitProbe            { false }
		, m_DodgeExitFrame            { 0u }
		, m_DodgeExitHold             { 1u }
		, m_StopCase                  { eStopCase::None }
		, m_TurnCase                  { eTurnCase::None }
		, m_RushContact               { eRushContact::None }
		, m_BossAttackProbe           { eBossAttackProbe::None }
		, m_CameraFraming             { eCameraFraming::Legacy }
		, m_TurnElapsed               { 0.0 }
		, m_TurnStartTime             { 0.0 }
		, m_TurnStarted               { false }
		, m_TurnInterruptSent         { false }
		, m_StopFrame                 { 27u }
		, m_ProbeHz                   { 30u }
		, m_TurnDelay                 { 0u }
		, m_StopStartFrame            { 10u }
		, m_StopInterruptOffset       { 2u }
		, m_StopSpeed                 { 8.0f }
		, m_RushSpeed                 { 0.0f }
		, m_ComboSpeed                { 0.0f }
		, m_ComboStartTime            { 0.0f }
		, m_ComboActionRate           { 0.0f }
		, m_ComboAcceptanceFrame      { 0u }
		, m_ComboElapsedClock         { false }
		, m_ComboExpiredRepresentable { false }
		, m_Move                      {}
		, m_Held                      { VirtualPad::eGameAction::None }
		, m_ExtraHeld                 { VirtualPad::eGameAction::None }
	{
	}
	~PlayerAnimationProbeScene() override
	{
		if (DirectX12* p_dx = ServiceLocator::Get<DirectX12>()) { p_dx->WaitForGPU(); }
		if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) { p_pad->ClearDebugProbeInput(); }
		GameTime::SetDebugFixedDeltaTime(0.0f);
		if (m_EditorViewOverride) { EditorSceneView::OpenRef() = m_PreviousEditorView; }
	}
	void Initialize() override { m_Main.Initialize(); }
	void Create() override
	{
		try { CreateProbe(); }
		catch (const std::exception& error) { FailProbe(error.what()); }
	}
private:
	void CreateProbe()
	{
		// 自動検証中は別ウィンドウと設定の保存を無効にする.
		ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_ViewportsEnable;
		ImGui::GetIO().IniFilename = nullptr;
		std::filesystem::create_directories(m_Directory);
		m_DodgeInspection = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_DODGE", nullptr, 0) > 1;
		m_CombatDodge = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_COMBAT_DODGE", nullptr, 0) > 1;
		m_ParryInspection = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_PARRY", nullptr, 0) > 1;
		m_HitInspection = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_HIT", nullptr, 0) > 1;
		m_DodgeContact = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_CONTACT", nullptr, 0) > 1;
		m_ContactControl = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_CONTACT_CONTROL", nullptr, 0) > 1;
		m_FootInspection = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_FEET", nullptr, 0) > 1;
		m_FootMetrics = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_FOOT_METRICS", nullptr, 0) > 1;
		m_SpecialInspection = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_SPECIAL", nullptr, 0) > 1;
		m_SpecialContact = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_SPECIAL_CONTACT", nullptr, 0) > 1;
		char finisher_pause[4]{};
		const DWORD finisher_pause_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_FINISHER_PAUSE", finisher_pause, sizeof(finisher_pause));
		if (finisher_pause_len > 0 && finisher_pause_len < sizeof(finisher_pause)) {
			if (std::strcmp(finisher_pause, "1") == 0) { m_FinisherPause = true; }
			else if (std::strcmp(finisher_pause, "0") != 0) { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_FINISHER_PAUSE: ") + finisher_pause); }
		}
		else if (finisher_pause_len >= sizeof(finisher_pause)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_FINISHER_PAUSE value too long"); }
		char combat_entry[8]{};
		const DWORD combat_entry_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_COMBAT_ENTRY", combat_entry, sizeof(combat_entry));
		if (combat_entry_len > 0 && combat_entry_len < sizeof(combat_entry)) {
			if (std::strcmp(combat_entry, "idle") == 0) { m_CombatEntry = eCombatEntry::Idle; }
			else if (std::strcmp(combat_entry, "run") == 0) { m_CombatEntry = eCombatEntry::Run; }
			else { throw std::runtime_error("Unknown combat entry mode"); }
		}
		else if (combat_entry_len >= sizeof(combat_entry)) { throw std::runtime_error("Combat entry value too long"); }
		char entry_frame[4]{};
		const DWORD entry_frame_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_COMBAT_ENTRY_FRAME", entry_frame, sizeof(entry_frame));
		if (entry_frame_len != 0) {
			if (m_CombatEntry == eCombatEntry::None || entry_frame_len != 2 ||
				entry_frame[0] < '0' || entry_frame[0] > '9' || entry_frame[1] < '0' || entry_frame[1] > '9') { throw std::runtime_error("Combat entry frame requires entry mode and12..28"); }
			m_CombatEntryFrame = static_cast<unsigned int>((entry_frame[0] - '0') * 10 + entry_frame[1] - '0');
			if (m_CombatEntryFrame < 12u || m_CombatEntryFrame > 28u) { throw std::runtime_error("Combat entry frame outside12..28"); }
		}
		char entry_interrupt[8]{};
		const DWORD entry_interrupt_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_COMBAT_ENTRY_INTERRUPT", entry_interrupt, sizeof(entry_interrupt));
		if (entry_interrupt_len > 0 && entry_interrupt_len < sizeof(entry_interrupt)) {
			if (std::strcmp(entry_interrupt, "dodge") == 0) { m_CombatEntryInterrupt = eCombatEntryInterrupt::Dodge; }
			else if (std::strcmp(entry_interrupt, "parry") == 0) { m_CombatEntryInterrupt = eCombatEntryInterrupt::Parry; }
			else { throw std::runtime_error("Unknown combat entry interrupt mode"); }
		}
		else if (entry_interrupt_len >= sizeof(entry_interrupt)) { throw std::runtime_error("Combat entry interrupt value too long"); }
		if (m_CombatEntryInterrupt != eCombatEntryInterrupt::None && m_CombatEntry != eCombatEntry::Run) { throw std::runtime_error("Combat entry interrupt requires SENZAN_PLAYER_PROBE_COMBAT_ENTRY=run"); }
		char contact_seed[4]{};
		const DWORD contact_seed_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_CONTACT_SEED", contact_seed, sizeof(contact_seed));
		if (contact_seed_len == 1 && contact_seed[0] == '0') { m_FixedContactSeed = true; }
		else if (contact_seed_len != 0) { throw std::runtime_error("SENZAN_PLAYER_PROBE_CONTACT_SEED requires 0 or unset"); }
		char boss_attack[16]{};
		const DWORD boss_attack_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_BOSS_ATTACK", boss_attack, sizeof(boss_attack));
		if (boss_attack_len > 0 && boss_attack_len < sizeof(boss_attack)) {
			if (std::strcmp(boss_attack, "attack") == 0) { m_BossAttackProbe = eBossAttackProbe::Attack; }
			else if (std::strcmp(boss_attack, "attack2") == 0) { m_BossAttackProbe = eBossAttackProbe::Attack2; }
			else if (std::strcmp(boss_attack, "beam") == 0) { m_BossAttackProbe = eBossAttackProbe::Beam; }
			else if (std::strcmp(boss_attack, "jump") == 0) { m_BossAttackProbe = eBossAttackProbe::Jump; }
			else if (std::strcmp(boss_attack, "spin") == 0) { m_BossAttackProbe = eBossAttackProbe::Spin; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_BOSS_ATTACK: ") + boss_attack); }
		}
		else if (boss_attack_len >= sizeof(boss_attack)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_BOSS_ATTACK value too long"); }
		// 攻撃選択は接触probeでのみ意味を持つため、無関係なprobeでは弾く.
		if (m_BossAttackProbe != eBossAttackProbe::None && !(m_CombatDodge && m_DodgeContact)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_BOSS_ATTACK requires SENZAN_PLAYER_PROBE_COMBAT_DODGE and SENZAN_PLAYER_PROBE_CONTACT"); }
		char clock[16]{};
		const DWORD clock_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_CLOCK", clock, sizeof(clock));
		if (clock_len > 0 && clock_len < sizeof(clock)) {
			if (std::strcmp(clock, "fixed") == 0) { m_UseRealTime = false; }
			else if (std::strcmp(clock, "real") == 0) { m_UseRealTime = true; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_CLOCK: ") + clock); }
		}
		else if (clock_len >= sizeof(clock)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_CLOCK value too long"); }
		char capture[16]{};
		const DWORD capture_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_CAPTURE", capture, sizeof(capture));
		if (capture_len > 0 && capture_len < sizeof(capture)) {
			if (std::strcmp(capture, "1") == 0) { m_CaptureFrames = true; }
			else if (std::strcmp(capture, "0") == 0) { m_CaptureFrames = false; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_CAPTURE: ") + capture); }
		}
		else if (capture_len >= sizeof(capture)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_CAPTURE value too long"); }
		char cpu_trace[4]{};
		const DWORD cpu_trace_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_CPU_TRACE", cpu_trace, sizeof(cpu_trace));
		if (cpu_trace_len >= sizeof(cpu_trace)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_CPU_TRACE value too long"); }
		if (cpu_trace_len > 0) {
			if (std::strcmp(cpu_trace, "1") == 0) { m_CpuTrace = std::make_unique<CpuTraceRecorder>((m_Directory / "probe_cpu.csv").wstring()); }
			else if (std::strcmp(cpu_trace, "0") != 0) { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_CPU_TRACE: ") + cpu_trace); }
		}
		char compute_long[16]{};
		const DWORD compute_long_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_COMPUTE_LONG_RUN", compute_long, sizeof(compute_long));
		if (compute_long_len >= sizeof(compute_long)) { throw std::runtime_error("Compute long-run value too long"); }
		if (compute_long_len > 0) {
			if (std::strcmp(compute_long, "1") == 0) { m_IsComputeLongRun = true; }
			else if (std::strcmp(compute_long, "0") != 0) { throw std::runtime_error("Invalid compute long-run value"); }
		}
		char present_stats[16]{};
		const DWORD present_stats_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_PRESENT_STATS", present_stats, sizeof(present_stats));
		if (present_stats_len > 0 && present_stats_len < sizeof(present_stats)) {
			if (std::strcmp(present_stats, "1") == 0) { m_PresentStatistics = true; }
			else if (std::strcmp(present_stats, "0") == 0) { m_PresentStatistics = false; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_PRESENT_STATS: ") + present_stats); }
		}
		else if (present_stats_len >= sizeof(present_stats)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_PRESENT_STATS value too long"); }
		char combo[32]{};
		const DWORD comboLen = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_COMBO", combo, sizeof(combo));
		if (comboLen > 0 && comboLen < sizeof(combo)) {
			if (std::strcmp(combo, "early") == 0) { m_ComboProbe = eComboProbe::Early; }
			else if (std::strcmp(combo, "expired") == 0) { m_ComboProbe = eComboProbe::Expired; }
			else if (std::strcmp(combo, "direct") == 0) { m_ComboProbe = eComboProbe::Direct; }
			else if (std::strcmp(combo, "defense") == 0) { m_ComboProbe = eComboProbe::Defense; }
			else if (std::strcmp(combo, "priority_idle_dodge") == 0) { m_ComboProbe = eComboProbe::PriorityIdleDodge; }
			else if (std::strcmp(combo, "priority_idle_parry") == 0) { m_ComboProbe = eComboProbe::PriorityIdleParry; }
			else if (std::strcmp(combo, "priority_run_dodge") == 0) { m_ComboProbe = eComboProbe::PriorityRunDodge; }
			else if (std::strcmp(combo, "priority_run_parry") == 0) { m_ComboProbe = eComboProbe::PriorityRunParry; }
			else if (std::strcmp(combo, "chain") == 0) { m_ComboProbe = eComboProbe::Chain; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_COMBO: ") + combo); }
		}
		else if (comboLen >= sizeof(combo)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_COMBO value too long"); }
		char combo_speed[8]{};
		const DWORD combo_speed_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_COMBO_SPEED", combo_speed, sizeof(combo_speed));
		if (combo_speed_len > 0 && combo_speed_len < sizeof(combo_speed)) {
			if (std::strcmp(combo_speed, "1") == 0) { m_ComboSpeed = 1.0f; }
			else if (std::strcmp(combo_speed, "1.6") == 0) { m_ComboSpeed = 1.6f; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_COMBO_SPEED: ") + combo_speed); }
		}
		else if (combo_speed_len >= sizeof(combo_speed)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_COMBO_SPEED value too long"); }
		char dodge_direction[16]{};
		const DWORD dodge_direction_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_DODGE_DIRECTION", dodge_direction, sizeof(dodge_direction));
		if (dodge_direction_len > 0 && dodge_direction_len < sizeof(dodge_direction)) {
			m_DodgeDirectionSet = true;
			if (std::strcmp(dodge_direction, "right") == 0) { m_DodgeDirection = eDodgeDirection::Right; }
			else if (std::strcmp(dodge_direction, "left") == 0) { m_DodgeDirection = eDodgeDirection::Left; }
			else if (std::strcmp(dodge_direction, "back") == 0) { m_DodgeDirection = eDodgeDirection::Back; }
			else if (std::strcmp(dodge_direction, "forward") == 0) { m_DodgeDirection = eDodgeDirection::Forward; }
			else if (std::strcmp(dodge_direction, "none") == 0) { m_DodgeDirection = eDodgeDirection::None; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_DODGE_DIRECTION: ") + dodge_direction); }
		}
		else if (dodge_direction_len >= sizeof(dodge_direction)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_DODGE_DIRECTION value too long"); }
		if (IsPriorityProbe()) {
			char priority_attack[16]{};
			const DWORD priority_attack_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_PRIORITY_ATTACK", priority_attack, sizeof(priority_attack));
			if (priority_attack_len == 1 && std::strcmp(priority_attack, "0") == 0) { m_PriorityCompetingAttack = false; }
		}
		char stop_case[16]{};
		const DWORD stop_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_STOP_CASE", stop_case, sizeof(stop_case));
		if (stop_len > 0 && stop_len < sizeof(stop_case)) {
			if (std::strcmp(stop_case, "left8") == 0) { m_StopCase = eStopCase::Left8; m_StopFrame = 27u; m_StopSpeed = 8.0f; }
			else if (std::strcmp(stop_case, "right8") == 0) { m_StopCase = eStopCase::Right8; m_StopFrame = 17u; m_StopSpeed = 8.0f; }
			else if (std::strcmp(stop_case, "none8") == 0) { m_StopCase = eStopCase::None8; m_StopFrame = 22u; m_StopSpeed = 8.0f; }
			else if (std::strcmp(stop_case, "left4") == 0) { m_StopCase = eStopCase::Left4; m_StopFrame = 42u; m_StopSpeed = 4.0f; }
			else if (std::strcmp(stop_case, "left12") == 0) { m_StopCase = eStopCase::Left12; m_StopFrame = 21u; m_StopSpeed = 12.0f; }
			else if (std::strcmp(stop_case, "restart") == 0) { m_StopCase = eStopCase::Restart; m_StopFrame = 27u; m_StopSpeed = 8.0f; }
			else if (std::strcmp(stop_case, "attack") == 0) { m_StopCase = eStopCase::Attack; m_StopFrame = 27u; m_StopSpeed = 8.0f; }
			else if (std::strcmp(stop_case, "dodge") == 0) { m_StopCase = eStopCase::Dodge; m_StopFrame = 27u; m_StopSpeed = 8.0f; }
			else if (std::strcmp(stop_case, "parry") == 0) { m_StopCase = eStopCase::Parry; m_StopFrame = 27u; m_StopSpeed = 8.0f; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_STOP_CASE: ") + stop_case); }
		}
		else if (stop_len >= sizeof(stop_case)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_STOP_CASE value too long"); }
		char hz[16]{};
		const DWORD hz_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_HZ", hz, sizeof(hz));
		if (hz_len > 0 && hz_len < sizeof(hz)) {
			if (std::strcmp(hz, "30") == 0) { m_ProbeHz = 30u; }
			else if (std::strcmp(hz, "60") == 0) { m_ProbeHz = 60u; }
			else if (std::strcmp(hz, "144") == 0) { m_ProbeHz = 144u; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_HZ: ") + hz); }
		}
		else if (hz_len >= sizeof(hz)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_HZ value too long"); }
		char stop_frame[16]{};
		const DWORD stop_frame_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_STOP_FRAME", stop_frame, sizeof(stop_frame));
		if (stop_frame_len > 0 && stop_frame_len < sizeof(stop_frame)) {
			unsigned int stop_value = 0;
			for (DWORD i = 0; i < stop_frame_len; ++i) {
				if (stop_frame[i] < '0' || stop_frame[i] > '9') { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_STOP_FRAME: ") + stop_frame); }
				stop_value = stop_value * 10u + static_cast<unsigned int>(stop_frame[i] - '0');
				if (stop_value > 70u) { throw std::runtime_error("SENZAN_PLAYER_PROBE_STOP_FRAME out of range"); }
			}
			if (stop_value < 12u || stop_value > 70u) { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_STOP_FRAME: ") + stop_frame); }
			if (m_StopCase == eStopCase::None) { throw std::runtime_error("SENZAN_PLAYER_PROBE_STOP_FRAME requires SENZAN_PLAYER_PROBE_STOP_CASE"); }
			if (m_ProbeHz != 30u) { throw std::runtime_error("SENZAN_PLAYER_PROBE_STOP_FRAME requires SENZAN_PLAYER_PROBE_HZ=30"); }
			m_StopFrame = stop_value;
		}
		else if (stop_frame_len >= sizeof(stop_frame)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_STOP_FRAME value too long"); }
		char step_pattern[16]{};
		const DWORD step_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_STEP_PATTERN", step_pattern, sizeof(step_pattern));
		if (step_len > 0 && step_len < sizeof(step_pattern)) {
			if (std::strcmp(step_pattern, "jitter") == 0) { m_StepJitter = true; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_STEP_PATTERN: ") + step_pattern); }
		}
		else if (step_len >= sizeof(step_pattern)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_STEP_PATTERN value too long"); }
		if (m_StepJitter && (m_StopCase == eStopCase::None || m_ProbeHz != 30u)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_STEP_PATTERN requires SENZAN_PLAYER_PROBE_STOP_CASE and SENZAN_PLAYER_PROBE_HZ=30"); }
		if (m_ProbeHz != 30u && m_StopCase == eStopCase::None &&
			!(m_DodgeDirectionSet && m_ComboProbe == eComboProbe::Defense) &&
			!(m_ProbeHz == 60u && IsChainSpeedProbe())) { throw std::runtime_error("SENZAN_PLAYER_PROBE_HZ requires SENZAN_PLAYER_PROBE_STOP_CASE or SENZAN_PLAYER_PROBE_DODGE_DIRECTION"); }
		char turn_delay[16]{};
		const DWORD turn_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_TURN_DELAY", turn_delay, sizeof(turn_delay));
		if (turn_len > 0 && turn_len < sizeof(turn_delay)) {
			unsigned int turn_value = 0;
			for (DWORD i = 0; i < turn_len; ++i) {
				if (turn_delay[i] < '0' || turn_delay[i] > '9') { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_TURN_DELAY: ") + turn_delay); }
				const unsigned int digit = static_cast<unsigned int>(turn_delay[i] - '0');
				turn_value = turn_value * 10u + digit;
				if (turn_value > 16u) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_DELAY out of range"); }
			}
			m_TurnDelay = turn_value;
		}
		else if (turn_len >= sizeof(turn_delay)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_TURN_DELAY value too long"); }
		if (turn_len > 0) {
			if (!m_MovementProbe) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_DELAY requires MovementProbe"); }
			if (m_StopCase != eStopCase::None) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_DELAY requires SENZAN_PLAYER_PROBE_STOP_CASE=None"); }
			if (m_ComboProbe != eComboProbe::None) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_DELAY requires SENZAN_PLAYER_PROBE_COMBO=None"); }
			if (m_ProbeHz != 30u) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_DELAY requires SENZAN_PLAYER_PROBE_HZ=30"); }
			if (m_StepJitter) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_DELAY requires SENZAN_PLAYER_PROBE_STEP_PATTERN unset"); }
			if (m_DodgeInspection || m_CombatDodge || m_ParryInspection || m_HitInspection || m_DodgeContact || m_ContactControl || m_FootInspection || m_SpecialInspection || m_SpecialContact) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_DELAY conflicts with inspection probe"); }
		}
		char turn_case[16]{};
		const DWORD turn_case_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_TURN_CASE", turn_case, sizeof(turn_case));
		if (turn_case_len > 0 && turn_case_len < sizeof(turn_case)) {
			if (std::strcmp(turn_case, "speed4") == 0) { m_TurnCase = eTurnCase::Speed4; }
			else if (std::strcmp(turn_case, "speed12") == 0) { m_TurnCase = eTurnCase::Speed12; }
			else if (std::strcmp(turn_case, "rate60") == 0) { m_TurnCase = eTurnCase::Rate60; }
			else if (std::strcmp(turn_case, "rate144") == 0) { m_TurnCase = eTurnCase::Rate144; }
			else if (std::strcmp(turn_case, "jitter") == 0) { m_TurnCase = eTurnCase::Jitter; }
			else if (std::strcmp(turn_case, "stop") == 0) { m_TurnCase = eTurnCase::Stop; }
			else if (std::strcmp(turn_case, "attack") == 0) { m_TurnCase = eTurnCase::Attack; }
			else if (std::strcmp(turn_case, "dodge") == 0) { m_TurnCase = eTurnCase::Dodge; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_TURN_CASE: ") + turn_case); }
		}
		else if (turn_case_len >= sizeof(turn_case)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_TURN_CASE value too long"); }
		if (m_TurnCase != eTurnCase::None) {
			if (!m_MovementProbe) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_CASE requires MovementProbe"); }
			if (m_StopCase != eStopCase::None) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_CASE requires SENZAN_PLAYER_PROBE_STOP_CASE=None"); }
			if (m_ComboProbe != eComboProbe::None) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_CASE requires SENZAN_PLAYER_PROBE_COMBO=None"); }
			if (turn_len > 0) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_CASE requires SENZAN_PLAYER_PROBE_TURN_DELAY unset"); }
			if (hz_len > 0) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_CASE requires SENZAN_PLAYER_PROBE_HZ unset"); }
			if (step_len > 0) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_CASE requires SENZAN_PLAYER_PROBE_STEP_PATTERN unset"); }
			if (m_DodgeInspection || m_CombatDodge || m_ParryInspection || m_HitInspection || m_DodgeContact || m_ContactControl || m_FootInspection || m_SpecialInspection || m_SpecialContact) { throw std::runtime_error("SENZAN_PLAYER_PROBE_TURN_CASE conflicts with inspection probe"); }
			if (m_TurnCase == eTurnCase::Rate60) { m_ProbeHz = 60u; }
			else if (m_TurnCase == eTurnCase::Rate144) { m_ProbeHz = 144u; }
			else if (m_TurnCase == eTurnCase::Jitter) { m_StepJitter = true; }
		}
		char rush_speed[16]{};
		const DWORD rush_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_RUSH_SPEED", rush_speed, sizeof(rush_speed));
		if (rush_len > 0 && rush_len < sizeof(rush_speed)) {
			if (std::strcmp(rush_speed, "0.5") == 0) { m_RushSpeed = 0.5f; }
			else if (std::strcmp(rush_speed, "1") == 0) { m_RushSpeed = 1.0f; }
			else if (std::strcmp(rush_speed, "1.2") == 0) { m_RushSpeed = 1.2f; }
			else if (std::strcmp(rush_speed, "1.6") == 0) { m_RushSpeed = 1.6f; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_RUSH_SPEED: ") + rush_speed); }
		}
		else if (rush_len >= sizeof(rush_speed)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_RUSH_SPEED value too long"); }
		char rush_contact[16]{};
		const DWORD rush_contact_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_RUSH_CONTACT", rush_contact, sizeof(rush_contact));
		if (rush_contact_len > 0 && rush_contact_len < sizeof(rush_contact)) {
			if (std::strcmp(rush_contact, "hit") == 0) { m_RushContact = eRushContact::Hit; }
			else if (std::strcmp(rush_contact, "body") == 0) { m_RushContact = eRushContact::Body; }
			else if (std::strcmp(rush_contact, "hitstop") == 0) { m_RushContact = eRushContact::HitStop; }
			else if (std::strcmp(rush_contact, "control") == 0) { m_RushContact = eRushContact::Control; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_RUSH_CONTACT: ") + rush_contact); }
		}
		else if (rush_contact_len >= sizeof(rush_contact)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_RUSH_CONTACT value too long"); }
		if (m_RushContact != eRushContact::None && m_RushSpeed == 0.0f && !IsComboContactProbe()) { throw std::runtime_error("SENZAN_PLAYER_PROBE_RUSH_CONTACT requires SENZAN_PLAYER_PROBE_RUSH_SPEED or fixed30 chain contact"); }
		if (m_RushSpeed != 0.0f) {
			if (m_MovementProbe) { throw std::runtime_error("SENZAN_PLAYER_PROBE_RUSH_SPEED requires MovementProbe=false"); }
			if (m_ComboProbe != eComboProbe::None) { throw std::runtime_error("SENZAN_PLAYER_PROBE_RUSH_SPEED requires SENZAN_PLAYER_PROBE_COMBO unset"); }
			if (m_StopCase != eStopCase::None) { throw std::runtime_error("SENZAN_PLAYER_PROBE_RUSH_SPEED requires SENZAN_PLAYER_PROBE_STOP_CASE unset"); }
			if (m_TurnCase != eTurnCase::None) { throw std::runtime_error("SENZAN_PLAYER_PROBE_RUSH_SPEED requires SENZAN_PLAYER_PROBE_TURN_CASE unset"); }
			if (turn_len > 0) { throw std::runtime_error("SENZAN_PLAYER_PROBE_RUSH_SPEED requires SENZAN_PLAYER_PROBE_TURN_DELAY unset"); }
			if (hz_len > 0) { throw std::runtime_error("SENZAN_PLAYER_PROBE_RUSH_SPEED requires SENZAN_PLAYER_PROBE_HZ unset"); }
			if (step_len > 0) { throw std::runtime_error("SENZAN_PLAYER_PROBE_RUSH_SPEED requires SENZAN_PLAYER_PROBE_STEP_PATTERN unset"); }
			if (m_DodgeInspection || m_CombatDodge || m_ParryInspection || m_HitInspection || m_DodgeContact || m_ContactControl || m_FootInspection || m_SpecialInspection || m_SpecialContact) { throw std::runtime_error("SENZAN_PLAYER_PROBE_RUSH_SPEED conflicts with inspection probe"); }
		}
		char contact_parry[16]{};
		const DWORD contact_parry_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_CONTACT_PARRY", contact_parry, sizeof(contact_parry));
		if (contact_parry_len > 0 && contact_parry_len < sizeof(contact_parry)) {
			if (std::strcmp(contact_parry, "1") == 0) { m_ContactParry = true; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_CONTACT_PARRY: ") + contact_parry); }
		}
		else if (contact_parry_len >= sizeof(contact_parry)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_CONTACT_PARRY value too long"); }
		if (m_ContactParry) {
			if (!m_CombatDodge || !m_DodgeContact || m_ContactControl) { throw std::runtime_error("SENZAN_PLAYER_PROBE_CONTACT_PARRY requires SENZAN_PLAYER_PROBE_COMBAT_DODGE and SENZAN_PLAYER_PROBE_CONTACT without SENZAN_PLAYER_PROBE_CONTACT_CONTROL"); }
			if (m_MovementProbe || m_ComboProbe != eComboProbe::None || m_StopCase != eStopCase::None || m_TurnCase != eTurnCase::None || turn_len > 0 || m_RushSpeed != 0.0f || m_RushContact != eRushContact::None) { throw std::runtime_error("SENZAN_PLAYER_PROBE_CONTACT_PARRY conflicts with movement/combo/stop/turn/rush probe"); }
			if (m_DodgeInspection || m_ParryInspection || m_HitInspection || m_FootInspection || m_SpecialInspection || m_SpecialContact) { throw std::runtime_error("SENZAN_PLAYER_PROBE_CONTACT_PARRY conflicts with inspection probe"); }
		}
		char game_camera[16]{};
		const DWORD game_camera_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_GAME_CAMERA", game_camera, sizeof(game_camera));
		if (game_camera_len > 0 && game_camera_len < sizeof(game_camera)) {
			if (std::strcmp(game_camera, "1") == 0) { m_IsGameplayCamera = true; }
			else if (std::strcmp(game_camera, "0") == 0) { m_IsGameplayCamera = false; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_GAME_CAMERA: ") + game_camera); }
		}
		else if (game_camera_len >= sizeof(game_camera)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_GAME_CAMERA value too long"); }
		char movement_lockon[4]{};
		const DWORD movement_lockon_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_MOVEMENT_LOCKON", movement_lockon, sizeof(movement_lockon));
		if (movement_lockon_len >= sizeof(movement_lockon)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_MOVEMENT_LOCKON value too long"); }
		if (movement_lockon_len > 0) {
			if (std::strcmp(movement_lockon, "1") == 0) { m_IsMovementLockOn = true; }
			else if (std::strcmp(movement_lockon, "0") != 0) { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_MOVEMENT_LOCKON: ") + movement_lockon); }
		}
		if (m_IsMovementLockOn) {
			char lockon_framing_compare[4]{};
			const DWORD compare_len = GetEnvironmentVariableA("SENZAN_LOCKON_FRAMING_COMPARE", lockon_framing_compare, sizeof(lockon_framing_compare));
			if (compare_len >= sizeof(lockon_framing_compare)) { throw std::runtime_error("SENZAN_LOCKON_FRAMING_COMPARE value too long"); }
			if (compare_len > 0) {
				if (std::strcmp(lockon_framing_compare, "1") == 0) { m_LockOnFramingCompare = "1"; }
				else if (std::strcmp(lockon_framing_compare, "0") == 0) { m_LockOnFramingCompare = "0"; }
				else { throw std::runtime_error("Unknown SENZAN_LOCKON_FRAMING_COMPARE"); }
			}
		}
		bool buffered_logs = false;
		char buffered_log_value[4]{};
		const DWORD buffered_log_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_BUFFERED_LOGS", buffered_log_value, sizeof(buffered_log_value));
		if (buffered_log_len >= sizeof(buffered_log_value)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_BUFFERED_LOGS value too long"); }
		if (buffered_log_len > 0) {
			if (std::strcmp(buffered_log_value, "1") == 0) { buffered_logs = true; }
			else if (std::strcmp(buffered_log_value, "0") != 0) { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_BUFFERED_LOGS: ") + buffered_log_value); }
		}
		if (buffered_logs && (!m_MovementProbe || !m_IsComputeLongRun || !m_IsGameplayCamera ||
			!m_FootMetrics || m_CaptureFrames || !m_CpuTrace)) {
			throw std::runtime_error("SENZAN_PLAYER_PROBE_BUFFERED_LOGS requires MovementProbe, ComputeLongRun, GameplayCamera, FootMetrics, CpuTrace and Capture=0");
		}
		char neutral_start[4]{};
		const DWORD neutral_start_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_NEUTRAL_START", neutral_start, sizeof(neutral_start));
		if (neutral_start_len >= sizeof(neutral_start)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_NEUTRAL_START value too long"); }
		if (neutral_start_len > 0) {
			if (std::strcmp(neutral_start, "1") == 0) { m_NeutralStart = true; }
			else if (std::strcmp(neutral_start, "0") != 0) { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_NEUTRAL_START: ") + neutral_start); }
		}
		char camera_framing[7]{};
		const DWORD camera_framing_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_CAMERA_FRAMING", camera_framing, sizeof(camera_framing));
		if (camera_framing_len > 0 && camera_framing_len < sizeof(camera_framing)) {
			if (std::strcmp(camera_framing, "0") == 0) { m_CameraFraming = eCameraFraming::Legacy; m_CameraFramingRequested = true; }
			else if (std::strcmp(camera_framing, "45") == 0) { m_CameraFraming = eCameraFraming::Oblique45; m_CameraFramingRequested = true; }
			else if (std::strcmp(camera_framing, "60") == 0) { m_CameraFraming = eCameraFraming::Oblique60; m_CameraFramingRequested = true; }
			else if (std::strcmp(camera_framing, "lockon") == 0) { m_CameraFraming = eCameraFraming::LockOn; m_CameraFramingRequested = true; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_CAMERA_FRAMING: ") + camera_framing); }
		}
		else if (camera_framing_len >= sizeof(camera_framing)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_CAMERA_FRAMING value too long"); }
		m_CollisionShapes = -1;
		char collision_shapes[2]{};
		const DWORD collision_shapes_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_COLLISION_SHAPES", collision_shapes, sizeof(collision_shapes));
		if (collision_shapes_len > 0 && collision_shapes_len < sizeof(collision_shapes)) {
			if (std::strcmp(collision_shapes, "0") == 0) { m_CollisionShapes = 0; }
			else if (std::strcmp(collision_shapes, "1") == 0) { m_CollisionShapes = 1; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_COLLISION_SHAPES: ") + collision_shapes); }
		}
		else if (collision_shapes_len >= sizeof(collision_shapes)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_COLLISION_SHAPES value too long"); }
		char shake[16]{};
		const DWORD shake_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_SHAKE", shake, sizeof(shake));
		if (shake_len > 0 && shake_len < sizeof(shake)) {
			if (std::strcmp(shake, "1") == 0) { m_CameraShakeProbe = true; }
			else if (std::strcmp(shake, "0") == 0) { m_CameraShakeProbe = false; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_SHAKE: ") + shake); }
		}
		else if (shake_len >= sizeof(shake)) { throw std::runtime_error("Unknown SENZAN_PLAYER_PROBE_SHAKE value too long"); }
		if (m_CameraShakeProbe) {
			if (!m_IsGameplayCamera) { throw std::runtime_error("SENZAN_PLAYER_PROBE_SHAKE requires SENZAN_PLAYER_PROBE_GAME_CAMERA=1"); }
			if (!m_MovementProbe) { throw std::runtime_error("SENZAN_PLAYER_PROBE_SHAKE requires MovementProbe"); }
			if (m_StopCase != eStopCase::Left4 && m_StopCase != eStopCase::Left8 && m_StopCase != eStopCase::Left12) { throw std::runtime_error("SENZAN_PLAYER_PROBE_SHAKE requires SENZAN_PLAYER_PROBE_STOP_CASE=left4/left8/left12"); }
		}
		if (m_UseRealTime && m_StepJitter) { throw std::runtime_error("SENZAN_PLAYER_PROBE_CLOCK=real requires SENZAN_PLAYER_PROBE_STEP_PATTERN unset"); }
		if (m_UseRealTime && hz_len > 0) { throw std::runtime_error("SENZAN_PLAYER_PROBE_CLOCK=real requires SENZAN_PLAYER_PROBE_HZ unset"); }
		if (m_FixedContactSeed && (!m_CombatDodge || !m_DodgeContact || m_ProbeHz != 30u || m_UseRealTime ||
			m_StepJitter || m_MovementProbe || m_ComboProbe != eComboProbe::None || m_StopCase != eStopCase::None ||
			m_TurnCase != eTurnCase::None || turn_len > 0 || stop_frame_len > 0 || m_RushSpeed != 0.0f ||
			m_RushContact != eRushContact::None || m_DodgeInspection || m_ParryInspection || m_HitInspection ||
			m_FootInspection || m_SpecialInspection || m_SpecialContact)) {
			throw std::runtime_error("SENZAN_PLAYER_PROBE_CONTACT_SEED requires an isolated fixed30 incoming contact case");
		}
		char parry_counter[2]{};
		const DWORD parry_counter_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_PARRY_COUNTER", parry_counter, sizeof(parry_counter));
		if (parry_counter_len != 0) {
			if (parry_counter_len != 1 || (parry_counter[0] != '0' && parry_counter[0] != '1')) {
				throw std::runtime_error("Invalid SENZAN_PLAYER_PROBE_PARRY_COUNTER");
			}
			m_ParryCounterAttack = parry_counter[0] == '1';
		}
		if (m_ParryCounterAttack && (!m_FixedContactSeed || !m_ContactParry || !m_IsGameplayCamera || m_UseRealTime || m_ProbeHz != 30u)) {
			throw std::runtime_error("Parry counter requires fixed30 contactparry and game camera");
		}
		if (m_DodgeDirectionSet) {
			const bool contact_direction = m_FixedContactSeed && m_CombatDodge && m_DodgeContact && !m_ContactControl && !m_ContactParry;
			if (m_ComboProbe != eComboProbe::Defense && !contact_direction) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_DIRECTION requires defense or fixed-seed contactdodge"); }
			if (m_StopCase != eStopCase::None) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_DIRECTION requires SENZAN_PLAYER_PROBE_STOP_CASE unset"); }
			if (m_TurnCase != eTurnCase::None) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_DIRECTION requires SENZAN_PLAYER_PROBE_TURN_CASE unset"); }
			if (turn_len > 0) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_DIRECTION requires SENZAN_PLAYER_PROBE_TURN_DELAY unset"); }
			if (stop_frame_len > 0) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_DIRECTION requires SENZAN_PLAYER_PROBE_STOP_FRAME unset"); }
			if (m_StepJitter) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_DIRECTION requires SENZAN_PLAYER_PROBE_STEP_PATTERN unset"); }
			if (m_MovementProbe) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_DIRECTION requires MovementProbe=false"); }
			if (m_RushSpeed != 0.0f || m_RushContact != eRushContact::None) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_DIRECTION conflicts with rush probe"); }
			if (m_UseRealTime) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_DIRECTION conflicts with SENZAN_PLAYER_PROBE_CLOCK=real"); }
			if (m_DodgeInspection || (m_CombatDodge && !contact_direction) || m_ParryInspection || m_HitInspection ||
				(m_DodgeContact && !contact_direction) || m_ContactControl || m_ContactParry ||
				(m_BossAttackProbe != eBossAttackProbe::None && !contact_direction) || m_FootInspection || m_SpecialInspection || m_SpecialContact) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_DIRECTION conflicts with inspection probe"); }
		}
		char dodge_exit_frame[8]{};
		const DWORD dodge_exit_frame_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME", dodge_exit_frame, sizeof(dodge_exit_frame));
		if (dodge_exit_frame_len > 0) {
			if (dodge_exit_frame_len >= sizeof(dodge_exit_frame)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME value too long"); }
			unsigned int exit_value = 0;
			for (DWORD i = 0; i < dodge_exit_frame_len; ++i) {
				if (dodge_exit_frame[i] < '0' || dodge_exit_frame[i] > '9') { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME: ") + dodge_exit_frame); }
				exit_value = exit_value * 10u + static_cast<unsigned int>(dodge_exit_frame[i] - '0');
				if (exit_value > 155u) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME out of range"); }
			}
			if (exit_value < 10u || exit_value > 155u) { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME: ") + dodge_exit_frame); }
			m_DodgeExitFrame = exit_value;
			m_DodgeExitProbe = true;
		}
		char dodge_exit_action[16]{};
		const DWORD dodge_exit_action_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_DODGE_EXIT_ACTION", dodge_exit_action, sizeof(dodge_exit_action));
		if (dodge_exit_action_len > 0) {
			if (dodge_exit_action_len >= sizeof(dodge_exit_action)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_EXIT_ACTION value too long"); }
			if (std::strcmp(dodge_exit_action, "control") == 0) { m_DodgeExitAction = eDodgeExitAction::Control; }
			else if (std::strcmp(dodge_exit_action, "parry") == 0) { m_DodgeExitAction = eDodgeExitAction::Parry; }
			else if (std::strcmp(dodge_exit_action, "dodge") == 0) { m_DodgeExitAction = eDodgeExitAction::Dodge; }
			else if (std::strcmp(dodge_exit_action, "attack") == 0) { m_DodgeExitAction = eDodgeExitAction::Attack; }
			else if (std::strcmp(dodge_exit_action, "priority") == 0) { m_DodgeExitAction = eDodgeExitAction::Priority; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_DODGE_EXIT_ACTION: ") + dodge_exit_action); }
		}
		char dodge_exit_hold[8]{};
		const DWORD dodge_exit_hold_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_DODGE_EXIT_HOLD", dodge_exit_hold, sizeof(dodge_exit_hold));
		if (dodge_exit_hold_len > 0) {
			if (dodge_exit_hold_len >= sizeof(dodge_exit_hold)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_EXIT_HOLD value too long"); }
			if (std::strcmp(dodge_exit_hold, "1") == 0) { m_DodgeExitHold = 1u; }
			else if (std::strcmp(dodge_exit_hold, "3") == 0) { m_DodgeExitHold = 3u; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_DODGE_EXIT_HOLD: ") + dodge_exit_hold); }
		}
		if (dodge_exit_action_len > 0 && !m_DodgeExitProbe) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_EXIT_ACTION requires SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME"); }
		if (dodge_exit_hold_len > 0 && !m_DodgeExitProbe) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_EXIT_HOLD requires SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME"); }
		if (m_DodgeExitProbe && dodge_exit_action_len == 0) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME requires SENZAN_PLAYER_PROBE_DODGE_EXIT_ACTION"); }
		if (m_DodgeExitProbe) {
			if (!(m_DodgeDirectionSet && m_DodgeDirection == eDodgeDirection::Right)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME requires SENZAN_PLAYER_PROBE_DODGE_DIRECTION=right"); }
			if (m_ComboProbe != eComboProbe::Defense) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME requires SENZAN_PLAYER_PROBE_COMBO=defense"); }
			if (m_ProbeHz == 144u) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME does not support 144 Hz"); }
			if (m_ProbeHz != 30u && m_ProbeHz != 60u) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME requires SENZAN_PLAYER_PROBE_HZ=30 or60"); }
			if (!m_IsolateDamage) { throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME requires isolated damage"); }
			if (m_MovementProbe || m_IsComputeLongRun || m_IsGameplayCamera || m_CameraShakeProbe ||
				m_StopCase != eStopCase::None || m_TurnCase != eTurnCase::None || m_StepJitter || m_UseRealTime ||
				m_RushSpeed != 0.0f || m_RushContact != eRushContact::None || m_CombatDodge || m_DodgeContact ||
				m_ContactControl || m_ContactParry || m_FixedContactSeed || m_DodgeInspection || m_ParryInspection ||
				m_HitInspection || m_FootInspection || m_SpecialInspection || m_SpecialContact ||
				m_CombatEntry != eCombatEntry::None || m_BossAttackProbe != eBossAttackProbe::None) {
				throw std::runtime_error("SENZAN_PLAYER_PROBE_DODGE_EXIT_FRAME requires an isolated defense case");
			}
		}
		if (m_CombatEntry != eCombatEntry::None && (m_MovementProbe || !m_IsolateDamage || m_ProbeHz != 30u ||
			m_UseRealTime || m_StepJitter || m_IsComputeLongRun || m_IsGameplayCamera || m_CameraShakeProbe ||
			m_ComboProbe != eComboProbe::None || m_StopCase != eStopCase::None || m_TurnCase != eTurnCase::None ||
			turn_len > 0 || stop_frame_len > 0 || m_RushSpeed != 0.0f || m_RushContact != eRushContact::None ||
			m_DodgeInspection || m_CombatDodge || m_ParryInspection || m_HitInspection || m_DodgeContact ||
			m_ContactControl || m_ContactParry || m_FixedContactSeed || m_DodgeDirectionSet ||
			m_BossAttackProbe != eBossAttackProbe::None || m_FootInspection || m_SpecialInspection || m_SpecialContact)) {
			throw std::runtime_error("Combat entry requires an isolated fixed30 combat case");
		}
		char recovery_case[16]{};
		const DWORD recovery_case_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_RECOVERY_CASE", recovery_case, sizeof(recovery_case));
		if (recovery_case_len > 0 && recovery_case_len < sizeof(recovery_case)) {
			if (std::strcmp(recovery_case, "run_early") == 0) { m_RecoveryCase = eRecoveryCase::RunEarly; }
			else if (std::strcmp(recovery_case, "run_after") == 0) { m_RecoveryCase = eRecoveryCase::RunAfter; }
			else if (std::strcmp(recovery_case, "attack_early") == 0) { m_RecoveryCase = eRecoveryCase::AttackEarly; }
			else if (std::strcmp(recovery_case, "attack_after") == 0) { m_RecoveryCase = eRecoveryCase::AttackAfter; }
			else if (std::strcmp(recovery_case, "parry_early") == 0) { m_RecoveryCase = eRecoveryCase::ParryEarly; }
			else if (std::strcmp(recovery_case, "parry_after") == 0) { m_RecoveryCase = eRecoveryCase::ParryAfter; }
			else if (std::strcmp(recovery_case, "dodge_early") == 0) { m_RecoveryCase = eRecoveryCase::DodgeEarly; }
			else if (std::strcmp(recovery_case, "dodge_after") == 0) { m_RecoveryCase = eRecoveryCase::DodgeAfter; }
			else { throw std::runtime_error(std::string("Unknown SENZAN_PLAYER_PROBE_RECOVERY_CASE: ") + recovery_case); }
		}
		else if (recovery_case_len >= sizeof(recovery_case)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_RECOVERY_CASE value too long"); }
		if (m_RecoveryCase != eRecoveryCase::None) {
			// 接触制御で入力を止めている基準ケースに、回復後の入力だけを重ねる.
			if (!m_FixedContactSeed || !m_CombatDodge || !m_DodgeContact || !m_ContactControl || m_ContactParry ||
				m_IsolateDamage || m_ProbeHz != 30u || m_UseRealTime || m_StepJitter ||
				m_BossAttackProbe != eBossAttackProbe::Attack || m_CombatEntry != eCombatEntry::None ||
				m_DodgeExitFrame != 0u || m_DodgeDirectionSet) {
				throw std::runtime_error("SENZAN_PLAYER_PROBE_RECOVERY_CASE requires fixed-seed contactcontrol boss attack");
			}
			std::ofstream recovery_marker = OpenOutput(m_Directory / "recovery_case.txt");
			recovery_marker << "case=" << RecoveryCaseName() << "\nframe=" << RecoveryPulseFrame() << "\nduration="
				<< (m_RecoveryCase == eRecoveryCase::RunAfter ? 10u : 1u) << "\n";
			recovery_marker.flush();
			if (!recovery_marker) { throw std::runtime_error("Recovery case marker write failed"); }
			CloseOutput(recovery_marker);
		}
		if (m_CombatEntry != eCombatEntry::None) {
			std::ofstream pose = OpenOutput(m_Directory / "combat_pose.csv");
			pose << "frame,state,clip_time,point,x,y,z,actor_x,actor_y,actor_z,simulation_dt,attack_active\n";
			pose.flush();
			if (!pose) { throw std::runtime_error("Combat pose header write failed"); }
			CloseOutput(pose);
		}
		if (m_StopCase != eStopCase::None) {
			const double rate = static_cast<double>(m_ProbeHz) / 30.0;
			m_StopStartFrame = static_cast<unsigned int>(std::round(10.0 * rate));
			m_StopFrame = m_StopStartFrame + static_cast<unsigned int>(std::round(static_cast<double>(m_StopFrame - 11u) * rate)) + 1u;
			m_StopInterruptOffset = (std::max)(1u, static_cast<unsigned int>(std::round(2.0 * rate)));
			char interrupt_offset[16]{};
			const DWORD interrupt_len = GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_STOP_INTERRUPT_OFFSET", interrupt_offset, sizeof(interrupt_offset));
			if (interrupt_len > 0 && interrupt_len < sizeof(interrupt_offset)) {
				unsigned int offset = 0;
				for (DWORD i = 0; i < interrupt_len; ++i) {
					if (interrupt_offset[i] < '0' || interrupt_offset[i] > '9') { throw std::runtime_error("Invalid SENZAN_PLAYER_PROBE_STOP_INTERRUPT_OFFSET"); }
					offset = offset * 10u + static_cast<unsigned int>(interrupt_offset[i] - '0');
					if (offset > 30u) { throw std::runtime_error("SENZAN_PLAYER_PROBE_STOP_INTERRUPT_OFFSET out of range"); }
				}
				if (offset == 0u || m_ProbeHz != 30u) { throw std::runtime_error("SENZAN_PLAYER_PROBE_STOP_INTERRUPT_OFFSET requires 1..30 at 30Hz"); }
				m_StopInterruptOffset = offset;
			}
			else if (interrupt_len >= sizeof(interrupt_offset)) { throw std::runtime_error("SENZAN_PLAYER_PROBE_STOP_INTERRUPT_OFFSET too long"); }
		}
		if (m_UseRealTime) { GameTime::SetDebugFixedDeltaTime(0.0f); }
		else if (m_StepJitter) { GameTime::SetDebugFixedDeltaTime(1.0f / 60.0f); }
		else { GameTime::SetDebugFixedDeltaTime(1.0f / static_cast<float>(m_ProbeHz)); }
		{
			std::ofstream output = OpenOutput(m_Directory / "states.csv");
			output << "frame,state,clip_time,attack_active,hp,boss_hp,x,y,z,yaw,input_x,input_y,held,damage_active,boss_attack,boss_state,boss_x,boss_z,parry_active,parry_reacting,extra_held,clip_duration,playback_speed,combo,ult\n";
			CloseOutput(output);
		}
		if (m_CombatDodge) {
			{
				std::ofstream output = OpenOutput(m_Directory / "afterimages.csv");
				output << "frame,slot,serial,x,y,z,alpha,cpu_pose_hash,upload_pose_hash\n";
				CloseOutput(output);
			}
			{
				std::ofstream output = OpenOutput(m_Directory / "moving_slash.csv");
				output << "frame,slot,x,y,z,remaining\n";
				CloseOutput(output);
			}
		}
		if (m_FixedContactSeed) {
			{
				std::ofstream output = OpenOutput(m_Directory / "contact_input_setup.json");
				output << "{\"protocol\":2,\"prelude_attack\":false,\"ready_guard\":true}\n";
				CloseOutput(output);
			}
		}
		if (m_SpecialInspection) {
			std::ofstream finisher = OpenOutput(m_Directory / "finisher.csv");
			finisher << "frame,playing,completed,fallback,paused,clip_time,duration,state,attack_active,hp,boss_hp,builtin,boss_reaction_stage,boss_clip_time,boss_clip_duration,boss_playback_speed\n";
			finisher.flush();
			if (!finisher) { throw std::runtime_error("Finisher header write failed"); }
			std::ofstream pose = OpenOutput(m_Directory / "special_pose.csv");
			pose << "frame,clip_time,left_x,left_y,left_z,right_x,right_y,right_z\n";
			pose.flush();
			if (!pose) { throw std::runtime_error("Special pose header write failed"); }
			CloseOutput(pose);
			CloseOutput(finisher);
		}
		if (m_SpecialInspection && m_IsGameplayCamera) {
			std::ofstream submission = OpenOutput(m_Directory / "finisher_camera_submission.csv");
			submission << "frame,slot,active,valid,editor_pass";
			for (const char* prefix : { "active_view", "active_proj", "submitted_view", "submitted_proj" }) {
				for (int index = 0; index < 16; ++index) { submission << ',' << prefix << '_' << index; }
			}
			submission << '\n';
			submission.flush();
			if (!submission) { throw std::runtime_error("Finisher camera header write failed"); }
			CloseOutput(submission);
		}
		if (m_BossAttackProbe != eBossAttackProbe::None) {
			{
				std::ofstream output = OpenOutput(m_Directory / "boss_attack_probe.csv");
				output << "frame,boss_state,boss_y,boss_clip_time,clip_duration,attack_active,yaw,dt\n";
				CloseOutput(output);
			}
		}
		if (m_RushContact != eRushContact::None) {
			{
				std::ofstream output = OpenOutput(m_Directory / "rush_timing.csv");
				output << "frame,pre_dt,post_dt,pre_scale,post_scale,playback_speed,wall_tick_ms\n";
				CloseOutput(output);
			}
		}
		if (m_FootMetrics) {
			{
				std::ofstream output = OpenOutput(m_Directory / "feet_world.csv");
				output << "frame,state,clip_time,side,toe_x,toe_y,toe_z,actor_x,actor_y,actor_z,playback_speed,stop_support_mask,stop_placement_time,simulation_dt\n";
				CloseOutput(output);
			}
		}
		if (m_UseRealTime) {
			{
				std::ofstream output = OpenOutput(m_Directory / "realtime.csv");
				output << "frame,wall_tick_ms,simulation_dt,time_scale\n";
				CloseOutput(output);
			}
		}
		if (m_PresentStatistics) {
			{
				std::ofstream output = OpenOutput(m_Directory / "present_statistics.csv");
				output << "frame,stats_hr,last_hr,valid,present_count,present_refresh_count,sync_refresh_count,sync_qpc,query_qpc,qpc_frequency,last_present_count\n";
				CloseOutput(output);
			}
		}
		if (m_IsGameplayCamera) {
			{
				std::ofstream output = OpenOutput(m_Directory / "gameplay_camera.csv");
				output << "frame,active,eye_x,eye_y,eye_z,look_x,look_y,look_z,yaw,pitch,fov_y\n";
				CloseOutput(output);
			}
		}
		if (m_IsGameplayCamera && m_FixedContactSeed && m_DodgeContact) {
			std::ofstream damage_camera = OpenOutput(m_Directory / "damage_camera.csv");
			damage_camera << "frame,hp,simulation_dt,scale_y,eye_x,eye_y,eye_z,view_eye_x,view_eye_y,view_eye_z";
			for (int index = 0; index < 16; ++index) { damage_camera << ",view_" << index; }
			damage_camera << ",move_fx,move_fy,move_fz,move_rx,move_ry,move_rz\n";
			damage_camera.flush();
			if (!damage_camera) { throw std::runtime_error("Damage camera header write failed"); }
			CloseOutput(damage_camera);
		}
		if (m_CameraShakeProbe) {
			{
				std::ofstream output = OpenOutput(m_Directory / "camera_basis.csv");
				output << "frame,shake_requested,render_fx,render_fy,render_fz,render_rx,render_ry,render_rz,move_fx,move_fy,move_fz,move_rx,move_ry,move_rz\n";
				CloseOutput(output);
			}
		}
		if (m_IsComputeLongRun && (!m_MovementProbe || m_CaptureFrames || m_StopCase != eStopCase::None ||
			m_TurnCase != eTurnCase::None || m_ComboProbe != eComboProbe::None || m_DodgeInspection || m_CombatDodge ||
			m_ParryInspection || m_HitInspection || m_FootInspection || m_SpecialInspection || m_RushSpeed != 0.0f || m_CameraShakeProbe)) {
			throw std::runtime_error("Compute long-run requires uncaptured default movement");
		}
		if (m_ComboSpeed != 0.0f) {
			const nlohmann::json combo_settings = FileManager::JsonLoad("Data/Json/Player/AttackCombo/AttackCombo_0.json");
			const std::string animation_clip = combo_settings.value("AnimationClip", std::string{});
			const float animation_speed = combo_settings.value("AnimationSpeed", 0.0f);
			m_ComboStartTime = combo_settings.value("ComboStartTime", 0.0f);
			m_ComboElapsedClock = !animation_clip.empty() && std::isfinite(animation_speed) && animation_speed > 0.0f;
			m_ComboExpiredRepresentable = !m_ComboElapsedClock;
			m_ComboActionRate = m_ComboElapsedClock ? m_ComboSpeed / CombatTuningData{}.AttackBaseSpeed : m_ComboSpeed;
			if (m_ComboElapsedClock) {
				const float acceptance_frame = std::ceil(m_ComboStartTime / m_ComboActionRate * static_cast<float>(m_ProbeHz));
				m_ComboAcceptanceFrame = static_cast<unsigned int>(std::max(0.0f, acceptance_frame));
				const unsigned int expired_frame = std::max(3u, m_ComboAcceptanceFrame > 5u ? m_ComboAcceptanceFrame - 5u : 0u);
				m_ComboExpiredRepresentable = m_ComboAcceptanceFrame > expired_frame &&
					static_cast<double>(m_ComboAcceptanceFrame - expired_frame) / static_cast<double>(m_ProbeHz) > 0.12;
				if (m_ComboProbe == eComboProbe::Expired && !m_ComboExpiredRepresentable) {
					throw std::runtime_error("Expired combo input is not independently representable at this timing");
				}
			}
			const bool chain_hz = IsChainSpeedProbe() && hz_len > 0 && (m_ProbeHz == 30u || m_ProbeHz == 60u);
			if (m_ComboProbe != eComboProbe::Early && m_ComboProbe != eComboProbe::Expired &&
				m_ComboProbe != eComboProbe::Direct && m_ComboProbe != eComboProbe::Defense &&
				m_ComboProbe != eComboProbe::Chain) {
				throw std::runtime_error("SENZAN_PLAYER_PROBE_COMBO_SPEED requires SENZAN_PLAYER_PROBE_COMBO=early/expired/direct/defense/chain");
			}
			if (m_MovementProbe || m_DodgeInspection || m_CombatDodge || m_ParryInspection || m_HitInspection ||
				m_DodgeContact || m_ContactControl || m_ContactParry || m_FixedContactSeed || m_FootInspection ||
				m_SpecialInspection || m_SpecialContact || m_RushSpeed != 0.0f || (m_RushContact != eRushContact::None && !IsComboContactProbe()) ||
				m_StopCase != eStopCase::None || m_TurnCase != eTurnCase::None || turn_len > 0 || (hz_len > 0 && !chain_hz) ||
				step_len > 0 || stop_frame_len > 0 || m_CombatEntry != eCombatEntry::None ||
				m_RecoveryCase != eRecoveryCase::None || m_DodgeExitProbe || m_IsComputeLongRun ||
				m_CameraShakeProbe || m_DodgeDirectionSet || m_StepJitter || m_UseRealTime || (m_ProbeHz != 30u && !chain_hz)) {
				throw std::runtime_error("SENZAN_PLAYER_PROBE_COMBO_SPEED requires an isolated fixed30 combo case");
			}
		}
		if (m_ComboProbe == eComboProbe::Chain && m_ComboSpeed == 0.0f) {
			throw std::runtime_error("SENZAN_PLAYER_PROBE_COMBO=chain requires SENZAN_PLAYER_PROBE_COMBO_SPEED");
		}
		if (m_CameraFramingRequested) {
			// 比較する接触chain以外では画角を変えない.
			if (!m_IsGameplayCamera || m_ComboProbe != eComboProbe::Chain || m_ComboSpeed != 1.6f ||
				m_ProbeHz != 30u || m_UseRealTime || m_StepJitter || m_RushContact != eRushContact::Control ||
				!m_CaptureFrames) {
				throw std::runtime_error("SENZAN_PLAYER_PROBE_CAMERA_FRAMING requires GAME_CAMERA=1, fixed30 chain speed1.6 rush contact control and captures");
			}
		}
		if (m_CollisionShapes >= 0) {
			// 形状表示の比較も同じ接触chainケースに限る.
			if (!m_IsGameplayCamera || m_ComboProbe != eComboProbe::Chain || m_ComboSpeed != 1.6f ||
				m_ProbeHz != 30u || m_UseRealTime || m_StepJitter || m_RushContact != eRushContact::Control ||
				!m_CaptureFrames) {
				throw std::runtime_error("SENZAN_PLAYER_PROBE_COLLISION_SHAPES requires GAME_CAMERA=1, fixed30 chain speed1.6 rush contact control and captures");
			}
		}
		if (m_FinisherPause) {
			// 撃破演出のフォールバック中だけ、固定30HzのSpecial接触ケースに一時停止を重ねる.
			if (!m_SpecialInspection || !m_SpecialContact || !m_IsolateDamage) { throw std::runtime_error("SENZAN_PLAYER_PROBE_FINISHER_PAUSE requires isolated SpecialInspection contact"); }
			if (m_MovementProbe || m_ProbeHz != 30u || m_UseRealTime || m_StepJitter) { throw std::runtime_error("SENZAN_PLAYER_PROBE_FINISHER_PAUSE requires fixed30 without movement/jitter/realtime"); }
			if (m_DodgeInspection || m_CombatDodge || m_ParryInspection || m_HitInspection || m_DodgeContact ||
				m_ContactControl || m_ContactParry || m_FootInspection || m_FootMetrics || m_ComboProbe != eComboProbe::None ||
				m_StopCase != eStopCase::None || m_TurnCase != eTurnCase::None || turn_len > 0 ||
				m_RushSpeed != 0.0f || m_RushContact != eRushContact::None || m_CombatEntry != eCombatEntry::None ||
				m_RecoveryCase != eRecoveryCase::None || m_DodgeExitProbe || m_DodgeDirectionSet ||
				m_BossAttackProbe != eBossAttackProbe::None || m_CameraShakeProbe || m_IsComputeLongRun ||
				m_CameraFramingRequested) {
				throw std::runtime_error("SENZAN_PLAYER_PROBE_FINISHER_PAUSE conflicts with another probe");
			}
		}
		if (m_NeutralStart) {
			// 通常のmovement比較とは別の、明示的な初期状態プロトコル.
			if (!m_MovementProbe || !m_IsComputeLongRun || !m_IsGameplayCamera || !m_FootMetrics ||
				!m_CpuTrace || m_CaptureFrames) {
				throw std::runtime_error("SENZAN_PLAYER_PROBE_NEUTRAL_START requires MovementProbe, ComputeLongRun, GameplayCamera, FootMetrics, CpuTrace and Capture=0");
			}
			if (m_StopCase != eStopCase::None || m_TurnCase != eTurnCase::None || m_ComboProbe != eComboProbe::None ||
				m_FootInspection || m_DodgeInspection || m_CombatDodge || m_ParryInspection || m_HitInspection ||
				m_DodgeContact || m_ContactControl || m_ContactParry || m_SpecialInspection || m_SpecialContact ||
				m_RushSpeed != 0.0f || m_RushContact != eRushContact::None || m_CombatEntry != eCombatEntry::None ||
				m_RecoveryCase != eRecoveryCase::None || m_DodgeExitProbe || m_BossAttackProbe != eBossAttackProbe::None) {
				throw std::runtime_error("SENZAN_PLAYER_PROBE_NEUTRAL_START conflicts with stop/turn/combo/special/contact probe");
			}
		}
		if (m_IsMovementLockOn) {
			if (!m_MovementProbe || !m_IsGameplayCamera || m_CaptureFrames || !m_FootMetrics ||
				m_StopCase != eStopCase::None || m_TurnCase != eTurnCase::None || turn_len > 0 ||
				m_ComboProbe != eComboProbe::None || m_DodgeInspection || m_CombatDodge || m_ParryInspection ||
				m_HitInspection || m_FootInspection || m_SpecialInspection || m_SpecialContact || m_DodgeContact ||
				m_ContactControl || m_ContactParry || m_RushSpeed != 0.0f || m_RushContact != eRushContact::None ||
				m_CombatEntry != eCombatEntry::None || m_RecoveryCase != eRecoveryCase::None || m_DodgeExitProbe ||
				m_BossAttackProbe != eBossAttackProbe::None || m_DodgeDirectionSet || m_CameraFramingRequested ||
				m_CameraShakeProbe || m_StepJitter || m_FinisherPause) {
				throw std::runtime_error("Movement LockOn requires isolated uncaptured gameplay-camera movement with foot metrics");
			}
		}
		m_Main.Create();
		if (m_CollisionShapes >= 0) {
			m_Main.SetColliderDebugVisible(m_CollisionShapes != 0);
			std::ofstream collision_setup = OpenOutput(m_Directory / "collision_shapes_setup.json");
			collision_setup << "{\n  \"requested\": " << (m_CollisionShapes != 0 ? "true" : "false")
				<< ",\n  \"actual\": " << (m_Main.IsColliderDebugVisible() ? "true" : "false") << "\n}\n";
			collision_setup.flush();
			if (!collision_setup) { throw std::runtime_error("Collision shapes setup write failed"); }
			CloseOutput(collision_setup);
		}
		if (m_ComboSpeed != 0.0f) {
			std::ofstream combo_tempo = OpenOutput(m_Directory / "combo_tempo_setup.json");
			combo_tempo << "{\n  \"speed\": " << m_ComboSpeed
				<< ",\n  \"early_frame\": " << ComboTempoFrame(24u)
				<< ",\n  \"expired_frame\": " << ComboTempoFrame(19u)
				<< ",\n  \"direct_frame\": " << ComboTempoFrame(28u)
				<< ",\n  \"defense_frame\": " << ComboTempoFrame(26u)
				<< ",\n  \"probe_hz\": " << m_ProbeHz
				<< ",\n  \"end_frame\": " << ComboEndFrame()
				<< ",\n  \"timing_clock\": \"" << (m_ComboElapsedClock ? "elapsed" : "clip") << "\""
				<< ",\n  \"acceptance_start\": " << m_ComboStartTime
				<< ",\n  \"clock_speed\": " << m_ComboActionRate
				<< ",\n  \"boss_damage_isolated\": " << (m_ComboElapsedClock && m_RushContact == eRushContact::None ? "true" : "false")
				<< ",\n  \"expired_representable\": " << (m_ComboExpiredRepresentable ? "true" : "false") << "\n}\n";
			combo_tempo.flush();
			if (!combo_tempo) { throw std::runtime_error("Combo tempo marker write failed"); }
			if (IsComboContactProbe()) {
				const char* contact_mode = m_RushContact == eRushContact::Hit ? "hit" :
					(m_RushContact == eRushContact::HitStop ? "hitstop" : "control");
				std::ofstream contact_setup = OpenOutput(m_Directory / "combo_contact_setup.json");
				contact_setup << "{\n  \"mode\": \"" << contact_mode << "\",\n"
					<< "  \"combo_speed\": " << m_ComboSpeed << ",\n"
					<< "  \"probe_hz\": " << m_ProbeHz << ",\n"
					<< "  \"player_health\": 100,\n  \"boss_health\": 1000,\n"
					<< "  \"player_x\": -8,\n  \"player_y\": 0,\n  \"player_z\": -8,\n"
					<< "  \"boss_x\": -8,\n  \"boss_y\": 0,\n  \"boss_z\": -4,\n"
					<< "  \"boss1_windup\": 10,\n  \"hitstop_scale\": ";
				if (m_RushContact == eRushContact::HitStop) { contact_setup << 0.05; }
				else if (m_RushContact == eRushContact::Control) { contact_setup << 1.0; }
				else { contact_setup << "null"; }
				contact_setup << ",\n  \"hitstop_duration\": ";
				if (m_RushContact == eRushContact::HitStop || m_RushContact == eRushContact::Control) { contact_setup << 0.5; }
				else { contact_setup << "null"; }
				contact_setup << "\n}\n";
				contact_setup.flush();
				if (!contact_setup) { throw std::runtime_error("Combo contact setup write failed"); }
				CloseOutput(contact_setup);
			}
			std::ofstream pose = OpenOutput(m_Directory / "combo_pose.csv");
			pose << "frame,state,clip_time,hand_l_x,hand_l_y,hand_l_z,hand_r_x,hand_r_y,hand_r_z,actor_x,actor_y,actor_z,rotation_x,rotation_y,rotation_z,scale_x,scale_y,scale_z,front_offset_deg\n";
			pose.flush();
			if (!pose) { throw std::runtime_error("Combo pose header write failed"); }
			CloseOutput(pose);
			CloseOutput(combo_tempo);
		}
		char editor_view[2] = {};
		if (GetEnvironmentVariableA("SENZAN_PLAYER_PROBE_EDITOR_VIEW", editor_view, sizeof(editor_view)) == 1 && editor_view[0] == '1') {
			m_PreviousEditorView = EditorSceneView::OpenRef();
			EditorSceneView::OpenRef() = true;
			m_EditorViewOverride = true;
			{
				std::ofstream output = OpenOutput(m_Directory / "editor_view_override.txt");
				output << "scene_view_requested=1\n";
				CloseOutput(output);
			}
		}
		// 診断用の寄り画角では遮蔽の再現条件が変わる.
		if (!m_IsGameplayCamera) {
			if (CameraManager* p_cameras = ServiceLocator::Get<CameraManager>()) {
				if (CameraBase* p_camera = p_cameras->GetActive()) { p_camera->SetFovY(0.35f); }
			}
		}
		// ヘッダー書き込みが終わってから、追記用のストリームを開く.
		if (buffered_logs) { m_BufferedLogs = std::make_unique<BufferedProbeLogs>(m_Directory, m_UseRealTime); }
	}
public:
	void Update() override
	{
		if (m_Finished && !m_CompletionPending) { return; }
		try {
			{
				CpuTraceScope total_scope(m_CpuTrace.get(), "update.total", m_Frame);
				UpdateProbe();
			}
			if (m_CompletionPending) {
				// 計測区間と全CSVを閉じてから成功を返す.
				if (m_BufferedLogs) { m_BufferedLogs->Finish(); }
				if (m_CpuTrace) { m_CpuTrace->Finish(); }
				WriteText(m_Directory / "result.txt", "complete: frames=" + std::to_string(m_Frame) + "\n");
				m_CompletionPending = false;
				PostQuitMessage(0);
			}
		}
		catch (const std::exception& error) { FailProbe(error.what()); }
	}
private:
	void UpdateProbe()
	{
		try {
			if (m_Rendered && m_Ready) {
				if (m_CaptureFrames) { Capture(); }
				if (m_CombatDodge) { RecordAfterimages(); RecordMovingSlash(); }
				CompleteFrame();
			}
			if (m_Finished) { return; }
			if (m_StepJitter) {
				const float step_dts[4] = { 1.0f / 60.0f, 1.0f / 20.0f, 1.0f / 120.0f, 1.0f / 40.0f };
				GameTime::SetDebugFixedDeltaTime(step_dts[m_Frame % 4]);
			}
			Player* p_player = ServiceLocator::Get<Player>();
			Boss* p_neutral_boss = (!m_Ready && m_NeutralStart) ? ServiceLocator::Get<Boss>() : nullptr;
			const bool neutral_ready = !m_NeutralStart || (p_neutral_boss && p_neutral_boss->GetLocalHeight() > 0.0f);
			if (!m_Ready && p_player && p_player->GetLocalHeight() > 0.0f && neutral_ready) {
				m_Ready = true;
				if (m_ComboSpeed != 0.0f) { CombatTuning::Get().AttackBaseSpeed = m_ComboSpeed; }
				if (m_CombatEntry != eCombatEntry::None) {
					p_player->SetPosition({ -18.0f, 0.0f, -6.0f });
					if (Boss* p_boss = ServiceLocator::Get<Boss>()) { p_boss->SetPosition({ -15.0f, 0.0f, 30.0f }); }
				}
				else if (m_RushSpeed != 0.0f) {
					p_player->SetPosition({ -8.0f, 0.0f, -8.0f });
					if (m_RushContact == eRushContact::None) {
						if (Boss* p_boss = ServiceLocator::Get<Boss>()) { p_boss->SetPosition({ -8.0f, 0.0f, 30.0f }); }
					}
					else {
						Boss* p_boss = ServiceLocator::Get<Boss>();
						if (!p_boss) { throw std::runtime_error("Rush contact requires Boss"); }
						Transform boss_transform = p_boss->GetTransform();
						if (m_RushContact == eRushContact::Body) { boss_transform.Position = DirectX::XMFLOAT3(-8.0f, 0.0f, -6.8f); }
						else { boss_transform.Position = DirectX::XMFLOAT3(-8.0f, 0.0f, -4.0f); }
						boss_transform.Rotation.y = DirectX::XM_PI;
						p_boss->SetTransform(boss_transform);
						if (m_RushContact == eRushContact::HitStop) {
							CombatTuning::Get().HitStopScale = 0.05f;
							CombatTuning::Get().HitStopDuration = 0.5f;
						}
						else if (m_RushContact == eRushContact::Control) {
							CombatTuning::Get().HitStopScale = 1.0f;
							CombatTuning::Get().HitStopDuration = 0.5f;
						}
						CombatTuning::Get().Boss1Windup = 10.0f;
						p_boss->ChangeState(BossState::eID::Attack);
					}
					CombatTuning::Get().AttackBaseSpeed = m_RushSpeed;
					CombatTuning::Get().ComboSpeedPerCombo = 0.0f;
				}
				else if (IsComboContactProbe()) {
					p_player->SetPosition({ -8.0f, 0.0f, -8.0f });
					Boss* p_contact_boss = ServiceLocator::Get<Boss>();
					if (!p_contact_boss) { throw std::runtime_error("Combo contact requires Boss"); }
					Transform contact_transform = p_contact_boss->GetTransform();
					contact_transform.Position = DirectX::XMFLOAT3(-8.0f, 0.0f, -4.0f);
					contact_transform.Rotation.y = DirectX::XM_PI;
					p_contact_boss->SetTransform(contact_transform);
					p_contact_boss->SetHealth(1000.0f, 1000.0f);
					if (m_RushContact == eRushContact::HitStop) {
						CombatTuning::Get().HitStopScale = 0.05f;
						CombatTuning::Get().HitStopDuration = 0.5f;
					}
					else if (m_RushContact == eRushContact::Control) {
						CombatTuning::Get().HitStopScale = 1.0f;
						CombatTuning::Get().HitStopDuration = 0.5f;
					}
					CombatTuning::Get().Boss1Windup = 10.0f;
					p_contact_boss->ChangeState(BossState::eID::Attack);
				}
				else if (m_MovementProbe || m_CombatDodge || m_ComboProbe != eComboProbe::None || m_StopCase != eStopCase::None) {
					p_player->SetPosition({ -8.0f, 0.0f, -8.0f });
					if (Boss* p_boss = ServiceLocator::Get<Boss>()) { p_boss->SetPosition({ -15.0f, 0.0f, 30.0f }); }
					if (m_StopCase != eStopCase::None) {
						p_player->SetRunMoveSpeed(m_StopSpeed);
						p_player->SetRunAutoAnimSpeed(true);
					}
					if (m_TurnCase != eTurnCase::None) {
						p_player->SetRunMoveSpeed(m_TurnCase == eTurnCase::Speed4 ? 4.0f : (m_TurnCase == eTurnCase::Speed12 ? 12.0f : 8.0f));
						p_player->SetRunAutoAnimSpeed(true);
					}
				}
				// 初期位置を置いた直後だけ、比較用の待機状態へ揃える.
				if (m_NeutralStart) { ApplyNeutralStart(p_player); }
				if (m_ComboSpeed != 0.0f && m_ComboElapsedClock && m_RushContact == eRushContact::None) {
					// 時計と入力の比較には、命中によるスローを混ぜない.
					if (Boss* p_boss = ServiceLocator::Get<Boss>()) { p_boss->SetDamageColliderActive(false); }
				}
				if (m_IsMovementLockOn) {
					CameraManager* p_cameras = ServiceLocator::Get<CameraManager>();
					if (!p_cameras) { throw std::runtime_error("Movement LockOn requires CameraManager"); }
					CameraBase* p_camera = p_cameras->Find("LockOn");
					if (!p_camera) { throw std::runtime_error("Movement LockOn requires registered camera"); }
					p_cameras->SetActive("LockOn");
					if (p_cameras->GetActive() != p_camera || std::string(p_cameras->GetActiveName()) != "LockOn") {
						throw std::runtime_error("Movement LockOn activation failed");
					}
					std::ofstream marker = OpenOutput(m_Directory / "movement_camera_setup.json");
					marker << "{\"requested\":\"LockOn\",\"frame\":" << m_Frame << ",\"framing_request\":";
					if (m_LockOnFramingCompare.empty()) { marker << "null"; }
					else { marker << '"' << m_LockOnFramingCompare << '"'; }
					marker << "}\n";
					marker.flush();
					if (!marker) { throw std::runtime_error("Movement camera marker write failed"); }
					CloseOutput(marker);
				}
				if (m_CameraFramingRequested) {
					CameraManager* p_framing_cameras = ServiceLocator::Get<CameraManager>();
					if (!p_framing_cameras) { throw std::runtime_error("Camera framing requires CameraManager"); }
					CameraBase* p_fov_camera = nullptr;
					ThirdPersonCamera* p_third_camera = nullptr;
					if (m_CameraFraming == eCameraFraming::LockOn) {
						CameraBase* p_lockon_camera = p_framing_cameras->Find("LockOn");
						if (!p_lockon_camera) { throw std::runtime_error("Camera framing requires a registered LockOn camera"); }
						p_framing_cameras->SetActive("LockOn");
						if (p_framing_cameras->GetActive() != p_lockon_camera ||
							std::string(p_framing_cameras->GetActiveName()) != "LockOn") { throw std::runtime_error("Camera framing requires the active LockOn camera"); }
						p_fov_camera = p_lockon_camera;
					}
					else {
						CameraBase* p_found_camera = p_framing_cameras->GetActive();
						if (!p_found_camera) { throw std::runtime_error("Camera framing requires an active camera"); }
						if (std::string(p_framing_cameras->GetActiveName()) != "Third") { throw std::runtime_error("Camera framing requires the active Third camera"); }
						p_third_camera = dynamic_cast<ThirdPersonCamera*>(p_found_camera);
						if (!p_third_camera) { throw std::runtime_error("Camera framing requires ThirdPersonCamera"); }
						if (p_framing_cameras->GetActive() != p_third_camera) { throw std::runtime_error("Camera framing requires the active camera to stay Third"); }
						if (m_CameraFraming == eCameraFraming::Oblique45) {
							p_third_camera->SetDistance(9.0f);
							p_third_camera->SetYaw(-DirectX::XM_PIDIV4);
							p_third_camera->SetPitch(0.12f);
						}
						else if (m_CameraFraming == eCameraFraming::Oblique60) {
							p_third_camera->SetDistance(9.0f);
							p_third_camera->SetYaw(-DirectX::XM_PI / 3.0f);
							p_third_camera->SetPitch(0.12f);
						}
						p_fov_camera = p_third_camera;
					}
					std::ofstream framing_setup = OpenOutput(m_Directory / "camera_framing_setup.json");
					framing_setup << std::setprecision(9) << "{\n  \"mode\": \"" << CameraFramingName() << "\",\n"
						<< "  \"requested\": \"" << CameraFramingToken() << "\",\n  \"requested_distance\": ";
					if (m_CameraFraming == eCameraFraming::Legacy || m_CameraFraming == eCameraFraming::LockOn) { framing_setup << "null"; }
					else { framing_setup << 9.0f; }
					framing_setup << ",\n  \"requested_yaw\": ";
					if (m_CameraFraming == eCameraFraming::Legacy || m_CameraFraming == eCameraFraming::LockOn) { framing_setup << "null"; }
					else if (m_CameraFraming == eCameraFraming::Oblique45) { framing_setup << -DirectX::XM_PIDIV4; }
					else { framing_setup << -DirectX::XM_PI / 3.0f; }
					framing_setup << ",\n  \"requested_pitch\": ";
					if (m_CameraFraming == eCameraFraming::Legacy || m_CameraFraming == eCameraFraming::LockOn) { framing_setup << "null"; }
					else { framing_setup << 0.12f; }
					framing_setup << ",\n  \"fov_y\": " << p_fov_camera->GetFovY()
						<< ",\n  \"fov_unchanged\": true,\n"
						<< "  \"note\": \"eye/look apply on normal camera Update; gameplay_camera.csv is authoritative\"\n}\n";
					framing_setup.flush();
					if (!framing_setup) { throw std::runtime_error("Camera framing setup write failed"); }
					CloseOutput(framing_setup);
				}
			}
			if (p_player && m_IsolateDamage) { p_player->SetDamageColliderActive(false); }
			if (m_CombatDodge && m_Ready && m_Frame == 41) {
				if (Boss* p_boss = ServiceLocator::Get<Boss>()) {
					Transform transform = p_boss->GetTransform();
					transform.Position = p_player->GetPosition();
					transform.Position.z += 2.0f;
					transform.Rotation.y = DirectX::XM_PI;
					p_boss->SetTransform(transform);
					if (m_DodgeContact) {
						if (m_FixedContactSeed && !m_ContactSeedApplied) {
							// 強制攻撃後の追撃抽選を、比較する試行間で揃える.
							MyRand::detail::Engine().seed(0u);
							std::ofstream seed_marker = OpenOutput(m_Directory / "contact_seed.txt");
							seed_marker << "seed=0\nframe=41\n";
							seed_marker.flush();
							if (!seed_marker) { throw std::runtime_error("Contact seed marker write failed"); }
							m_ContactSeedApplied = true;
							CloseOutput(seed_marker);
						}
						p_boss->ChangeState(BossAttackState());
					}
				}
			}
			if (!m_Ready && ++m_TotalFrames > 900) { throw std::runtime_error("Player model readiness timeout"); }
			const bool attack = m_Ready && m_StopCase == eStopCase::None && (m_Frame < 2 || (m_Frame >= 90 && m_Frame < 180));
			const bool run = m_Ready && m_Frame >= 55 && m_Frame < 80;
			m_Held = attack ? VirtualPad::eGameAction::Attack : VirtualPad::eGameAction::None;
			m_Move = { 0.0f, run ? 1.0f : 0.0f };
			if (m_MovementProbe) {
				m_Held = VirtualPad::eGameAction::None;
				m_Move = {};
				if (m_Frame >= 10 && m_Frame < 40u + m_TurnDelay) { m_Move = { 0.0f, 1.0f }; }
				else if (m_Frame >= 40u + m_TurnDelay && m_Frame < 70u + m_TurnDelay) { m_Move = { 1.0f, 0.0f }; }
				else if (m_Frame >= 70u + m_TurnDelay && m_Frame < 100u + m_TurnDelay) { m_Move = { 0.0f, -1.0f }; }
				else if (m_Frame >= 100u + m_TurnDelay && m_Frame < 130u + m_TurnDelay) { m_Move = { -1.0f, 0.0f }; }
				else if (m_Frame >= 130u + m_TurnDelay && m_Frame < 150u + m_TurnDelay) { m_Move = { 0.7071068f, 0.7071068f }; }
				if (m_Frame == 160u + m_TurnDelay || m_Frame == 200u + m_TurnDelay || m_Frame == 240u + m_TurnDelay) {
					m_Held = VirtualPad::eGameAction::Dodge;
					m_Move = m_Frame == 160u + m_TurnDelay ? DirectX::XMFLOAT2{ 1.0f, 0.0f } :
						(m_Frame == 200u + m_TurnDelay ? DirectX::XMFLOAT2{ 0.0f, -1.0f } : DirectX::XMFLOAT2{});
				}
			}
			if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
				if (m_FootInspection) {
					m_Held = VirtualPad::eGameAction::None;
					m_Move = {};
					if (m_Frame >= 10 && m_Frame < 30) { m_Move = { 0.0f, 1.0f }; }
					else if (m_Frame >= 30 && m_Frame < 50) { m_Move = { 0.0f, -1.0f }; }
					else if (m_Frame >= 50 && m_Frame < 70) { m_Move = { 1.0f, 0.0f }; }
					else if (m_Frame >= 70 && m_Frame < 90) { m_Move = { -1.0f, 0.0f }; }
				}
				if (m_CombatDodge) {
					m_Move = {};
					// 固定接触試験には、準備中や接触前の攻撃を混ぜない.
					m_Held = m_Ready && !m_FixedContactSeed && m_Frame < 2 ? VirtualPad::eGameAction::Attack : VirtualPad::eGameAction::None;
					if (!m_DodgeContact && (m_Frame == 10 || m_Frame == 42)) {
						m_Held = VirtualPad::eGameAction::Dodge;
						m_Move = { 1.0f, 0.0f };
					}
					if (m_DodgeContact && !m_ContactControl && !m_ContactInputSent && m_Frame > 41 &&
						static_cast<float>(m_Frame - 41) / 30.0f >= BossAttackWindup() - 0.1f) {
						m_Held = m_ContactParry ? VirtualPad::eGameAction::Parry : VirtualPad::eGameAction::Dodge;
						if (m_DodgeDirectionSet) { m_Move = DodgeDirectionMove(); }
						m_ContactInputSent = true;
					}
					if (m_ParryCounterAttack && m_Ready && p_player) {
						if (p_player->HasParryReactionTarget()) { m_ParryCounterReacted = true; }
						if (m_ParryCounterReacted && !m_ParryCounterAttackSent && p_player->GetCurrentStateID() == PlayerState::eID::Idle) {
							Boss* p_boss = ServiceLocator::Get<Boss>();
							if (p_boss && p_boss->GetCurrentStateID() == BossState::eID::ParryReaction) {
								m_Held = VirtualPad::eGameAction::Attack;
								m_ParryCounterAttackSent = true;
							}
						}
					}
				}
				if (m_DodgeInspection) {
					m_Move = {};
					m_Held = VirtualPad::eGameAction::None;
					if (m_Frame == 10 || m_Frame == 50) {
						m_Held = VirtualPad::eGameAction::Dodge;
						m_Move = m_Frame == 10 ? DirectX::XMFLOAT2{ 1.0f, 0.0f } : DirectX::XMFLOAT2{ 0.0f, -1.0f };
					}
				}
				if (m_ParryInspection) {
					m_Move = {};
					m_Held = !m_HitInspection && (m_Frame == 10 || m_Frame == 65 || m_Frame == 120)
						? VirtualPad::eGameAction::Parry : VirtualPad::eGameAction::None;
					if (m_Ready && m_Frame == 60) {
						if (Boss* p_boss = ServiceLocator::Get<Boss>()) {
							Transform transform = p_boss->GetTransform();
							transform.Position = p_player->GetPosition();
							transform.Position.z += 2.0f;
							transform.Rotation.y = DirectX::XM_PI;
							p_boss->SetTransform(transform);
						}
					}
				}
				if (m_SpecialInspection) {
					m_Move = {};
					m_Held = m_SpecialContact && m_Frame < 2
						? VirtualPad::eGameAction::Attack : VirtualPad::eGameAction::None;
					if (m_Ready && m_Frame == (m_SpecialContact ? 60u : 10u)) {
						if (m_SpecialContact) {
							if (Boss* p_boss = ServiceLocator::Get<Boss>()) {
								p_boss->SetPosition({ p_player->GetPosition().x, 0.0f, p_player->GetPosition().z + 2.0f });
							}
						}
						p_player->ChargeUltByRatio(1.0f);
						m_Held = VirtualPad::eGameAction::SpecialAttack;
					}
				}
				if (m_FinisherPause) {
					// 撃破演出の進行中だけ、既存のPauseアクションで時計を止めて再開する.
					if (m_Frame == 80u) {
						if (!m_Main.IsFinisherPlaying()) { throw std::runtime_error("Finisher pause requires a playing finisher"); }
						m_Held = VirtualPad::eGameAction::Pause;
					}
					else if (m_Frame == 86u) {
						if (!GameTime::IsPaused()) { throw std::runtime_error("Finisher resume requires a paused clock"); }
						m_Held = VirtualPad::eGameAction::Pause;
					}
				}
				if (m_ComboProbe != eComboProbe::None) {
					m_Move = {};
					m_Held = VirtualPad::eGameAction::None;
					m_ExtraHeld = VirtualPad::eGameAction::None;
					if (IsPriorityProbe()) {
						if ((m_ComboProbe == eComboProbe::PriorityRunDodge || m_ComboProbe == eComboProbe::PriorityRunParry) && m_Frame >= 2 && m_Frame <= 8) {
							m_Move = { 0.0f, 1.0f };
						}
						if (m_Frame == 8) {
							const bool parry = m_ComboProbe == eComboProbe::PriorityIdleParry || m_ComboProbe == eComboProbe::PriorityRunParry;
							if (m_PriorityCompetingAttack) {
								m_Held = VirtualPad::eGameAction::Attack;
								m_ExtraHeld = parry ? VirtualPad::eGameAction::Parry : VirtualPad::eGameAction::Dodge;
							}
							else {
								m_Held = parry ? VirtualPad::eGameAction::Parry : VirtualPad::eGameAction::Dodge;
							}
						}
					}
					else if (m_Ready && m_Frame < 2) { m_Held = VirtualPad::eGameAction::Attack; }
					else if (m_ComboProbe == eComboProbe::Early && m_Frame == ComboTempoFrame(24u)) { m_Held = VirtualPad::eGameAction::Attack; }
					else if (m_ComboProbe == eComboProbe::Expired && m_Frame == ComboTempoFrame(19u)) { m_Held = VirtualPad::eGameAction::Attack; }
					else if (m_ComboProbe == eComboProbe::Direct && m_Frame == ComboTempoFrame(28u)) { m_Held = VirtualPad::eGameAction::Attack; }
					else if (m_ComboProbe == eComboProbe::Chain && p_player &&
						(p_player->GetCurrentStateID() == PlayerState::eID::AttackCombo_0 ||
							p_player->GetCurrentStateID() == PlayerState::eID::AttackCombo_1)) {
						m_Held = VirtualPad::eGameAction::Attack;
					}
					else if (m_ComboProbe == eComboProbe::Defense) {
						if (m_DodgeDirectionSet) {
							if (m_Ready && m_Frame < ScaledProbeFrame(2u)) { m_Held = VirtualPad::eGameAction::Attack; }
							else if (m_Frame == ScaledProbeFrame(24u)) { m_Held = VirtualPad::eGameAction::Attack; }
							else if (m_Frame == ScaledProbeFrame(26u)) {
								m_Held = VirtualPad::eGameAction::Dodge;
								m_ExtraHeld = VirtualPad::eGameAction::Parry;
								m_Move = DodgeDirectionMove();
							}
						}
						else if (m_Frame == ComboTempoFrame(24u)) { m_Held = VirtualPad::eGameAction::Attack; }
						else if (m_Frame == ComboTempoFrame(26u)) {
							m_Held = VirtualPad::eGameAction::Dodge;
							m_ExtraHeld = VirtualPad::eGameAction::Parry;
							m_Move = { 1.0f, 0.0f };
						}
					}
				}
					if (m_StopCase != eStopCase::None) {
					m_Held = VirtualPad::eGameAction::None;
					m_ExtraHeld = VirtualPad::eGameAction::None;
					m_Move = {};
					if (m_Frame >= m_StopStartFrame && m_Frame < m_StopFrame) { m_Move = { 0.0f, 1.0f }; }
					else if (m_Frame >= m_StopFrame + m_StopInterruptOffset) {
						if (m_StopCase == eStopCase::Restart) { m_Move = { 1.0f, 0.0f }; }
					}
					if (m_Frame == m_StopFrame + m_StopInterruptOffset) {
						if (m_StopCase == eStopCase::Attack) { m_Held = VirtualPad::eGameAction::Attack; }
						else if (m_StopCase == eStopCase::Dodge) {
							m_Held = VirtualPad::eGameAction::Dodge;
							m_Move = { 1.0f, 0.0f };
						}
						else if (m_StopCase == eStopCase::Parry) { m_Held = VirtualPad::eGameAction::Parry; }
					}
				}
				if (m_TurnCase != eTurnCase::None) {
					m_Held = VirtualPad::eGameAction::None;
					m_ExtraHeld = VirtualPad::eGameAction::None;
					m_Move = {};
					if (m_TurnElapsed >= 1.0 / 3.0 && p_player) {
						if (!m_TurnStarted) {
							const float clip = p_player->GetCurrentAnimationSeconds();
							if (p_player->GetCurrentStateID() == PlayerState::eID::Run && clip >= 0.49f && clip <= 0.56f) {
								m_TurnStarted = true;
								m_TurnStartTime = m_TurnElapsed;
							}
						}
						if (!m_TurnStarted) { m_Move = { 0.0f, 1.0f }; }
						else if (m_TurnCase == eTurnCase::Stop || m_TurnCase == eTurnCase::Attack || m_TurnCase == eTurnCase::Dodge) {
							const double since_turn = m_TurnElapsed - m_TurnStartTime;
							if (since_turn < 1.0 / 30.0) { m_Move = { 1.0f, 0.0f }; }
							else if (!m_TurnInterruptSent) {
								m_TurnInterruptSent = true;
								if (m_TurnCase == eTurnCase::Attack) { m_Held = VirtualPad::eGameAction::Attack; }
								else if (m_TurnCase == eTurnCase::Dodge) {
									m_Held = VirtualPad::eGameAction::Dodge;
									m_ExtraHeld = VirtualPad::eGameAction::Parry;
									m_Move = { 1.0f, 0.0f };
								}
							}
						}
						else { m_Move = { 1.0f, 0.0f }; }
					}
				}
				if (m_RushSpeed != 0.0f) {
					m_Held = (m_Ready && m_Frame < 2) ? VirtualPad::eGameAction::Attack : VirtualPad::eGameAction::None;
					m_Move = {};
					m_ExtraHeld = VirtualPad::eGameAction::None;
				}
				if (m_CombatEntry != eCombatEntry::None) {
					m_Held = (m_Ready && m_Frame == m_CombatEntryFrame) ? VirtualPad::eGameAction::Attack : VirtualPad::eGameAction::None;
					m_Move = (m_Ready && m_Frame < m_CombatEntryFrame && m_CombatEntry == eCombatEntry::Run) ? DirectX::XMFLOAT2{ 0.0f, 1.0f } : DirectX::XMFLOAT2{};
					m_ExtraHeld = VirtualPad::eGameAction::None;
					if (m_CombatEntryInterrupt != eCombatEntryInterrupt::None && m_Ready && m_Frame == m_CombatEntryFrame + 2u) {
						if (m_CombatEntryInterrupt == eCombatEntryInterrupt::Dodge) {
							m_Held = VirtualPad::eGameAction::Dodge;
							m_Move = { 1.0f, 0.0f };
						}
						else {
							m_Held = VirtualPad::eGameAction::Parry;
							m_Move = { 0.0f, 0.0f };
						}
					}
				}
				if (m_DodgeExitProbe && m_Ready && m_DodgeExitAction != eDodgeExitAction::Control &&
					m_Frame >= m_DodgeExitFrame && m_Frame < m_DodgeExitFrame + m_DodgeExitHold) {
					m_ExtraHeld = VirtualPad::eGameAction::None;
					m_Move = {};
					if (m_DodgeExitAction == eDodgeExitAction::Parry) { m_Held = VirtualPad::eGameAction::Parry; }
					else if (m_DodgeExitAction == eDodgeExitAction::Dodge) { m_Held = VirtualPad::eGameAction::Dodge; m_Move = { 1.0f, 0.0f }; }
					else if (m_DodgeExitAction == eDodgeExitAction::Attack) { m_Held = VirtualPad::eGameAction::Attack; }
					else { m_Held = VirtualPad::eGameAction::Dodge; m_ExtraHeld = VirtualPad::eGameAction::Parry; m_Move = { 1.0f, 0.0f }; }
				}
				if (m_RecoveryCase != eRecoveryCase::None && m_Ready && m_Frame >= 88u) {
					m_Held = VirtualPad::eGameAction::None;
					m_ExtraHeld = VirtualPad::eGameAction::None;
					m_Move = {};
					const unsigned int pulse_frame = RecoveryPulseFrame();
					if (m_RecoveryCase == eRecoveryCase::RunEarly) {
						if (m_Frame == pulse_frame) { m_Move = { 1.0f, 0.0f }; }
					}
					else if (m_RecoveryCase == eRecoveryCase::RunAfter) {
						if (m_Frame >= pulse_frame && m_Frame <= pulse_frame + 9u) { m_Move = { 1.0f, 0.0f }; }
					}
					else if (m_Frame == pulse_frame) {
						if (m_RecoveryCase == eRecoveryCase::DodgeEarly || m_RecoveryCase == eRecoveryCase::DodgeAfter) {
							m_Held = VirtualPad::eGameAction::Dodge;
							m_Move = { 1.0f, 0.0f };
						}
						else if (m_RecoveryCase == eRecoveryCase::ParryEarly || m_RecoveryCase == eRecoveryCase::ParryAfter) {
							m_Held = VirtualPad::eGameAction::Parry;
						}
						else {
							m_Held = VirtualPad::eGameAction::Attack;
						}
					}
				}
				p_pad->SetDebugProbeInput(m_Held, m_Move, m_ExtraHeld);
			}
			const bool timing_probe = m_Ready && m_RushContact != eRushContact::None;
			const float timing_pre_dt = timing_probe ? GameTime::GetDeltaTime() : 0.0f;
			const float timing_pre_scale = timing_probe ? GameTime::GetTimeScale() : 0.0f;
			if (m_CameraShakeProbe) {
				m_ShakeRequested = false;
				if (m_Ready && m_Frame == 20 && !m_ShakeTriggered) {
					if (CameraManager* p_shake_cameras = ServiceLocator::Get<CameraManager>()) {
						if (CameraBase* p_shake_camera = p_shake_cameras->GetActive()) {
							p_shake_camera->Shake(0.15f, 0.4f);
							m_ShakeTriggered = true;
							m_ShakeRequested = true;
						}
					}
				}
			}
			{
				CpuTraceScope update_scope(m_CpuTrace.get(), "main.update", m_Frame);
				m_Main.Update();
			}
			if (timing_probe) {
				const float timing_post_dt = GameTime::GetDeltaTime();
				const float timing_post_scale = GameTime::GetTimeScale();
				const float timing_playback = p_player ? p_player->GetAnimPlaybackSpeed() : 0.0f;
				const unsigned long long timing_wall = GetTickCount64();
				{
					std::ofstream output = OpenOutput(m_Directory / "rush_timing.csv", std::ios::app);
					output
					<< std::setprecision(9) << m_Frame << ',' << timing_pre_dt << ',' << timing_post_dt << ','
					<< timing_pre_scale << ',' << timing_post_scale << ',' << timing_playback << ',' << timing_wall << '\n';
					CloseOutput(output);
				}
			}
			if (m_Ready && m_TurnCase != eTurnCase::None) {
				m_TurnElapsed += static_cast<double>(GameTime::GetDeltaTime());
				if (!m_TurnStarted && m_TurnElapsed > 5.0) { throw std::runtime_error("Player turn start timeout"); }
			}
		}
		catch (const std::exception& error) {
			FailProbe(error.what());
		}
	}
public:
	void LateUpdate() override
	{
		try {
			CpuTraceScope total_scope(m_CpuTrace.get(), "late.total", m_Frame);
			if (m_Finished) { return; }
			{
				CpuTraceScope late_scope(m_CpuTrace.get(), "main.late", m_Frame);
				m_Main.LateUpdate();
			}
			if (!m_Ready) { return; }
			Player* p_player = ServiceLocator::Get<Player>();
			Boss* p_boss = ServiceLocator::Get<Boss>();
			if (!p_player) { return; }
			const DirectX::XMFLOAT3& pos = p_player->GetPosition();
			if (!m_IsGameplayCamera && (m_MovementProbe || m_CombatDodge || m_ComboProbe != eComboProbe::None || m_StopCase != eStopCase::None || m_RushSpeed != 0.0f || m_CombatEntry != eCombatEntry::None)) {
				if (DirectX12* p_dx = ServiceLocator::Get<DirectX12>()) {
					const DirectX::XMFLOAT3 eye{ pos.x + 3.5f, pos.y + 2.5f, pos.z - 4.8f };
					const DirectX::XMFLOAT3 look{ pos.x, pos.y + 0.9f, pos.z };
					const DirectX::XMMATRIX view = DirectX::XMMatrixLookAtLH(DirectX::XMLoadFloat3(&eye),
						DirectX::XMLoadFloat3(&look), DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f));
					p_dx->SetCamera(view, DirectX::XMMatrixPerspectiveFovLH(0.55f, 874.0f / 492.0f, 0.1f, 200.0f), eye);
					p_dx->WaitForGPU();
					p_dx->UpdateSceneBuffer();
				}
			}
			if (m_IsGameplayCamera) {
				if (CameraManager* p_game_cameras = ServiceLocator::Get<CameraManager>()) {
					if (CameraBase* p_game_camera = p_game_cameras->GetActive()) {
						const DirectX::XMFLOAT3 game_eye = p_game_camera->GetPosition();
						const DirectX::XMFLOAT3 game_look = p_game_camera->GetLook();
						std::ofstream legacy_camera;
						std::ostream& camera_log = AppendLogStream(BufferedProbeLogs::eTarget::GameplayCamera, legacy_camera);
						camera_log
							<< std::setprecision(9) << m_Frame << ',' << p_game_cameras->GetActiveName() << ','
							<< game_eye.x << ',' << game_eye.y << ',' << game_eye.z << ','
							<< game_look.x << ',' << game_look.y << ',' << game_look.z << ','
							<< p_game_camera->GetYaw() << ',' << p_game_camera->GetPitch() << ',' << p_game_camera->GetFovY() << '\n';
						if (m_BufferedLogs) { m_BufferedLogs->Check(BufferedProbeLogs::eTarget::GameplayCamera); }
						if (legacy_camera.is_open()) { CloseOutput(legacy_camera); }
					}
				}
			}
			if (m_IsGameplayCamera && m_FixedContactSeed && m_DodgeContact) {
				CameraManager* p_cameras = ServiceLocator::Get<CameraManager>();
				CameraBase* p_camera = p_cameras ? p_cameras->GetActive() : nullptr;
				if (!p_camera) { throw std::runtime_error("Damage camera record requires an active camera"); }
				const DirectX::XMFLOAT3 eye = p_camera->GetPosition();
				const DirectX::XMMATRIX& view = p_camera->GetViewMatrix();
				DirectX::XMFLOAT3 view_eye{};
				DirectX::XMStoreFloat3(&view_eye, DirectX::XMMatrixInverse(nullptr, view).r[3]);
				DirectX::XMFLOAT4X4 view_values{};
				DirectX::XMStoreFloat4x4(&view_values, view);
				DirectX::XMFLOAT3 move_forward{}, move_right{};
				p_camera->GetMovementBasis(move_forward, move_right);
				std::ofstream damage_camera = OpenOutput(m_Directory / "damage_camera.csv", std::ios::app);
				damage_camera << std::setprecision(9) << m_Frame << ',' << p_player->GetHealth().GetHP() << ','
					<< GameTime::GetDeltaTime() << ',' << p_player->GetTransform().Scale.y << ','
					<< eye.x << ',' << eye.y << ',' << eye.z << ',' << view_eye.x << ',' << view_eye.y << ',' << view_eye.z;
				for (int index = 0; index < 16; ++index) { damage_camera << ',' << view_values.m[index / 4][index % 4]; }
				damage_camera << ',' << move_forward.x << ',' << move_forward.y << ',' << move_forward.z << ','
					<< move_right.x << ',' << move_right.y << ',' << move_right.z << '\n';
				damage_camera.flush();
				if (!damage_camera) { throw std::runtime_error("Damage camera row write failed"); }
				CloseOutput(damage_camera);
			}
			if (m_CameraShakeProbe) {
				if (CameraManager* p_basis_cameras = ServiceLocator::Get<CameraManager>()) {
					if (CameraBase* p_basis_camera = p_basis_cameras->GetActive()) {
						const DirectX::XMFLOAT3 render_forward = p_basis_camera->GetForward();
						const DirectX::XMFLOAT3 render_right   = p_basis_camera->GetRight();
						DirectX::XMFLOAT3 move_forward = {};
						DirectX::XMFLOAT3 move_right   = {};
						p_basis_camera->GetMovementBasis(move_forward, move_right);
						{
							std::ofstream output = OpenOutput(m_Directory / "camera_basis.csv", std::ios::app);
							output
							<< std::setprecision(9) << m_Frame << ',' << (m_ShakeRequested ? 1 : 0) << ','
							<< render_forward.x << ',' << render_forward.y << ',' << render_forward.z << ','
							<< render_right.x << ',' << render_right.y << ',' << render_right.z << ','
							<< move_forward.x << ',' << move_forward.y << ',' << move_forward.z << ','
							<< move_right.x << ',' << move_right.y << ',' << move_right.z << '\n';
							CloseOutput(output);
						}
					}
				}
			}
			{
				std::ofstream legacy_states;
				std::ostream& state_log = AppendLogStream(BufferedProbeLogs::eTarget::States, legacy_states);
				state_log
					<< m_Frame << ',' << static_cast<int>(p_player->GetCurrentStateID()) << ','
					<< p_player->GetCurrentAnimationSeconds() << ',' << p_player->IsAttackColliderActive() << ','
					<< p_player->GetHealth().GetHP() << ',' << (p_boss ? p_boss->GetHealth().GetHP() : -1.0f)
					<< ',' << pos.x << ',' << pos.y << ',' << pos.z << ',' << p_player->GetTransform().Rotation.y
					<< ',' << m_Move.x << ',' << m_Move.y << ',' << static_cast<int>(m_Held)
					<< ',' << p_player->IsDamageColliderActive() << ',' << (p_boss && p_boss->IsAttackColliderActive())
					<< ',' << (p_boss ? static_cast<int>(p_boss->GetCurrentStateID()) : -1)
					<< ',' << (p_boss ? p_boss->GetPosition().x : 0.0f) << ',' << (p_boss ? p_boss->GetPosition().z : 0.0f)
					<< ',' << p_player->IsParryColliderActive() << ',' << p_player->HasParryReactionTarget()
					<< ',' << static_cast<int>(m_ExtraHeld) << ',' << p_player->GetCurrentAnimationDurationSeconds()
					<< ',' << p_player->GetAnimPlaybackSpeed() << ',' << p_player->GetCombo()
					<< ',' << p_player->GetCurrentUltValue() << '\n';
				if (m_BufferedLogs) { m_BufferedLogs->Check(BufferedProbeLogs::eTarget::States); }
				if (legacy_states.is_open()) { CloseOutput(legacy_states); }
			}
			if (m_SpecialInspection) {
				std::ofstream finisher = OpenOutput(m_Directory / "finisher.csv", std::ios::app);
				finisher << std::setprecision(9) << m_Frame << ','
					<< (m_Main.IsFinisherPlaying() ? 1 : 0) << ','
					<< (m_Main.IsFinisherCompleted() ? 1 : 0) << ','
					<< (m_Main.IsFinisherAnimationFallback() ? 1 : 0) << ','
					<< (GameTime::IsPaused() ? 1 : 0) << ','
					<< p_player->GetCurrentAnimationSeconds() << ','
					<< p_player->GetCurrentAnimationDurationSeconds() << ','
					<< static_cast<int>(p_player->GetCurrentStateID()) << ','
					<< p_player->IsAttackColliderActive() << ','
					<< p_player->GetHealth().GetHP() << ','
					<< (p_boss ? p_boss->GetHealth().GetHP() : -1.0f) << ','
					<< (m_Main.IsBuiltinFinisher() ? 1 : 0) << ',' << m_Main.GetFinisherBossReactionStage() << ','
					<< (p_boss ? p_boss->GetCurrentAnimationSeconds() : 0.0f) << ','
					<< (p_boss ? p_boss->GetCurrentAnimationDurationSeconds() : 0.0f) << ','
					<< (p_boss ? p_boss->GetAnimPlaybackSpeed() : 0.0f) << '\n';
				finisher.flush();
				if (!finisher) { throw std::runtime_error("Finisher row write failed"); }
				if (p_player->GetCurrentStateID() == PlayerState::eID::SpecialMove) {
					DirectX::XMFLOAT3 hands[2]{};
					if (!p_player->TryGetBoneWorldPosition("player_Hand_L", hands[0]) ||
						!p_player->TryGetBoneWorldPosition("player_Hand_R", hands[1])) {
						throw std::runtime_error("Special pose missing hands");
					}
					const DirectX::XMMATRIX inverse_actor = DirectX::XMMatrixInverse(nullptr, p_player->GetTransform().GetMatrix());
					std::ofstream pose = OpenOutput(m_Directory / "special_pose.csv", std::ios::app);
					pose << std::setprecision(9) << m_Frame << ',' << p_player->GetCurrentAnimationSeconds();
					for (DirectX::XMFLOAT3& hand : hands) {
						DirectX::XMStoreFloat3(&hand, DirectX::XMVector3TransformCoord(DirectX::XMLoadFloat3(&hand), inverse_actor));
						pose << ',' << hand.x << ',' << hand.y << ',' << hand.z;
					}
					pose << '\n';
					pose.flush();
					if (!pose) { throw std::runtime_error("Special pose row write failed"); }
					CloseOutput(pose);
				}
				CloseOutput(finisher);
			}
			if (m_ComboSpeed != 0.0f) {
				DirectX::XMFLOAT3 hand_l{}, hand_r{};
				if (!p_player->TryGetDebugBoneWorldPosition("player_Hand_L", hand_l) ||
					!p_player->TryGetDebugBoneWorldPosition("player_Hand_R", hand_r)) {
					throw std::runtime_error("Combo pose missing hands");
				}
				const Transform transform = p_player->GetTransform();
				std::ofstream pose = OpenOutput(m_Directory / "combo_pose.csv", std::ios::app);
				pose << std::setprecision(9) << m_Frame << ',' << static_cast<int>(p_player->GetCurrentStateID()) << ','
					<< p_player->GetCurrentAnimationSeconds() << ',' << hand_l.x << ',' << hand_l.y << ',' << hand_l.z << ','
					<< hand_r.x << ',' << hand_r.y << ',' << hand_r.z << ',' << pos.x << ',' << pos.y << ',' << pos.z << ','
					<< transform.Rotation.x << ',' << transform.Rotation.y << ',' << transform.Rotation.z << ','
					<< transform.Scale.x << ',' << transform.Scale.y << ',' << transform.Scale.z << ',' << p_player->GetModelFrontOffsetDeg() << '\n';
				pose.flush();
				if (!pose) { throw std::runtime_error("Combo pose write failed"); }
				CloseOutput(pose);
			}
			if (m_BossAttackProbe != eBossAttackProbe::None) {
				{
					std::ofstream output = OpenOutput(m_Directory / "boss_attack_probe.csv", std::ios::app);
					output
					<< std::setprecision(9) << m_Frame << ',' << (p_boss ? static_cast<int>(p_boss->GetCurrentStateID()) : -1) << ','
						<< (p_boss ? p_boss->GetPosition().y : 0.0f) << ',' << (p_boss ? p_boss->GetCurrentAnimationSeconds() : 0.0f)
						<< ',' << (p_boss ? p_boss->GetCurrentAnimationDurationSeconds() : 0.0f)
						<< ',' << (p_boss && p_boss->IsAttackColliderActive())
						<< ',' << (p_boss ? p_boss->GetTransform().Rotation.y : 0.0f) << ',' << GameTime::GetDeltaTime() << '\n';
					CloseOutput(output);
				}
			}
			if (m_UseRealTime) {
				std::ofstream legacy_realtime;
				std::ostream& realtime_log = AppendLogStream(BufferedProbeLogs::eTarget::Realtime, legacy_realtime);
				realtime_log
					<< std::setprecision(9) << m_Frame << ',' << GetTickCount64() << ',' << GameTime::GetDeltaTime() << ',' << GameTime::GetTimeScale() << '\n';
				if (m_BufferedLogs) { m_BufferedLogs->Check(BufferedProbeLogs::eTarget::Realtime); }
				if (legacy_realtime.is_open()) { CloseOutput(legacy_realtime); }
			}
			if (m_FootMetrics) {
				DirectX::XMFLOAT3 toeL{};
				DirectX::XMFLOAT3 toeR{};
				if (!p_player->TryGetDebugBoneWorldPosition("player_Toe_L", toeL)) { throw std::runtime_error("Foot metrics missing bone: player_Toe_L"); }
				if (!p_player->TryGetDebugBoneWorldPosition("player_Toe_R", toeR)) { throw std::runtime_error("Foot metrics missing bone: player_Toe_R"); }
				const int state = static_cast<int>(p_player->GetCurrentStateID());
				const float clipTime = p_player->GetCurrentAnimationSeconds();
				const float speed = p_player->GetDebugRunAnimSpeed();
				const int stop_mask = p_player->GetDebugStopSupportMask();
				const float stop_time = p_player->GetDebugStopPlacementTime();
				const auto simulation_dt = GameTime::GetDeltaTime();
				std::ofstream legacy_feet;
				std::ostream& feet = AppendLogStream(BufferedProbeLogs::eTarget::FeetWorld, legacy_feet);
				feet << std::setprecision(9) << m_Frame << ',' << state << ',' << clipTime << ",L,"
					<< toeL.x << ',' << toeL.y << ',' << toeL.z << ',' << pos.x << ',' << pos.y << ',' << pos.z << ',' << speed << ','
					<< stop_mask << ',' << stop_time << ',' << simulation_dt << '\n';
				feet << std::setprecision(9) << m_Frame << ',' << state << ',' << clipTime << ",R,"
					<< toeR.x << ',' << toeR.y << ',' << toeR.z << ',' << pos.x << ',' << pos.y << ',' << pos.z << ',' << speed << ','
					<< stop_mask << ',' << stop_time << ',' << simulation_dt << '\n';
				if (m_BufferedLogs) { m_BufferedLogs->Check(BufferedProbeLogs::eTarget::FeetWorld); }
				if (legacy_feet.is_open()) { CloseOutput(legacy_feet); }
			}
			if (m_CombatEntry != eCombatEntry::None) {
				DirectX::XMFLOAT3 hand_l{};
				DirectX::XMFLOAT3 hand_r{};
				if (!p_player->TryGetDebugBoneWorldPosition("player_Hand_L", hand_l) ||
					!p_player->TryGetDebugBoneWorldPosition("player_Hand_R", hand_r)) { throw std::runtime_error("Combat pose hand bone missing"); }
				std::ofstream pose = OpenOutput(m_Directory / "combat_pose.csv", std::ios::app);
				const DirectX::XMFLOAT3 hands[2] = { hand_l, hand_r };
				for (int side = 0; side < 2; ++side) {
					pose << std::setprecision(9) << m_Frame << ',' << static_cast<int>(p_player->GetCurrentStateID()) << ','
						<< p_player->GetCurrentAnimationSeconds() << ',' << (side == 0 ? 'L' : 'R') << ','
						<< hands[side].x << ',' << hands[side].y << ',' << hands[side].z << ','
						<< pos.x << ',' << pos.y << ',' << pos.z << ',' << GameTime::GetDeltaTime() << ',' << p_player->IsAttackColliderActive() << '\n';
				}
				pose.flush();
				if (!pose) { throw std::runtime_error("Combat pose write failed"); }
				CloseOutput(pose);
			}
			if (m_PresentStatistics) {
				DXGI_FRAME_STATISTICS frame_stats{};
				unsigned int last_count = 0;
				HRESULT stats_hr = E_POINTER;
				HRESULT last_hr = E_POINTER;
				LARGE_INTEGER query_counter{};
				LARGE_INTEGER qpc_frequency{};
				int qpc_ok = 0;
				int qpf_ok = 0;
				if (DirectX12* p_present_dx = ServiceLocator::Get<DirectX12>()) {
					const MyComPtr<IDXGISwapChain4> swap_chain = p_present_dx->GetSwapChain();
					if (swap_chain.Get() != nullptr) {
						stats_hr = swap_chain->GetFrameStatistics(&frame_stats);
						if (stats_hr != S_OK) { frame_stats = DXGI_FRAME_STATISTICS{}; }
						last_hr = swap_chain->GetLastPresentCount(&last_count);
						if (last_hr != S_OK) { last_count = 0; }
					}
				}
				qpc_ok = QueryPerformanceCounter(&query_counter) ? 1 : 0;
				qpf_ok = QueryPerformanceFrequency(&qpc_frequency) ? 1 : 0;
				if (qpc_ok == 0) { query_counter.QuadPart = 0; }
				if (qpf_ok == 0) { qpc_frequency.QuadPart = 0; }
				// S_OKでも値が0なら表示を確認できない.
				int valid = 0;
				if (stats_hr == S_OK && frame_stats.PresentCount > 0 && frame_stats.PresentRefreshCount > 0 && frame_stats.SyncRefreshCount > 0 && frame_stats.SyncQPCTime.QuadPart > 0 && qpc_ok != 0 && qpf_ok != 0 && qpc_frequency.QuadPart > 0) { valid = 1; }
				// 直前の統計であり、このframeの表示時刻ではない.
				{
					std::ofstream output = OpenOutput(m_Directory / "present_statistics.csv", std::ios::app);
					output
					<< m_Frame << ',' << static_cast<int>(stats_hr) << ',' << static_cast<int>(last_hr) << ',' << valid << ','
					<< frame_stats.PresentCount << ',' << frame_stats.PresentRefreshCount << ',' << frame_stats.SyncRefreshCount << ','
					<< frame_stats.SyncQPCTime.QuadPart << ',' << query_counter.QuadPart << ',' << qpc_frequency.QuadPart << ',' << last_count << '\n';
					CloseOutput(output);
				}
			}

		}
		catch (const std::exception& error) { FailProbe(error.what()); }
	}
	void Draw() override
	{
		try {
			if (m_Finished) { return; }
			if (m_Ready && m_SpecialInspection && m_IsGameplayCamera) { RecordFinisherCameraSubmission(); }
			m_Main.Draw();
			m_Rendered = true;

		}
		catch (const std::exception& error) { FailProbe(error.what()); }
	}

private:
	void FailProbe(const char* Message) noexcept
	{
		m_Finished = true;
		m_CompletionPending = false;
		try { WriteText(m_Directory / "result.txt", std::string{ "failed: " } + Message + "\n"); }
		catch (...) { std::fprintf(stderr, "Player probe failure result could not be saved\n"); }
		PostQuitMessage(1);
	}
	void RecordFinisherCameraSubmission()
	{
		DirectX12* p_dx = ServiceLocator::Get<DirectX12>();
		CameraManager* p_cameras = ServiceLocator::Get<CameraManager>();
		CameraBase* p_active = p_cameras ? p_cameras->GetActive() : nullptr;
		const DirectX12::SceneData* p_scene = p_dx ? p_dx->GetMappedSceneData() : nullptr;
		std::ofstream output = OpenOutput(m_Directory / "finisher_camera_submission.csv", std::ios::app);
		output << std::setprecision(9) << m_Frame << ',' << (p_dx ? p_dx->GetFrameIndex() : 0) << ','
			<< (p_cameras ? p_cameras->GetActiveName() : "none") << ',' << (p_active && p_scene ? 1 : 0) << ','
			<< (p_dx && p_dx->IsDrawingEditorPass() ? 1 : 0);
		const auto write_matrix = [&output](const DirectX::XMMATRIX& Matrix) {
			DirectX::XMFLOAT4X4 values{};
			DirectX::XMStoreFloat4x4(&values, Matrix);
			for (int row = 0; row < 4; ++row) {
				for (int column = 0; column < 4; ++column) { output << ',' << values.m[row][column]; }
			}
		};
		write_matrix(p_active ? p_active->GetViewMatrix() : DirectX::XMMatrixIdentity());
		write_matrix(p_active ? p_active->GetProjMatrix() : DirectX::XMMatrixIdentity());
		write_matrix(p_scene ? p_scene->view : DirectX::XMMatrixIdentity());
		write_matrix(p_scene ? p_scene->proj : DirectX::XMMatrixIdentity());
		output << '\n';
		output.flush();
		if (!output) { throw std::runtime_error("Finisher camera row write failed"); }
		CloseOutput(output);
	}

	std::ostream& AppendLogStream(BufferedProbeLogs::eTarget Target, std::ofstream& Legacy)
	{
		if (m_BufferedLogs) { return m_BufferedLogs->Stream(Target); }
		Legacy.exceptions(std::ios::failbit | std::ios::badbit);
		Legacy.open(m_Directory / BufferedProbeLogs::FileName(Target), std::ios::app);
		return Legacy;
	}
	bool IsPriorityProbe() const noexcept
	{
		return m_ComboProbe == eComboProbe::PriorityIdleDodge || m_ComboProbe == eComboProbe::PriorityIdleParry ||
			m_ComboProbe == eComboProbe::PriorityRunDodge || m_ComboProbe == eComboProbe::PriorityRunParry;
	}
	// chainの速度1/1.6を判定する.
	bool IsChainSpeedProbe() const noexcept
	{
		return m_ComboProbe == eComboProbe::Chain && (m_ComboSpeed == 1.0f || m_ComboSpeed == 1.6f);
	}
	// 接触比較はchainの速度1/1.6、固定30Hzのhit/hitstop/controlに限る.
	bool IsComboContactProbe() const noexcept
	{
		return IsChainSpeedProbe() && m_ProbeHz == 30u && m_RushSpeed == 0.0f &&
			(m_RushContact == eRushContact::Hit || m_RushContact == eRushContact::HitStop ||
				m_RushContact == eRushContact::Control);
	}
	bool IsRecoveryEarly() const noexcept
	{
		return m_RecoveryCase == eRecoveryCase::RunEarly || m_RecoveryCase == eRecoveryCase::AttackEarly ||
			m_RecoveryCase == eRecoveryCase::ParryEarly || m_RecoveryCase == eRecoveryCase::DodgeEarly;
	}
	unsigned int RecoveryPulseFrame() const noexcept { return IsRecoveryEarly() ? 88u : 93u; }
	const char* RecoveryCaseName() const noexcept
	{
		switch (m_RecoveryCase) {
		case eRecoveryCase::RunEarly: return "run_early";
		case eRecoveryCase::RunAfter: return "run_after";
		case eRecoveryCase::AttackEarly: return "attack_early";
		case eRecoveryCase::AttackAfter: return "attack_after";
		case eRecoveryCase::ParryEarly: return "parry_early";
		case eRecoveryCase::ParryAfter: return "parry_after";
		case eRecoveryCase::DodgeEarly: return "dodge_early";
		case eRecoveryCase::DodgeAfter: return "dodge_after";
		default: return "none";
		}
	}
	const char* CameraFramingName() const noexcept
	{
		switch (m_CameraFraming) {
		case eCameraFraming::Oblique45: return "oblique45";
		case eCameraFraming::Oblique60: return "oblique60";
		case eCameraFraming::LockOn: return "lockon";
		default: return "default";
		}
	}
	const char* CameraFramingToken() const noexcept
	{
		switch (m_CameraFraming) {
		case eCameraFraming::Oblique45: return "45";
		case eCameraFraming::Oblique60: return "60";
		case eCameraFraming::LockOn: return "lockon";
		default: return "0";
		}
	}
	unsigned int ScaledProbeFrame(unsigned int base_frame) const noexcept
	{
		return (base_frame * m_ProbeHz + 29u) / 30u;
	}
	unsigned int ComboTempoFrame(unsigned int base_frame) const noexcept
	{
		if (m_ComboElapsedClock) {
			const unsigned int early_frame = std::max(3u, m_ComboAcceptanceFrame > 2u ? m_ComboAcceptanceFrame - 2u : 0u);
			switch (base_frame) {
			case 24u: return early_frame;
			case 19u: return std::max(3u, m_ComboAcceptanceFrame > 5u ? m_ComboAcceptanceFrame - 5u : 0u);
			case 28u: return m_ComboAcceptanceFrame + 1u;
			case 26u: return early_frame + 1u;
			default: return base_frame;
			}
		}
		// 24/1.6が丸め誤差で14フレームになるのを避ける.
		return m_ComboSpeed == 1.6f ? base_frame * 5u / 8u : base_frame;
	}
	unsigned int ComboEndFrame() const noexcept
	{
		// chainは6秒ぶん回す.
		if (m_ComboProbe == eComboProbe::Chain) { return 6u * m_ProbeHz; }
		if (m_DodgeDirectionSet && m_ComboProbe == eComboProbe::Defense) {
			return m_DodgeExitProbe ? ((m_ProbeHz == 60u) ? 240u : 160u) : (4u * m_ProbeHz);
		}
		return 120u;
	}
	DirectX::XMFLOAT2 DodgeDirectionMove() const noexcept
	{
		switch (m_DodgeDirection) {
		case eDodgeDirection::Left: return { -1.0f, 0.0f };
		case eDodgeDirection::Back: return { 0.0f, -1.0f };
		case eDodgeDirection::Forward: return { 0.0f, 1.0f };
		case eDodgeDirection::None: return { 0.0f, 0.0f };
		default: return { 1.0f, 0.0f };
		}
	}
	BossState::eID BossAttackState() const noexcept
	{
		switch (m_BossAttackProbe) {
		case eBossAttackProbe::Attack2: return BossState::eID::Attack2;
		case eBossAttackProbe::Beam: return BossState::eID::BeamAttack;
		case eBossAttackProbe::Jump: return BossState::eID::JumpAttack;
		case eBossAttackProbe::Spin: return BossState::eID::SpinAttack;
		default: return BossState::eID::Attack;
		}
	}
	float BossAttackWindup() const noexcept
	{
		const CombatTuningData& tuning = CombatTuning::Get();
		switch (m_BossAttackProbe) {
		case eBossAttackProbe::Attack2: return tuning.Boss2Windup;
		case eBossAttackProbe::Beam: return tuning.BeamWindup;
		case eBossAttackProbe::Jump: return tuning.JumpCrouch + (std::min)(tuning.JumpAirTime, LegacyBossStomp::RiseSeconds + LegacyBossStomp::FallSeconds);
		case eBossAttackProbe::Spin: return tuning.SpinWindup;
		default: return tuning.Boss1Windup;
		}
	}
	void ApplyNeutralStart(Player* p_player)
	{
		if (m_Frame != 0) { throw std::runtime_error("Neutral start requires scene frame0"); }
		Boss* p_boss = ServiceLocator::Get<Boss>();
		if (!p_player || !p_boss) { throw std::runtime_error("Neutral start requires Player and Boss"); }
		const float player_height = p_player->GetLocalHeight();
		const float boss_height = p_boss->GetLocalHeight();
		if (!(player_height > 0.0f) || !std::isfinite(player_height) ||
			!(boss_height > 0.0f) || !std::isfinite(boss_height)) {
			throw std::runtime_error("Neutral start requires finite positive actor heights");
		}
		const DirectX::XMFLOAT3 player_position = p_player->GetPosition();
		const DirectX::XMFLOAT3 boss_position = p_boss->GetPosition();
		const float dx = boss_position.x - player_position.x;
		const float dz = boss_position.z - player_position.z;
		const float separation = std::sqrt(dx * dx + dz * dz);
		const auto lose_range = p_boss->GetLoseRange();
		if (!(separation > lose_range)) { throw std::runtime_error("Neutral start requires separation beyond boss lose range"); }
		// 待機時間の積み上がりでPlayerのクリップ位相が試行間でずれるため、開始時だけ先頭へ戻す.
		if (p_player->GetCurrentStateID() != PlayerState::eID::Idle) { throw std::runtime_error("Neutral start requires Player Idle"); }
		const float player_clip_before = p_player->GetCurrentAnimationSeconds();
		if (!std::isfinite(player_clip_before) || player_clip_before < 0.0f) { throw std::runtime_error("Neutral start requires finite Player clip time"); }
		if (!p_player->ResetDebugAnimationStart("dual_sword_ue_idle_fk_v1")) { throw std::runtime_error("Neutral start Player phase reset failed"); }
		const float player_clip_after = p_player->GetCurrentAnimationSeconds();
		if (player_clip_after != 0.0f) { throw std::runtime_error("Neutral start Player phase reset did not reach zero"); }
		// 開始状態を揃えるため、ここで一度だけIdleへ戻す.
		const BossState::eID before_state = p_boss->GetCurrentStateID();
		p_boss->ChangeState(BossState::eID::Idle);
		const BossState::eID after_state = p_boss->GetCurrentStateID();
		const bool after_attack = p_boss->IsAttackColliderActive();
		if (after_state != BossState::eID::Idle) { throw std::runtime_error("Neutral start reset did not reach Idle"); }
		if (after_attack) { throw std::runtime_error("Neutral start Idle has an active attack collider"); }
		std::ofstream marker = OpenOutput(m_Directory / "neutral_start.json");
		marker << std::setprecision(9) << "{\n  \"scene_frame\": " << m_Frame
			<< ",\n  \"reset_count\": 1"
			<< ",\n  \"protocol_version\": 2"
			<< ",\n  \"player_phase_reset_count\": 1"
			<< ",\n  \"player_clip_before\": " << player_clip_before
			<< ",\n  \"player_clip_after\": 0"
			<< ",\n  \"before_state\": " << static_cast<int>(before_state)
			<< ",\n  \"after_state\": " << static_cast<int>(after_state)
			<< ",\n  \"after_attack\": false"
			<< ",\n  \"player_height\": " << player_height
			<< ",\n  \"boss_height\": " << boss_height << "\n}\n";
		marker.flush();
		if (!marker) { throw std::runtime_error("Neutral start marker write failed"); }
		CloseOutput(marker);
	}
	void RecordAfterimages()
	{
		const Player* p_player = ServiceLocator::Get<Player>();
		if (!p_player) { throw std::runtime_error("Afterimage probe requires Player"); }
		std::ofstream output = OpenOutput(m_Directory / "afterimages.csv", std::ios::app);
		output << std::setprecision(9);
		bool has_live = false;
		for (size_t slot = 0; slot < 4; ++slot) {
			unsigned int serial = 0;
			DirectX::XMFLOAT3 position{};
			float alpha = 0.0f;
			std::uint64_t cpu_hash = 0;
			std::uint64_t upload_hash = 0;
			if (!p_player->TryGetAfterimageDebugSample(slot, serial, position, alpha, cpu_hash, upload_hash)) { continue; }
			output << m_Frame << ',' << slot << ',' << serial << ','
				<< position.x << ',' << position.y << ',' << position.z << ',' << alpha << ','
				<< cpu_hash << ',' << upload_hash << '\n';
			has_live = true;
		}
		if (!has_live) { output << m_Frame << ",-1,0,0,0,0,0,0,0\n"; }
		output.flush();
		if (!output) { throw std::runtime_error("Afterimage probe write failed"); }
		CloseOutput(output);
	}
	void RecordMovingSlash()
	{
		const ParticleSystem* p_particles = ServiceLocator::Get<ParticleSystem>();
		if (!p_particles) { throw std::runtime_error("Moving slash probe requires ParticleSystem"); }
		std::ofstream output = OpenOutput(m_Directory / "moving_slash.csv", std::ios::app);
		output << std::setprecision(9);
		bool has_live = false;
		for (size_t slot = 0; slot < 16; ++slot) {
			DirectX::XMFLOAT3 center{};
			float remaining = 0.0f;
			if (!p_particles->TryGetMovingSlashDebugSample(slot, center, remaining)) { continue; }
			output << m_Frame << ',' << slot << ',' << center.x << ',' << center.y << ',' << center.z << ',' << remaining << '\n';
			has_live = true;
		}
		if (!has_live) { output << m_Frame << ",-1,0,0,0,0\n"; }
		output.flush();
		if (!output) { throw std::runtime_error("Moving slash probe write failed"); }
		CloseOutput(output);
	}
	void Capture()
	{
		DirectX12* p_dx = ServiceLocator::Get<DirectX12>();
		if (!p_dx || !p_dx->GetDevice()) { throw std::runtime_error("DirectX device missing"); }
		// 別キューの読み出しは描画完了後に行う.
		p_dx->WaitForGPU();
		D3D12_COMMAND_QUEUE_DESC desc{};
		desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
		MyComPtr<ID3D12CommandQueue> queue;
		if (FAILED(p_dx->GetDevice()->CreateCommandQueue(&desc, IID_PPV_ARGS(queue.ReleaseAndGetAddressOf())))) {
			throw std::runtime_error("Capture queue creation failed");
		}
		DirectX::ScratchImage image;
		if (FAILED(DirectX::CaptureTexture(queue.Get(), p_dx->GetBackBuffer(p_dx->GetFrameIndex()), false,
			image, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_PRESENT))) {
			throw std::runtime_error("Backbuffer capture failed");
		}
		std::ostringstream filename;
		filename << std::setfill('0') << std::setw(4) << m_Frame << ".png";
		const std::filesystem::path output = m_Directory / filename.str();
		if (std::filesystem::exists(output)) { throw std::runtime_error("Capture output already exists"); }
		if (FAILED(DirectX::SaveToWICFile(*image.GetImages(), DirectX::WIC_FLAGS_NONE,
			DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG), output.c_str()))) {
			throw std::runtime_error("PNG save failed");
		}
	}
	void WriteGpuDiagnostics()
	{
		DirectX12* p_dx = ServiceLocator::Get<DirectX12>();
		if (!p_dx || !p_dx->GetDevice()) { throw std::runtime_error("No device for GPU diagnostics"); }
		p_dx->WaitForGPU();
		MyComPtr<ID3D12InfoQueue> info;
		if (FAILED(p_dx->GetDevice()->QueryInterface(IID_PPV_ARGS(info.ReleaseAndGetAddressOf())))) {
			throw std::runtime_error("No D3D12 InfoQueue");
		}
		const UINT64 count = info->GetNumStoredMessagesAllowedByRetrievalFilter();
		const UINT64 discarded = info->GetNumMessagesDiscardedByMessageCountLimit();
		const UINT64 limit = info->GetMessageCountLimit();
		if (count > 10000) { throw std::runtime_error("GPU diagnostic message limit exceeded"); }
		std::ofstream output = OpenOutput(m_Directory / "gpu_diagnostics.csv");
		output << "severity,id,message\n";
		UINT64 errors = 0;
		UINT64 warnings = 0;
		for (UINT64 index = 0; index < count; ++index) {
			SIZE_T size = 0;
			if (FAILED(info->GetMessage(index, nullptr, &size))) { throw std::runtime_error("GPU message size query failed"); }
			std::vector<unsigned char> buffer(size);
			D3D12_MESSAGE* p_message = reinterpret_cast<D3D12_MESSAGE*>(buffer.data());
			if (FAILED(info->GetMessage(index, p_message, &size))) { throw std::runtime_error("GPU message query failed"); }
			if (p_message->Severity == D3D12_MESSAGE_SEVERITY_ERROR || p_message->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION) { ++errors; }
			if (p_message->Severity == D3D12_MESSAGE_SEVERITY_WARNING) { ++warnings; }
			output << static_cast<int>(p_message->Severity) << ',' << static_cast<int>(p_message->ID) << ",\"";
			for (const char* p_char = p_message->pDescription; p_char && *p_char; ++p_char) {
				if (*p_char == '\"') { output << "\"\""; }
				else if (*p_char == '\r' || *p_char == '\n') { output << ' '; }
				else { output << *p_char; }
			}
			output << "\"\n";
		}
		output.flush();
		if (!output) { throw std::runtime_error("GPU diagnostic write failed"); }
		std::ofstream summary = OpenOutput(m_Directory / "gpu_diagnostics_summary.csv");
		summary << "messages,errors,warnings,discarded,limit\n" << count << ',' << errors << ',' << warnings << ',' << discarded << ',' << limit << '\n';
		summary.flush();
		if (!summary) { throw std::runtime_error("GPU summary write failed"); }
		CloseOutput(summary);
		CloseOutput(output);
	}
	void CompleteFrame()
	{
		m_Rendered = false;
		++m_Frame;
		const bool turn_done = m_TurnCase != eTurnCase::None && m_TurnStarted && (m_TurnElapsed - m_TurnStartTime) >= 0.7;
		const unsigned int stop_end = (m_ProbeHz == 30u) ? 120u : (m_StopFrame + static_cast<unsigned int>(std::ceil(1.5 * static_cast<double>(m_ProbeHz))));
		const unsigned int combo_probe_end = ComboEndFrame();
		// 検証内容に応じて終了フレームを決める.
		unsigned int legacy_end = 300u;
		if (m_StopCase != eStopCase::None) { legacy_end = stop_end; }
		else if (IsPriorityProbe()) { legacy_end = 32u; }
		else if (m_ComboProbe != eComboProbe::None || m_FootInspection || m_RushSpeed != 0.0f) { legacy_end = combo_probe_end; }
		else if (m_CombatDodge || m_ParryInspection) { legacy_end = 180u; }
		else if (m_DodgeInspection) { legacy_end = 90u; }
		const bool legacy_done = m_TurnCase == eTurnCase::None && m_Frame == legacy_end;

		bool done = turn_done || legacy_done;
		if (m_BossAttackProbe != eBossAttackProbe::None) { done = m_Frame == 270u; }
		else if (m_CombatEntry != eCombatEntry::None) { done = m_Frame == 120u; }
		else if (m_IsComputeLongRun) { done = m_Frame == 600u; }
		if (done) {
			if (m_IsComputeLongRun || m_CombatDodge) { WriteGpuDiagnostics(); }
			m_Finished = true;
			m_CompletionPending = true;
		}
	}
	MainScene m_Main;
	bool m_EditorViewOverride;
	bool m_PreviousEditorView;
	std::filesystem::path m_Directory;
	std::unique_ptr<CpuTraceRecorder> m_CpuTrace;
	std::unique_ptr<BufferedProbeLogs> m_BufferedLogs;
	unsigned int m_Frame;
	unsigned int m_TotalFrames;
	bool m_Ready;
	bool m_IsComputeLongRun;
	bool m_Rendered;
	bool m_Finished;
	bool m_CompletionPending;
	bool m_CaptureFrames;
	bool m_PresentStatistics;
	bool m_IsGameplayCamera;
	bool m_IsMovementLockOn;
	std::string m_LockOnFramingCompare;
	bool m_CameraFramingRequested;
	int m_CollisionShapes; // -1=既定(形状表示は変えない).
	bool m_CameraShakeProbe;
	bool m_ShakeTriggered;
	bool m_ShakeRequested;
	bool m_IsolateDamage;
	bool m_MovementProbe;
	bool m_NeutralStart;
	bool m_DodgeInspection;
	bool m_CombatDodge;
	bool m_ParryInspection;
	bool m_HitInspection;
	bool m_DodgeContact;
	bool m_ContactControl;
	bool m_ContactParry;
	bool m_ParryCounterAttack;
	bool m_ParryCounterReacted;
	bool m_ParryCounterAttackSent;
	bool m_ContactInputSent;
	bool m_FixedContactSeed;
	bool m_ContactSeedApplied;
	bool m_FootInspection;
	bool m_FootMetrics;
	bool m_SpecialInspection;
	bool m_SpecialContact;
	bool m_FinisherPause;
	bool m_StepJitter;
	bool m_UseRealTime;
	bool m_PriorityCompetingAttack;
	enum class eCombatEntry { None, Idle, Run };
	eCombatEntry m_CombatEntry;
	enum class eCombatEntryInterrupt { None, Dodge, Parry };
	eCombatEntryInterrupt m_CombatEntryInterrupt;
	unsigned int m_CombatEntryFrame;
	enum class eComboProbe { None, Early, Expired, Direct, Defense, PriorityIdleDodge, PriorityIdleParry, PriorityRunDodge, PriorityRunParry, Chain };
	eComboProbe m_ComboProbe;
	enum class eRecoveryCase { None, RunEarly, RunAfter, AttackEarly, AttackAfter, ParryEarly, ParryAfter, DodgeEarly, DodgeAfter };
	eRecoveryCase m_RecoveryCase;
	enum class eDodgeDirection { Right, Left, Back, Forward, None };
	eDodgeDirection m_DodgeDirection;
	bool m_DodgeDirectionSet;
	enum class eDodgeExitAction { Control, Parry, Dodge, Attack, Priority };
	eDodgeExitAction m_DodgeExitAction;
	bool m_DodgeExitProbe;
	unsigned int m_DodgeExitFrame;
	unsigned int m_DodgeExitHold;
	enum class eStopCase { None, Left8, Right8, None8, Left4, Left12, Restart, Attack, Dodge, Parry };
	eStopCase m_StopCase;
	enum class eTurnCase { None, Speed4, Speed12, Rate60, Rate144, Jitter, Stop, Attack, Dodge };
	eTurnCase m_TurnCase;
	enum class eRushContact { None, Hit, Body, HitStop, Control };
	eRushContact m_RushContact;
	enum class eBossAttackProbe { None, Attack, Attack2, Beam, Jump, Spin };
	eBossAttackProbe m_BossAttackProbe;
	enum class eCameraFraming { Legacy, Oblique45, Oblique60, LockOn };
	eCameraFraming m_CameraFraming;
	double m_TurnElapsed;
	double m_TurnStartTime;
	bool m_TurnStarted;
	bool m_TurnInterruptSent;
	unsigned int m_StopFrame;
	unsigned int m_ProbeHz;
	unsigned int m_TurnDelay;
	unsigned int m_StopStartFrame;
	unsigned int m_StopInterruptOffset;
	float m_StopSpeed;
	float m_RushSpeed;
	float m_ComboSpeed;
	float m_ComboStartTime;
	float m_ComboActionRate;
	unsigned int m_ComboAcceptanceFrame;
	bool m_ComboElapsedClock;
	bool m_ComboExpiredRepresentable;
	DirectX::XMFLOAT2 m_Move;
	VirtualPad::eGameAction m_Held;
	VirtualPad::eGameAction m_ExtraHeld;
};
#endif
