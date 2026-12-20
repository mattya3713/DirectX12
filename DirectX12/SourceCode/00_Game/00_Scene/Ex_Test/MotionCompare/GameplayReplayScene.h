#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#include <DirectXMath.h>
#include <DirectXTex.h>
#include <psapi.h>
#if _DEBUG
#include <d3d12sdklayers.h>
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/20_Combat/Combat.h"
#include "99_Utility/Debug/Imgui/EditorSceneView.h"
#include "99_Utility/Debug/Imgui/GameView.h"
#include "10_Ggraphic/20_Render/Debug/DebugColliderRenderer.h"
#include "99_Utility/Math/Random/Random.h"
#include "json/json.hpp"
#endif
#include "99_Utility/Debug/Imgui/ImGuiManager.h"
#include "00_Game/00_Scene/10_Main/MainScene.h"
#include "00_Game/00_Scene/00_Title/TitleScene.h"
#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/50_Input/VirtualPad.h"
#include "00_Game/40_Collision/CollisionDetector.h"
#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/30_Dodge/DodgeRootMotion.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Boss.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Projectile/LegacySnowball.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/Projectile/LegacySnowballMotion.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/20_Boss/State/LegacyBossStomp.h"
#include "00_Game/30_Camera/40_Third/ThirdPersonCamera.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"
#include "00_Game/60_Combat/CombatTuning.h"
#include "10_Ggraphic/10_Device/DirectX/DirectX12.h"
#include "10_Ggraphic/20_Render/Particle/ParticleSystem.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/Sound/SoundManager.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/10/18.
* @brief     : 実ゲーム経路の入力再生・記録用シーン.
**********************************************************************************/

class GameplayReplayScene final : public SceneBase
{
public:
#if _DEBUG
	/**********************************************************
	* @brief     : タイトル検証用のフレーム画像を保存する.
	* @param[in] : Directory 出力先ディレクトリ.
	* @param[in] : Frame     フレーム番号.
	* @param[in] : Elapsed   経過時間(秒).
	**********************************************************/
	static void CaptureTitleProbe(const std::filesystem::path& Directory, unsigned int Frame, double Elapsed)
	{
		CaptureAt(Directory, Frame, Elapsed);
	}
#endif
	/**********************************************************
	* @brief     : 入力再生と記録に使うシーンを初期化する.
	* @param[in] : Directory     記録の出力先.
	* @param[in] : CaptureFrames 画像を保存するか.
	**********************************************************/
	explicit GameplayReplayScene(const std::filesystem::path& Directory, bool CaptureFrames);

	GameplayReplayScene(const GameplayReplayScene&)            = delete;
	GameplayReplayScene& operator=(const GameplayReplayScene&) = delete;
	GameplayReplayScene(GameplayReplayScene&&)                 = delete;
	GameplayReplayScene& operator=(GameplayReplayScene&&)      = delete;

	~GameplayReplayScene() override
	{
		// GPUがまだ参照中のリソースを破棄する前に完了を待つ.
		if (DirectX12* p_dx = ServiceLocator::Get<DirectX12>()) { p_dx->WaitForGPU(); }
		if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) { p_pad->ClearReplayInput(); }
#if _DEBUG
		if (m_FixedQaMode) { GameTime::SetDebugFixedDeltaTime(0.0f); }
		if (m_HasEditorSceneViewSnapshot) { EditorSceneView::OpenRef() = m_WasEditorSceneViewOpen; }
#endif
		if (m_OutcomeContinueSent && !m_Finished) {
			try {
				std::ofstream output(m_Directory / "outcome_retry_handoff.txt");
				output << "frames=" << m_Frame << "\ncontinue_sent=1\nsaw_rewind=" << (m_SawOutcomeRewind ? 1 : 0)
					<< "\nno_history=" << (m_OutcomeNoHistory ? 1 : 0) << '\n';
			}
			catch (...) {}
			if (m_OutcomeVerifyReload) {
				try {
					RetryObserver& observer = RetryObservation();
					observer.Directory = m_Directory;
					observer.NoHistory = m_OutcomeNoHistory;
					observer.BothDefeat = m_Outcome == eReplayOutcome::BothDefeat;
					observer.NaturalDefeat = m_OutcomeNaturalDefeat;
					observer.Pending = true;
				}
				catch (...) {
					try {
						RetryObservation().Finished = true;
						std::ofstream(m_Directory / "result.txt") << "failed: retry observer handoff\n";
					}
					catch (...) {}
					PostQuitMessage(1);
				}
			}
		}
		if (m_VictoryReturnSent && !m_Finished) {
			try {
				std::ofstream output(m_Directory / "victory_return_handoff.txt");
				output << "frames=" << m_Frame << "\nvictory_return_sent=1\nfixture=" << FinisherName(m_Finisher) << '\n';
				if (m_VictoryTitleEnd) { output << "title_end=1\n"; }
				RetryObserver& observer = RetryObservation();
				observer = RetryObserver{};
				observer.Directory = m_Directory;
				observer.VictoryReturn = true;
				observer.VictoryNaturalHit = m_Finisher == eFinisher::NaturalHit;
				observer.VictoryTitleEnd = m_VictoryTitleEnd;
				observer.RepeatDefeat = m_VictoryRepeatDefeat;
				if (observer.RepeatDefeat) { observer.RootDirectory = m_Directory; }
				observer.AwaitTitle = true;
			}
			catch (...) {
				try {
					RetryObservation().Finished = true;
					std::ofstream(m_Directory / "result.txt") << "failed: victory return handoff\n";
				}
				catch (...) {}
				if (!m_VictoryTitleEnd) { PostQuitMessage(1); }
			}
		}
	}

	/**********************************************************
	* @brief     : リトライ遷移のUpdate前観測を行う.
	* @param[in] : pScene      現在のシーン.
	* @param[in] : SceneLoaded シーン読み込み完了済みならtrue.
	* @return    : 通常更新を続行するならtrue.
	**********************************************************/
	static bool ObserveRetryBeforeUpdate(SceneBase* pScene, bool SceneLoaded)
	{
		RetryObserver& observer = RetryObservation();
		if (!observer.Pending && !observer.Active && !observer.Finished && !observer.AwaitTitle && !observer.TitleActive) { return true; }
		if (observer.Finished) { return false; }
		try {
			if ((observer.AwaitTitle || observer.TitleActive) && ObserveTitleBeforeUpdate(pScene, SceneLoaded)) { return true; }
			if (observer.RepeatCombat && ObserveRepeatDefeatBeforeUpdate(pScene, SceneLoaded)) { return true; }
			if (observer.Pending) {
				if (!SceneLoaded || !dynamic_cast<MainScene*>(pScene)) {
					throw std::runtime_error("Retry observer requires a newly created root MainScene");
				}
				observer.Pending = false;
				observer.Active = true;
				observer.Start = std::chrono::steady_clock::now();
				VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
				if (!p_pad) { throw std::runtime_error("Retry observer requires VirtualPad"); }
				p_pad->SetReplayInput(VirtualPad::eGameAction::None, {});
				std::filesystem::create_directory(observer.Directory / "post_retry");
				WriteText(observer.Directory / "post_retry" / "states.csv", RetryCsvHeader());
				WriteText(observer.Directory / "post_retry" / "captures.csv", "frame,elapsed,filename\n");
				std::ofstream created = OpenOutput(observer.Directory / "post_retry" / "scene_created.csv");
				created << RetryCsvHeader();
				WriteRetrySnapshot(created, ReadRetrySnapshot(observer));
				created.close();
			}
			else if (SceneLoaded || !dynamic_cast<MainScene*>(pScene)) {
				throw std::runtime_error("Retry observer saw an unexpected scene change");
			}
			if (observer.Rendered) {
				const RetrySnapshot& snapshot = observer.Snapshot;
				std::ofstream states = OpenOutput(observer.Directory / "post_retry" / "states.csv", std::ios::app);
				WriteRetrySnapshot(states, snapshot);
				states.close();
				if (snapshot.Ready || observer.ReadyFrames > 0) {
					CaptureAt(observer.Directory / "post_retry", snapshot.Frame, snapshot.Elapsed);
					++observer.ReadyFrames;
				}
				observer.Rendered = false;
				++observer.Frames;
				if (std::chrono::steady_clock::now() - observer.Start >= std::chrono::seconds(20)) {
					throw std::runtime_error("Retry observer wall timeout");
				}
				if (observer.ReadyFrames >= 19 && snapshot.PlayerState == static_cast<int>(PlayerState::eID::Idle)) {
					if (observer.RepeatDefeat && !observer.RepeatSecondPost) {
						if (!FinishRetryObservation(true, "post-retry observed", false)) { throw std::runtime_error("First post-retry result save failed"); }
						BeginRepeatDefeat();
						return ObserveRepeatDefeatBeforeUpdate(pScene, false);
					}
					FinishRetryObservation(true, "post-retry observed");
					return false;
				}
			}
			if (observer.ReadyFrames >= 60 || std::chrono::steady_clock::now() - observer.Start >= std::chrono::seconds(20)) {
				throw std::runtime_error("Retry observer readiness or Idle timeout");
			}
			observer.Move = observer.ReadyFrames > 0 && observer.ReadyFrames <= 12 ?
				DirectX::XMFLOAT2{ 0.0f, -1.0f } : DirectX::XMFLOAT2{};
			VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
			if (!p_pad) { throw std::runtime_error("Retry observer lost VirtualPad"); }
			p_pad->SetReplayInput(VirtualPad::eGameAction::None, observer.Move);
			return true;
		}
		catch (const std::exception& error) {
			if (observer.VictoryTitleEnd) { FailTitleEndObservation(error.what()); }
			else { FinishRetryObservation(false, error.what()); }
		}
		catch (...) {
			if (observer.VictoryTitleEnd) { FailTitleEndObservation("retry observer exception"); }
			else { FinishRetryObservation(false, "retry observer exception"); }
		}
		return false;
	}

	static void ObserveRetryAfterDraw(SceneBase* pScene)
	{
		RetryObserver& observer = RetryObservation();
		if ((!observer.Active && !observer.TitleActive) || observer.Finished) { return; }
		try {
			if (observer.TitleActive) {
				TitleScene* p_title = dynamic_cast<TitleScene*>(pScene);
				if (!p_title) { throw std::runtime_error("Victory return draw is not root TitleScene"); }
				++observer.TitleDrawFrames;
				if (observer.TitleFrames < 13) {
					VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
					if (!p_pad) { throw std::runtime_error("Title draw requires VirtualPad"); }
					observer.TitleSample.Selected = p_title->GetSelected();
					observer.TitleSample.TransitionPending = p_title->IsTransitionPending();
					observer.TitleSample.Held = p_pad->IsActionPress(VirtualPad::eGameAction::Cancel) ? VirtualPad::eGameAction::Cancel : VirtualPad::eGameAction::None;
					observer.TitleSample.AxisY = p_pad->GetAxisInput(VirtualPad::eGameAxisAction::Move).y;
					observer.TitleSample.HasPlayer = ServiceLocator::Get<Player>() != nullptr;
					observer.TitleSample.HasBoss = ServiceLocator::Get<Boss>() != nullptr;
					observer.TitleRendered = true;
					if (observer.VictoryTitleEnd && observer.TitleFrames == 12) { FinishTitleEndObservation(); }
				}
				return;
			}
			if (!dynamic_cast<MainScene*>(pScene)) { throw std::runtime_error("Retry draw is not root MainScene"); }
			observer.Snapshot = ReadRetrySnapshot(observer);
			if (observer.RepeatCombat) {
				observer.RepeatRenderedRewind = observer.RepeatContinueSent && (observer.Snapshot.Rewind || observer.RepeatPreviousAfterActive);
				observer.RepeatPreviousAfterActive = observer.Snapshot.Rewind;
			}
			observer.Rendered = true;
		}
		catch (const std::exception& error) {
			if (observer.VictoryTitleEnd) { FailTitleEndObservation(error.what()); }
			else { FinishRetryObservation(false, error.what()); }
		}
		catch (...) {
			if (observer.VictoryTitleEnd) { FailTitleEndObservation("retry draw observer exception"); }
			else { FinishRetryObservation(false, "retry draw observer exception"); }
		}
	}

	void Initialize() override
	{
#if _DEBUG
		char value[32]{};
		const DWORD length = GetEnvironmentVariableA("SENZAN_QA_FIXED_STEP_HZ", value, sizeof(value));
		if (length >= sizeof(value)) { throw std::runtime_error("Fixed QA step rate is too long"); }
		if (length > 0) {
			char* p_end = nullptr;
			const unsigned long rate = std::strtoul(value, &p_end, 10);
			if (!p_end || p_end == value || *p_end != '\0' || rate < 1 || rate > 240) {
				throw std::runtime_error("Fixed QA step rate must be 1..240");
			}
			char run_id[80]{};
			const DWORD run_length = GetEnvironmentVariableA("SENZAN_QA_RUN_ID", run_id, sizeof(run_id));
			if (run_length == 0 || run_length >= sizeof(run_id)) { throw std::runtime_error("Fixed QA run id is required"); }
			m_FixedQaMode = true;
			m_FixedQaHz = static_cast<unsigned int>(rate);
			m_FixedQaRunId = run_id;
			GameTime::SetDebugFixedDeltaTime(1.0f / static_cast<float>(m_FixedQaHz), true);
			MyRand::detail::Engine().seed(0u);
		}
#endif
		EnableNeutralInput();
		m_Main.Initialize();
	}

	void Create() override
	{
		EnableNeutralInput();
		m_Closeup = ReadCloseup();
		m_Outcome = ReadOutcome();
		m_OutcomeContinue = ReadOutcomeContinue();
		m_OutcomeNoHistory = ReadOutcomeNoHistory();
		m_OutcomeVerifyReload = ReadOutcomeVerifyReload();
		m_OutcomeNaturalDefeat = ReadOutcomeNaturalDefeat();
		m_VictoryReturn = ReadVictoryReturn();
		m_VictoryTitleEnd = ReadVictoryTitleEnd();
		m_VictoryRepeatDefeat = ReadVictoryRepeatDefeat();
		if (m_VictoryTitleEnd && !m_VictoryReturn) { throw std::runtime_error("Victory Title END requires VictoryReturn"); }
		if (m_OutcomeVerifyReload && (!m_OutcomeContinue || !m_CaptureFrames)) {
			throw std::runtime_error("Replay reload verification requires Continue and capture");
		}
		if (m_OutcomeContinue && (!m_CaptureFrames ||
			(m_Outcome != eReplayOutcome::PlayerDefeat && m_Outcome != eReplayOutcome::BothDefeat))) {
			throw std::runtime_error("Replay outcome Continue requires capture and player_defeat or both_defeat");
		}
		if (m_OutcomeNoHistory && !m_OutcomeContinue) {
			throw std::runtime_error("Replay outcome no-history requires Continue");
		}
		m_IdleTail = ReadIdleTail();
		m_ParryAfterIdle = ReadParryAfterIdle();
		m_ParryContact = ReadParryContact();
		m_Finisher = ReadFinisher();
		m_FinisherVfxTwoView = ReadFinisherVfxTwoView();
		if (m_FinisherVfxTwoView && (m_Finisher != eFinisher::ChargedHit || m_CaptureFrames)) {
			throw std::runtime_error("Finisher VFX two-view requires charged_hit and Capture=0");
		}
		m_FinisherClear = ReadFinisherClear();
		m_NaturalDefenseChain = ReadNaturalDefenseChain();
		if (!m_FinisherClear.empty() && (m_Finisher != eFinisher::ChargedHit || m_CaptureFrames || m_FinisherVfxTwoView)) {
			throw std::runtime_error("Finisher clear requires charged_hit, Capture=0 and no two-view mode");
		}
		if (m_VictoryRepeatDefeat && (!m_VictoryReturn || !m_CaptureFrames || m_Finisher != eFinisher::ChargedHit || m_VictoryTitleEnd)) {
			throw std::runtime_error("VictoryRepeatDefeat requires VictoryReturn, Capture=1, charged_hit and no Title END");
		}
		if (m_VictoryReturn && (!m_CaptureFrames || (m_Finisher != eFinisher::ChargedHit && m_Finisher != eFinisher::NaturalHit) ||
			m_Outcome != eReplayOutcome::None || m_OutcomeContinue || m_OutcomeVerifyReload || m_OutcomeNoHistory || m_OutcomeNaturalDefeat)) {
			throw std::runtime_error("Victory return requires Capture=1 and charged_hit or natural_hit without outcome flags");
		}
		m_InitialCamera = ReadInitialCamera();
		m_Crossing = ReadCrossing();
		m_FinisherFloor = ReadFinisherFloor();
		m_FinisherReadyHold = ReadFinisherReadyHold();
		if (m_FinisherFloor && m_Finisher != eFinisher::ChargedHit && m_Finisher != eFinisher::ChargedMiss && m_Finisher != eFinisher::EmptyHit) {
			throw std::runtime_error("Replay finisher floor requires charged_hit, charged_miss or empty_hit");
		}
		if (m_FinisherReadyHold && (m_Finisher != eFinisher::ChargedMiss || !m_CaptureFrames || m_FinisherFloor)) {
			throw std::runtime_error("Replay ready hold requires charged_miss, capture and no finisher floor");
		}
		// 接触なしでも実際に描画したカメラを記録する.
		m_CameraTrace = ReadCameraTrace();
		m_UpdateSplit = ReadUpdateSplit();
		m_CpuSplit = ReadCpuSplit();
		if (m_CpuSplit && !m_UpdateSplit) { throw std::runtime_error("Replay CPU split requires update split"); }
		m_Chain = ReadChain();
		m_ChainContact = ReadChainContact();
		if (m_ChainContact && !m_Chain) { throw std::runtime_error("Chain contact requires chain mode"); }
		m_ContactAttack = eContactAttack::Attack;
		const bool contact_attack_selected = ReadContactAttack(m_ContactAttack);
#if _DEBUG
		if (m_FixedQaMode && (m_Closeup || m_Outcome != eReplayOutcome::None || m_OutcomeContinue ||
			m_Finisher != eFinisher::None || m_Chain || m_IdleTail || m_ParryAfterIdle ||
			m_ParryContact != eParryContact::None || contact_attack_selected || m_Crossing ||
			!m_InitialCamera.empty() || m_UpdateSplit || m_CpuSplit)) {
			throw std::runtime_error("Fixed QA requires an isolated gameplay replay");
		}
#endif
		if (m_OutcomeNaturalDefeat && (!m_CaptureFrames || m_Outcome != eReplayOutcome::PlayerDefeat ||
			!m_OutcomeContinue || !m_OutcomeVerifyReload || m_OutcomeNoHistory || m_Closeup || m_Chain ||
			m_IdleTail || m_ParryAfterIdle || m_ParryContact != eParryContact::None || contact_attack_selected ||
			m_Finisher != eFinisher::None || m_Crossing || !m_InitialCamera.empty() || m_CameraTrace || m_UpdateSplit)) {
			throw std::runtime_error("Natural defeat requires only player_defeat, capture, Continue and VerifyReload");
		}
		if (m_Finisher != eFinisher::None &&
			(m_Closeup || m_Outcome != eReplayOutcome::None || m_Chain || m_IdleTail || m_ParryAfterIdle ||
				m_ParryContact != eParryContact::None || contact_attack_selected)) {
			throw std::runtime_error("Replay finisher requires an otherwise default replay");
		}
		if (m_Finisher != eFinisher::None) { m_CameraTrace = true; }
		if (m_Crossing) {
			if (m_InitialCamera != "LockOn" || m_Finisher != eFinisher::None || m_Closeup || m_Chain || m_IdleTail ||
				m_ParryContact != eParryContact::None || contact_attack_selected || m_Outcome != eReplayOutcome::None) {
				throw std::runtime_error("Crossing requires only an initial LockOn camera");
			}
			m_CameraTrace = true;
		}
		if (m_Chain && (m_Outcome != eReplayOutcome::None || m_IdleTail || m_ParryAfterIdle)) {
			throw std::runtime_error("Replay chain requires an otherwise default replay");
		}
		if (m_Chain && (m_ParryContact != eParryContact::None || contact_attack_selected)) {
			throw std::runtime_error("Replay chain is incompatible with contact mode");
		}
		if (m_ParryContact != eParryContact::None && (m_Closeup || m_Outcome != eReplayOutcome::None || m_IdleTail || m_ParryAfterIdle)) {
			throw std::runtime_error("Replay contact requires an otherwise default replay");
		}
		if (contact_attack_selected && m_ParryContact == eParryContact::None) {
			throw std::runtime_error("Replay contact attack requires contact mode");
		}
		if (m_ContactAttack == eContactAttack::MoveContinue && m_ParryContact != eParryContact::Control) {
			throw std::runtime_error("MoveContinue probe requires neutral control input");
		}
		if (m_ParryContact == eParryContact::Dodge && (m_ContactAttack != eContactAttack::Attack || !m_CaptureFrames)) {
			throw std::runtime_error("Dodge phase contact requires Attack and Capture=1");
		}
		if (m_Closeup && !m_CaptureFrames) { throw std::runtime_error("Replay closeup requires frame capture"); }
		if (m_Outcome != eReplayOutcome::None && !m_CaptureFrames) { throw std::runtime_error("Replay outcome probe requires frame capture"); }
		if (m_IdleTail && m_Outcome != eReplayOutcome::None) { throw std::runtime_error("Replay idle tail is incompatible with outcome probe"); }
		if (m_ParryAfterIdle && !m_IdleTail) { throw std::runtime_error("Replay parry after idle requires idle tail"); }
		if (m_ParryAfterIdle && m_Outcome != eReplayOutcome::None) { throw std::runtime_error("Replay parry after idle is incompatible with outcome probe"); }
		if (m_UpdateSplit && (m_CaptureFrames || m_Closeup || m_Outcome != eReplayOutcome::None || m_Chain ||
			m_IdleTail || m_ParryAfterIdle || m_ParryContact != eParryContact::None || contact_attack_selected ||
			m_Finisher != eFinisher::None || m_Crossing || !m_InitialCamera.empty())) {
			throw std::runtime_error("Replay update split requires normal replay without capture");
		}
		// 出力先は既存の空ディレクトリに限る(中身は消さない).
		if (m_NaturalDefenseChain && (m_Finisher != eFinisher::NaturalHit || m_VictoryReturn ||
			!m_FinisherClear.empty() || m_FinisherVfxTwoView || m_FinisherFloor || m_FinisherReadyHold ||
			m_Crossing || !m_InitialCamera.empty() || m_UpdateSplit || m_CpuSplit)) {
			throw std::runtime_error("NaturalDefenseChain requires isolated natural_hit");
		}
		if (!std::filesystem::exists(m_Directory)) { throw std::runtime_error("Replay directory does not exist"); }
		if (!std::filesystem::is_directory(m_Directory)) { throw std::runtime_error("Replay path is not a directory"); }
		if (!std::filesystem::is_empty(m_Directory)) { throw std::runtime_error("Replay directory is not empty"); }
		if (ImGui::GetCurrentContext()) {
			ImGui::GetIO().IniFilename = nullptr;
			ImGui::GetIO().ConfigFlags &= ~ImGuiConfigFlags_ViewportsEnable;
		}
		WriteText(m_Directory / "states.csv", "frame,elapsed,simulation_dt,input_x,input_y,held,state,clip_time,playback_speed,x,y,z,yaw,hp,boss_hp\n");
		if (m_ParryContact == eParryContact::Dodge) {
			WriteText(m_Directory / "just_dodge_phase.csv", "frame,elapsed,dt,stage,phase_sim_elapsed,held,input_x,input_y,state,clip_time,clip_duration,speed,ult,hp,boss_hp,damage_active,pre_x,pre_y,pre_z,x,y,z,yaw,target_before_x,target_before_z\n");
		}
		WriteText(m_Directory / "feet_world.csv", "frame,elapsed,side,toe_x,toe_y,toe_z\n");
		if (m_NaturalDefenseChain) {
			WriteText(m_Directory / "natural_defense.csv", "frame,elapsed,stage,dodge_input_ult,jd_sim_elapsed,ult,hp,boss_hp,boss_max_hp,parry_reacting,state,held,boss_attack_active,combo,counter_hit,slash_available,slash_active,slash_x,slash_y,slash_z,slash_remaining\n");
			WriteText(m_Directory / "startup.csv", "tick,phase,wait_elapsed,recording_ready,player_hp,player_state,player_attack_active,player_x,player_z,player_animation_seconds,player_animation_duration_seconds,boss_hp,boss_state,boss_attack_active,boss_x,boss_z,boss_animation_seconds,boss_animation_duration_seconds\n");
		}
		if (m_OutcomeContinue) {
			WriteText(m_Directory / "outcome_continue.csv", "frame,elapsed,held,rendered_rewind,rewind_active\n");
		}
		if (m_ParryContact != eParryContact::None || m_CameraTrace) {
			WriteText(m_Directory / "contact_camera.csv", "frame,elapsed,active,eye_x,eye_y,eye_z,look_x,look_y,look_z,fov_y,aspect,boss_state,parry_reacting,boss_body_x,boss_body_y,boss_body_z,boss_body_radius,player_body_x,player_body_y,player_body_z,player_body_radius\n");
			if (m_ContactAttack == eContactAttack::MoveContinue) {
				WriteText(m_Directory / "boss_movement.csv", "frame,elapsed,simulation_dt,state,clip_time,clip_duration,playback_speed,x,y,z,target_x,target_y,target_z,attack_active\n");
			}
			if (m_ContactAttack == eContactAttack::Beam) {
				WriteText(m_Directory / "boss_laser.csv", "frame,elapsed,dt,boss_state,boss_x,boss_y,boss_z,boss_yaw,clip_time,clip_duration,sword_active,laser_active,laser_x,laser_y,laser_z,laser_radius,laser_height,laser_activation,laser_target_mask,player_hp,player_state,parry_reacting,ult,laser_sweep,sweep_x,sweep_y,sweep_z,sweep_radius,sweep_height\n");
			}
			if (m_ParryContact == eParryContact::Control && (m_ContactAttack == eContactAttack::Attack ||
				m_ContactAttack == eContactAttack::Spin || m_ContactAttack == eContactAttack::Jump)) {
				WriteText(m_Directory / "boss_yaw_pose.csv", "frame,elapsed,dt,state,yaw,x,y,z,target_x,target_z,clip_time,clip_duration,attack_active,laser_active,player_hp\n");
			}
			WriteText(m_Directory / "scene_cb_camera.csv", "frame,draw_frame,slot,valid,eye_x,eye_y,eye_z,view_00,view_01,view_02,view_03,view_10,view_11,view_12,view_13,view_20,view_21,view_22,view_23,view_30,view_31,view_32,view_33,proj_00,proj_01,proj_02,proj_03,proj_10,proj_11,proj_12,proj_13,proj_20,proj_21,proj_22,proj_23,proj_30,proj_31,proj_32,proj_33\n");
			if (m_ContactAttack == eContactAttack::Shout) {
				WriteText(m_Directory / "boss_shout.csv", "frame,elapsed,dt,boss_state,boss_x,boss_y,boss_z,boss_yaw,clip_time,clip_duration,shout_active,radius,height,center_x,center_y,center_z,group,target_mask,amount,activation,player_x,player_y,player_z,player_hp,ult,parry_reacting,parry_active,sword_active,laser_active\n");
			}
			if (m_ContactAttack == eContactAttack::JumpOnly) {
				WriteText(m_Directory / "boss_jump_only.csv", "frame,elapsed,dt,boss_state,boss_x,boss_y,boss_z,boss_yaw,clip_time,clip_duration,visible,warning_x,warning_y,warning_z,warning_radius,active,radius,height,center_x,center_y,center_z,group,target_mask,amount,activation,target_x,target_y,target_z,player_x,player_y,player_z,hp,ult,parry_reacting,parry_active,sword_active,laser_active\n");
			}
			if (m_ContactAttack == eContactAttack::Throwing) {
				WriteText(m_Directory / "boss_throwing.csv", "frame,dt,boss_state,boss_hp,clip_time,clip_duration,slot,phase,x,y,z,spawn_x,spawn_y,spawn_z,target_x,target_y,target_z,clock,opacity,broken,attack_active,activation,amount,radius,height,group,target_mask,player_x,player_y,player_z,hp,ult,parry_reacting,parry_active,return_x,return_y,return_z\n");
			}
		}
		if (m_Finisher != eFinisher::None) {
			WriteText(m_Directory / "finisher.csv", "frame,elapsed,held,state,clip_time,clip_duration,ult,max_ult,boss_hp,playing,completed,builtin,boss_reaction_stage,boss_clip_time,boss_clip_duration,player_attack_active,player_damage_active,boss_attack_active,boss_damage_active,finisher_hit_voices,finisher_final_voices,legacy_finish_triggered,legacy_finish_quads,legacy_particle_quads\n");
#if _DEBUG
			WriteText(m_Directory / "afterimages.csv", "frame,slot,serial,x,y,z,alpha,cpu_pose_hash,upload_pose_hash\n");
#endif
		}
		if (m_CaptureFrames) {
			WriteText(m_Directory / "captures.csv", "frame,elapsed,filename\n");
		}
#if _DEBUG
		if (m_FixedQaMode) {
			WriteText(m_Directory / "fixed_steps.csv", "step,simulation_seconds,game_dt,held,extra_held,move_x,move_y,down_mask,press_mask,up_mask,player_combo,player_ult,player_attack_active,player_damage_active,boss_state,boss_x,boss_y,boss_z,boss_clip_time,boss_attack_active,boss_damage_active,time_scale,time_scale_remaining,finisher_playing,finisher_completed,finisher_builtin,finisher_reaction_stage,capture_wall_ms\n");
			WriteText(m_Directory / "collision_geometry.jsonl", "");
		}
#endif
		if (m_Chain) {
			WriteText(m_Directory / "chain_pose.csv", "frame,state,clip_time,hand_l_x,hand_l_y,hand_l_z,hand_r_x,hand_r_y,hand_r_z,actor_x,actor_y,actor_z,rotation_x,rotation_y,rotation_z,scale_x,scale_y,scale_z\n");
			WriteText(m_Directory / "chain_setup.json",
				"{\n  \"chain\": 1,\n  \"real_dt\": true,\n  \"input\": \"state-driven\",\n  \"native_input\": false,\n  \"timeout_seconds\": 12\n}\n");
		}
		if (m_ChainContact) {
			WriteText(m_Directory / "chain_contact.csv", "frame,elapsed,dt,state,clip_seconds,attack_active,attack_amount,hand0_events,hand1_events,sample_points,min_window_id,max_window_id,combo,ult,hp,boss_hp\n");
		}
		if (m_UpdateSplit) { m_UpdateSamples.reserve(UPDATE_SAMPLE_LIMIT); }
		m_WaitStart = std::chrono::steady_clock::now();
		m_Main.Create();
#if _DEBUG
		m_Main.SetColliderDebugVisible(true);
		if (m_FixedQaMode) {
			m_Main.SetUseGameViewAspect(true);
			GameView::OpenRef() = true;
			char view_mode[8]{};
			const DWORD length = GetEnvironmentVariableA("SENZAN_QA_VIEW_MODE", view_mode, sizeof(view_mode));
			if (length != 0 && (length != 1 || (view_mode[0] != '1' && view_mode[0] != '2' && view_mode[0] != '3' && view_mode[0] != '4'))) {
				throw std::runtime_error("Invalid fixed QA view mode");
			}
			if (length == 1) {
				m_Main.SetColliderDebugVisible(false);
				m_FixedQaSideView = view_mode[0] == '2' || view_mode[0] == '3' || view_mode[0] == '4';
				m_FixedQaReverseView = view_mode[0] == '3';
				m_FixedQaFeetView = view_mode[0] == '4';
			}
		}
		if (m_FinisherVfxTwoView) {
			m_WasEditorSceneViewOpen = EditorSceneView::OpenRef();
			m_HasEditorSceneViewSnapshot = true;
			EditorSceneView::OpenRef() = true;
			WriteText(m_Directory / "finisher_vfx_two_view.txt", "requested_views=2\neditor_scene_view_open=1\ncapture=0\nnative_input=false\n");
		}
#endif
		if (m_OutcomeNaturalDefeat) {
			RetryObserver initial;
			initial.Start = m_WaitStart;
			const RetrySnapshot snapshot = ReadRetrySnapshot(initial);
			m_NaturalPreviousHp = snapshot.PlayerHp;
			std::ofstream output = OpenOutput(m_Directory / "natural_defeat_initial.csv");
			output << RetryCsvHeader();
			WriteRetrySnapshot(output, snapshot);
			output.close();
			WriteText(m_Directory / "natural_defeat_control.txt", "spawn=unchanged\nhp=unchanged\nult=unchanged\nboss_ai=unchanged\nclips=unchanged\ncamera=unchanged\ninput=neutral_until_continue\nnative_input=false\ndefeat_timeout_seconds=40\nhandoff_timeout_seconds=50\n");
			WriteText(m_Directory / "natural_defeat.csv", "frame,elapsed,hp,boss_hp,boss_state,player_attack_active,player_damage_active,boss_attack_active,boss_damage_active,ult,held,rendered_rewind,player_x,player_y,player_z,boss_x,boss_y,boss_z,boss_yaw\n");
		}
	}

	void Update() override
	{
#if _DEBUG
		if (m_FixedQaMode) {
			try { UpdateFixedQa(); }
			catch (const std::exception& error) { m_FixedQaError = error.what(); }
			return;
		}
#endif
		try {
			// readyへ切り替わるtickも前後を残す.
			const bool record_startup = m_NaturalDefenseChain && !m_Ready;
			if (m_UpdateSplit) {
				if (m_UpdateSamples.size() >= UPDATE_SAMPLE_LIMIT) { throw std::runtime_error("Replay update split buffer full"); }
				m_UpdateSamples.emplace_back();
				m_UpdateSamples.back().Start = std::chrono::steady_clock::now();
				m_UpdateSamples.back().ReplayFrame = m_Frame;
			}
			// 保存は描画済みフレームに合わせる.
			if (m_Rendered && m_Ready) {
				bool capture_now = false;
				if (m_CaptureFrames) {
					if (m_OutcomeNaturalDefeat) {
						capture_now = !m_RenderedRewind && (m_NaturalSnapshot.PlayerHp != m_NaturalPreviousHp ||
							(m_Frame % 30u) == 0u || (m_NaturalSnapshot.PlayerHp <= 0.0f && (m_Frame % 3u) == 0u));
					}
					else if (m_Finisher != eFinisher::None) {
						// 短い回避反撃だけは描画ごとに残す.
						const unsigned int interval = ShouldCaptureNaturalDefense() ? 1u : (m_Finisher == eFinisher::NaturalHit && !m_Main.IsFinisherPlaying() && !m_Main.IsFinisherCompleted() ? 15u : 2u);
						if (m_FinisherSetup && (m_FinisherCaptureIndex++ % interval) == 0u) { capture_now = true; }
					}
					else if (m_ParryContact != eParryContact::None) {
						capture_now = ShouldCaptureContact();
					}
					else if (m_Chain) {
						capture_now = true;
					}
					else {
						while (m_CaptureIndex < CAPTURE_MILESTONE_COUNT && CAPTURE_MILESTONES[m_CaptureIndex] <= m_RecordElapsed) {
							capture_now = true;
							++m_CaptureIndex;
						}
					}
				}
				if (m_OutcomeContinue && m_CaptureFrames && m_RenderedRewind && (m_OutcomeRewindCaptureIndex++ % 2u) == 0u) {
					capture_now = true;
				}
				if (capture_now) { Capture(); }
				std::chrono::steady_clock::time_point record_wall_start{};
				CounterSnapshot record_before{};
				auto record_sampler_start = std::chrono::steady_clock::time_point{};
				if (m_CpuSplit) { record_sampler_start = std::chrono::steady_clock::now(); record_before = ReadCounters(); }
				if (m_UpdateSplit) { record_wall_start = std::chrono::steady_clock::now(); }
				Record();
				if (m_UpdateSplit) {
					const auto record_wall_end = std::chrono::steady_clock::now();
					m_UpdateSamples.back().RecordMs = std::chrono::duration<double, std::milli>(record_wall_end - record_wall_start).count();
					if (m_CpuSplit) { StoreCounterDelta(m_UpdateSamples.back(), true, record_before, record_sampler_start, record_wall_start, record_wall_end); }
					// Recordは前の描画フレーム、これからのMain更新は次のフレーム。
					m_UpdateSamples.back().RecordedFrame = static_cast<int>(m_Frame);
				}
				m_Rendered = false;
				++m_Frame;
				if (m_Finisher != eFinisher::None && m_FinisherSetup) {
					CheckFinisherRecord();
					if (m_Finished) { return; }
				}
			}
			if (m_Finished) { return; }

			Player* p_player = ServiceLocator::Get<Player>();
			Boss* p_boss = ServiceLocator::Get<Boss>();
			const std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now();

			if (!m_Ready) {
				if (p_player && p_boss && p_player->GetCurrentAnimationSeconds() > 0.0f &&
					p_boss->GetCurrentAnimationSeconds() > 0.0f) {
					if (m_Finisher == eFinisher::NaturalHit) {
						if (p_player->GetCurrentUltValue() != 0.0f) { throw std::runtime_error("Natural replay requires initial empty gauge"); }
						m_FinisherSetup = true;
						WriteText(m_Directory / "natural_control.txt", "spawn=unchanged\nhp=unchanged\ngauge=earned\nboss_ai=unchanged\ninput=state_driven_virtual_pad\ntimeout_sim_seconds=60\n");
					}
					else if (m_Closeup) {
						// 箱に隠れず姿勢を確認できる位置へ移す。
						p_player->SetPosition({ -18.0f, 0.0f, -6.0f });
						SetupInspectionView();
					}
					else if (!m_OutcomeNaturalDefeat && !m_Crossing) {
						p_player->SetPosition({ -8.0f, 0.0f, -8.0f });
					}
					if (!m_OutcomeNaturalDefeat && m_Finisher != eFinisher::NaturalHit && !m_Crossing) { p_boss->SetPosition({ -15.0f, 0.0f, 30.0f }); }
					if (m_ChainContact) {
						Transform transform = p_boss->GetTransform();
						transform.Position = p_player->GetPosition(); transform.Position.z += 2.0f;
						transform.Rotation.y = DirectX::XM_PI; p_boss->SetTransform(transform);
						WriteText(m_Directory / "chain_contact_setup.txt", "spacing=2\nboss_state=held_idle\nplayer_state=not_forced\nhp=unchanged\ngauge=earned\ninput=existing_chain_virtual_pad\nrecord=post_collision_before_next_update\nhp_and_rewards=prior_detection_consumed_on_following_update\n");
					}
					if (!m_InitialCamera.empty()) {
						CameraManager* p_cameras = ServiceLocator::Get<CameraManager>();
						if (!p_cameras || !p_cameras->Find(m_InitialCamera)) { throw std::runtime_error("Replay initial camera unavailable"); }
						p_cameras->SetActive(m_InitialCamera);
						WriteText(m_Directory / "initial_camera.txt", m_InitialCamera + "\n");
					}
					m_ReadyTime = now;
					m_Ready = true;
				}
				else if (now - m_WaitStart > std::chrono::seconds(20)) {
					throw std::runtime_error("Replay model readiness timeout");
				}
			}

			const double elapsed = m_Ready ? std::chrono::duration<double>(now - m_ReadyTime).count() : 0.0;
			if (m_VictoryReturn && m_Finisher == eFinisher::ChargedHit && m_Ready && elapsed >= 40.0) { throw std::runtime_error("Victory return timeout"); }
			if (m_UpdateSplit) {
				m_UpdateSamples.back().ReplayFrame = m_Frame;
				m_UpdateSamples.back().Ready = m_Ready;
			}

			const bool chain_finished = m_Chain && m_ChainSawThird && m_ChainReturnedIdle;
			const bool jump_parry = m_ParryContact == eParryContact::Parry && m_ContactAttack == eContactAttack::Jump;
			const bool dodge_phase = m_ParryContact == eParryContact::Dodge;
			if (dodge_phase && m_Ready && !m_JdReturned && elapsed >= 20.0) {
				throw std::runtime_error("Just dodge phase did not enter and return with actual consequences");
			}
			if (jump_parry && m_Ready && !m_JumpParryProcessed && elapsed >= 20.0) {
				throw std::runtime_error("Stomp parry consequence was not observed");
			}
			// 必殺リプレイは時間ではなく状態で終える.
			if (!m_OutcomeContinue && m_Ready && m_Frame > 0 && m_Finisher == eFinisher::None && (!jump_parry || m_JumpParryProcessed) &&
				(dodge_phase ? m_JdReturned : (chain_finished || (!m_Chain && m_RecordElapsed >= (m_IdleTail ? IDLE_TAIL_FINISH_TIME : FINISH_TIME))))) {
				if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) { p_pad->ClearReplayInput(); }
				if (m_UpdateSplit) {
					m_UpdateSamples.back().UpdateMs = SplitMilliseconds(m_UpdateSamples.back().Start);
					m_UpdateSamples.back().SceneMs = m_UpdateSamples.back().UpdateMs;
					FlushUpdateSplit();
				}
				// 診断が必要な試行では、保存が終わってから成功を通知する.
				if (m_ChainContact || (m_ParryContact != eParryContact::None && (m_ContactAttack == eContactAttack::Beam ||
					m_ContactAttack == eContactAttack::Attack || m_ContactAttack == eContactAttack::Spin ||
					m_ContactAttack == eContactAttack::Jump || m_ContactAttack == eContactAttack::Shout || m_ContactAttack == eContactAttack::JumpOnly || m_ContactAttack == eContactAttack::Throwing))) { RecordLaserGpuDiagnostics(); }
				WriteText(m_Directory / "result.txt", "success: frames=" + std::to_string(m_Frame) + "\n");
				m_Finished = true;
				PostQuitMessage(0);
				return;
			}
			if (m_Chain && m_Ready && elapsed >= CHAIN_TIMEOUT) {
				throw std::runtime_error("Replay chain timeout");
			}
			if (m_OutcomeNaturalDefeat && m_Ready && !m_NaturalDeathObserved && elapsed >= 40.0) {
				throw std::runtime_error("Natural defeat was not observed within 40 seconds");
			}
			if (m_OutcomeNaturalDefeat && m_Ready && elapsed >= 50.0) {
				throw std::runtime_error("Natural defeat was not handed off within 50 seconds");
			}
			if (m_OutcomeContinue && !m_OutcomeNaturalDefeat && m_Ready && elapsed >= 20.0) {
				throw std::runtime_error("Replay outcome Continue was not handed off within 20 seconds");
			}

			VirtualPad::eGameAction held = VirtualPad::eGameAction::None;
			DirectX::XMFLOAT2 move{};
			if (m_Ready) {
				if (m_VictoryReturn && m_FinisherSawCompleted && m_Main.IsVictoryResultVisible()) {
					if (!m_VictoryMenuSeen) { m_VictoryMenuSeen = true; m_VictoryMenuTime = now; }
					if (!m_VictoryReturnSent && now - m_VictoryMenuTime >= std::chrono::seconds(1)) {
						RetryObserver fixture;
						fixture.Frames = m_Frame;
						fixture.Start = m_ReadyTime;
						std::ofstream pre_retry = OpenOutput(m_Directory / "pre_retry.csv");
						pre_retry << RetryCsvHeader();
						WriteRetrySnapshot(pre_retry, ReadRetrySnapshot(fixture));
						pre_retry.close();
						held = VirtualPad::eGameAction::Cancel;
						std::ostringstream cue;
						cue << std::setprecision(9) << "frame=" << m_Frame << "\nelapsed=" << elapsed
							<< "\nheld=" << static_cast<int>(held) << "\nsource=observed_victory_result\ncapture=true\nnative=false\n";
						if (m_Finisher == eFinisher::NaturalHit) { cue << "fixture=natural_hit\ngauge=earned\n"; }
						WriteText(m_Directory / "victory_return_input.txt", cue.str());
						m_VictoryReturnSent = true;
					}
				}
				else if (m_OutcomeNaturalDefeat) {
					if (m_NaturalDeathObserved && !m_OutcomeContinueSent && elapsed >= m_NaturalDeathElapsed + 1.5) {
						held = VirtualPad::eGameAction::Cancel;
						m_OutcomeContinueSent = true;
						std::ostringstream cue;
						cue << std::setprecision(9) << "frame=" << m_Frame << "\nelapsed=" << elapsed
							<< "\nheld=" << static_cast<int>(held) << "\ncapture=true\nnative=false\n";
						WriteText(m_Directory / "outcome_retry_input.txt", cue.str());
					}
				}
				else if (m_Crossing) { UpdateCrossing(elapsed, move); }
				else if (m_ParryContact != eParryContact::None) {
					UpdateParryContact(elapsed, p_player, p_boss, held, move);
				}
				else if (m_Outcome != eReplayOutcome::None) {
					const double apply_time = m_OutcomeContinue ? 2.5 : OUTCOME_APPLY_TIME;
					if (!m_OutcomeApplied && elapsed >= apply_time) { ApplyOutcome(p_player, p_boss); }
					if (m_OutcomeContinue) {
						if (elapsed >= 0.25 && elapsed < 2.0) { move = { 0.0f, 1.0f }; }
						if (!m_OutcomeContinueSent && elapsed >= 4.0) {
							if (m_OutcomeNoHistory) {
								DirectX12* p_dx = ServiceLocator::Get<DirectX12>();
								if (!p_dx) { throw std::runtime_error("Replay no-history requires DirectX service"); }
								p_dx->ResetRewindHistory();
							}
							held = VirtualPad::eGameAction::Cancel;
							m_OutcomeContinueSent = true;
							std::ostringstream cue;
							cue << std::setprecision(9) << "frame=" << m_Frame << "\nelapsed=" << elapsed
								<< "\nheld=" << static_cast<int>(held) << "\ncapture=true\nnative=false\n";
							WriteText(m_Directory / "outcome_retry_input.txt", cue.str());
						}
					}
				}
				else if (m_Chain) {
					// 入力は実状態を見て出す(強制遷移しない).
					const PlayerState::eID state = p_player ? p_player->GetCurrentStateID() : PlayerState::eID::Idle;
					if (elapsed >= 0.25 && !m_ChainFirstSent) {
						m_ChainFirstSent = true;
						held = VirtualPad::eGameAction::Attack;
					}
					else if (state == PlayerState::eID::AttackCombo_0 || state == PlayerState::eID::AttackCombo_1) {
						held = VirtualPad::eGameAction::Attack;
					}
					if (state == PlayerState::eID::AttackCombo_2) { m_ChainSawThird = true; }
				}
				else if (m_Finisher != eFinisher::None) {
					if (m_Finisher == eFinisher::NaturalHit) { UpdateNaturalCombat(*p_player, *p_boss, held, move); }
					else if (elapsed >= 0.25) {
						if (!m_FinisherSetup && (!p_player || p_player->GetCurrentStateID() != PlayerState::eID::Idle)) {
							if (elapsed >= 3.0) { throw std::runtime_error("Finisher replay idle precondition timeout"); }
						}
						else {
							if (!m_FinisherSetup) { SetupFinisher(elapsed); }
							// セットアップのHP減少をヒットと誤認しないよう、フロアHPは1フレーム空けてから攻撃する.
							if (!m_FinisherInputSent && (!m_FinisherFloor || m_Frame > m_FinisherSetupFrame) &&
								(!m_FinisherReadyHold || elapsed - m_FinisherSetupElapsed >= 1.2)) {
								m_FinisherInputSent = true;
								held = VirtualPad::eGameAction::SpecialAttack;
							}
						}
					}
				}
				else if (elapsed < 0.25) {}
				else if (elapsed < 1.25) { move = { 0.0f, 1.0f }; }
				else if (elapsed < 1.50) {}
				else if (elapsed < 2.25) { move = { 1.0f, 0.0f }; }
				else if (elapsed < 2.50) {}
				else if (!m_AttackSent) { m_AttackSent = true; held = VirtualPad::eGameAction::Attack; }
				else if (!m_DodgeSent && elapsed >= DODGE_TIME) { m_DodgeSent = true; held = VirtualPad::eGameAction::Dodge; move = { 1.0f, 0.0f }; }
				else if (!m_ParrySent && elapsed >= PARRY_TIME && (!m_ParryAfterIdle || (p_player && p_player->GetCurrentStateID() == PlayerState::eID::Idle))) {
					m_ParrySent = true;
					held = VirtualPad::eGameAction::Parry;
					if (m_ParryAfterIdle) {
						std::ostringstream cue;
						cue << "frame=" << m_Frame << "\nelapsed=" << std::setprecision(9) << elapsed
							<< "\npre_state=" << static_cast<int>(p_player->GetCurrentStateID()) << '\n';
						WriteText(m_Directory / "parry_cue.txt", cue.str());
					}
				}
			}
			m_Held = held;
			m_Move = move;
			m_RecordElapsed = elapsed;
			m_RecordSimDt = GameTime::GetDeltaTime();
			if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
				p_pad->SetReplayInput(m_Held, m_Move);
			}
			if (!m_FinisherClear.empty() && !m_FinisherClearApplied) {
				const bool playing = m_Main.IsFinisherPlaying();
				const bool completed = m_Main.IsFinisherCompleted();
				if ((m_FinisherClear == "playing" && playing && m_Main.GetFinisherBossReactionStage() == 1) ||
					(m_FinisherClear == "completed" && completed)) {
					ParticleSystem* p_particles = ServiceLocator::Get<ParticleSystem>();
					if (!p_particles) { throw std::runtime_error("Finisher clear requires ParticleSystem service"); }
					const LegacyFinisherEffects& effects = p_particles->GetLegacyFinisherEffects();
					std::ofstream marker = OpenOutput(m_Directory / "finisher_clear.txt");
					marker << std::setprecision(9) << "mode=" << m_FinisherClear << "\nframe=" << m_Frame << "\nelapsed=" << elapsed
						<< "\npre_playing=" << (playing ? 1 : 0) << "\npre_completed=" << (completed ? 1 : 0)
						<< "\npre_boss_reaction_stage=" << m_Main.GetFinisherBossReactionStage()
						<< "\npre_finish_triggered=" << (effects.IsFinishTriggered() ? 1 : 0)
						<< "\npre_finish_quads=" << effects.CountFinishQuads()
						<< "\npre_particle_quads=" << effects.CountQuads(LegacyFinisherEffects::Texture::Particle) << '\n';
					marker.flush();
					if (!marker) { throw std::runtime_error("Finisher clear pre-state write failed"); }
					p_particles->ClearParticles();
					marker << "post_finish_triggered=" << (effects.IsFinishTriggered() ? 1 : 0)
						<< "\npost_finish_quads=" << effects.CountFinishQuads()
						<< "\npost_particle_quads=" << effects.CountQuads(LegacyFinisherEffects::Texture::Particle) << '\n';
					marker.close();
					if (!marker) { throw std::runtime_error("Finisher clear post-state write failed"); }
					m_FinisherClearApplied = true;
				}
			}
			std::chrono::steady_clock::time_point main_wall_start{};
			CounterSnapshot main_before{};
			auto main_sampler_start = std::chrono::steady_clock::time_point{};
			if (m_CpuSplit) { main_sampler_start = std::chrono::steady_clock::now(); main_before = ReadCounters(); }
			if (m_UpdateSplit) { main_wall_start = std::chrono::steady_clock::now(); }
			if (record_startup) { RecordStartup("before"); }
			if (m_ChainContact && m_Ready && p_boss) { p_boss->ChangeState(BossState::eID::Idle); }
			const bool observe_jump_parry = jump_parry && m_ContactForced && m_ParrySent && p_player && p_boss &&
				p_boss->GetCurrentStateID() == BossState::eID::JumpAttack;
			const float player_hp_before = observe_jump_parry ? p_player->GetHealth().GetHP() : 0.0f;
			const float boss_hp_before = observe_jump_parry ? p_boss->GetHealth().GetHP() : 0.0f;
			const bool observe_dodge = dodge_phase && m_DodgeSent && p_player && p_boss;
			const DirectX::XMFLOAT3 jd_before = observe_dodge ? p_player->GetPosition() : DirectX::XMFLOAT3{};
			const DirectX::XMFLOAT3 jd_target = observe_dodge ? p_boss->GetPosition() : DirectX::XMFLOAT3{};
			m_Main.Update();
			if (observe_dodge) { RecordJustDodgePhase(*p_player, *p_boss, elapsed, jd_before, jd_target); }
			if (observe_jump_parry && !m_JumpParryProcessed && p_boss->GetHealth().GetHP() < boss_hp_before &&
				p_player->GetHealth().GetHP() == player_hp_before) {
				std::ostringstream processed;
				processed << std::setprecision(9) << "stage=post_scene_update_before_detection\nframe=" << m_Frame
					<< "\nelapsed=" << elapsed << "\nplayer_hp_before=" << player_hp_before
					<< "\nplayer_hp_after=" << p_player->GetHealth().GetHP()
					<< "\nboss_hp_before=" << boss_hp_before << "\nboss_hp_after=" << p_boss->GetHealth().GetHP()
					<< "\nboss_state_before=" << static_cast<int>(BossState::eID::JumpAttack)
					<< "\nboss_state_after=" << static_cast<int>(p_boss->GetCurrentStateID())
					<< "\nplayer_reacting=" << p_player->HasParryReactionTarget() << '\n';
				WriteText(m_Directory / "stomp_parry_processed.txt", processed.str());
				m_JumpParryProcessed = true;
			}
			if (record_startup) {
				RecordStartup("after");
				++m_StartupTick;
			}
			if (m_UpdateSplit) {
				const auto main_wall_end = std::chrono::steady_clock::now();
				m_UpdateSamples.back().MainMs = std::chrono::duration<double, std::milli>(main_wall_end - main_wall_start).count();
				if (m_CpuSplit) { StoreCounterDelta(m_UpdateSamples.back(), false, main_before, main_sampler_start, main_wall_start, main_wall_end); }
			}
			if (m_Finisher != eFinisher::None && m_FinisherSetup) {
				// リプレイの期限はゲーム側のデルタ時間で進める.
				m_FinisherSimElapsed += GameTime::GetDeltaTime();
				const float timeout = m_Finisher == eFinisher::NaturalHit ? 60.0f : FINISHER_TIMEOUT;
				if (m_FinisherSimElapsed > timeout) { throw std::runtime_error("Replay finisher timeout"); }
			}
			if (m_Chain) {
				// 3段目を見た後にIdleへ戻った時点を完了として次のUpdateで記録する.
				Player* p_chain_player = ServiceLocator::Get<Player>();
				if (p_chain_player && m_ChainSawThird && p_chain_player->GetCurrentStateID() == PlayerState::eID::Idle) {
					m_ChainReturnedIdle = true;
				}
			}
			if (m_UpdateSplit) { m_UpdateSamples.back().UpdateMs = SplitMilliseconds(m_UpdateSamples.back().Start); }
		}
		catch (const std::exception& error) {
			if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) { p_pad->ClearReplayInput(); }
			std::ofstream(m_Directory / "result.txt") << "failed: " << error.what() << '\n';
			if (m_ChainContact) {
				try { RecordLaserGpuDiagnostics(); }
				catch (const std::exception& diagnostic_error) {
					std::ofstream(m_Directory / "result.txt", std::ios::app) << "GPU diagnostics failed: " << diagnostic_error.what() << '\n';
				}
			}
			m_Finished = true;
			if (!m_VictoryTitleEnd) { PostQuitMessage(1); }
		}
	}

	void LateUpdate() override
	{
		if (m_Finished) { return; }
#if _DEBUG
		if (m_FixedQaMode && !m_FixedQaError.empty()) { return; }
#endif
		std::chrono::steady_clock::time_point late_start{};
		if (m_UpdateSplit) { late_start = std::chrono::steady_clock::now(); }
		m_Main.LateUpdate();
		if (m_UpdateSplit) {
			m_UpdateSamples.back().LateMs = SplitMilliseconds(late_start);
			m_UpdateSamples.back().SceneMs = SplitMilliseconds(m_UpdateSamples.back().Start);
		}
	}

	void Draw() override
	{
		if (m_Finished) { return; }
#if _DEBUG
		if (m_FixedQaMode && !m_FixedQaError.empty()) { return; }
#endif
		if (m_OutcomeContinue) {
			DirectX12* p_dx = ServiceLocator::Get<DirectX12>();
			m_RenderedRewind = p_dx && p_dx->IsRewindActive();
			if (m_RenderedRewind) { m_SawOutcomeRewind = true; }
		}
#if _DEBUG
		if (m_FixedQaMode && m_FixedQaSideView) {
			if (DebugColliderRenderer* p_lines = ServiceLocator::Get<DebugColliderRenderer>()) {
				for (int line = -10; line <= 10; ++line) {
					const float offset = static_cast<float>(line) * 2.0f;
					p_lines->RegisterLine({ -20.0f, 0.005f, offset }, { 20.0f, 0.005f, offset }, { 0.45f, 0.45f, 0.45f });
					p_lines->RegisterLine({ offset, 0.005f, -20.0f }, { offset, 0.005f, 20.0f }, { 0.45f, 0.45f, 0.45f });
				}
			}
		}
#endif
		m_Main.Draw();
		if (m_OutcomeNaturalDefeat && m_Ready) {
			RetryObserver rendered;
			rendered.Frames = m_Frame;
			rendered.Start = m_ReadyTime;
			m_NaturalSnapshot = ReadRetrySnapshot(rendered);
			Player* p_player = ServiceLocator::Get<Player>();
			Boss* p_boss = ServiceLocator::Get<Boss>();
			m_NaturalBossYaw = p_boss->GetTransform().Rotation.y;
			m_NaturalPlayerAttack = p_player->IsAttackColliderActive();
			m_NaturalPlayerDamage = p_player->IsDamageColliderActive();
			m_NaturalBossAttack = p_boss->IsAttackColliderActive();
			m_NaturalBossDamage = p_boss->IsDamageColliderActive();
		}
		bool record_camera = m_ParryContact != eParryContact::None || m_CameraTrace;
#if _DEBUG
		record_camera = record_camera || (m_FixedQaMode && m_FixedQaObserveCollision);
#endif
		if (record_camera) {
			m_HasSubmittedCamera = false;
			m_SubmittedFrame = m_Frame;
			if (DirectX12* p_dx = ServiceLocator::Get<DirectX12>()) {
				if (const DirectX12::SceneData* p_scene = p_dx->GetMappedSceneData()) {
					m_SubmittedSlot = p_dx->GetFrameIndex();
					m_SubmittedEye = p_scene->eye;
					DirectX::XMStoreFloat4x4(&m_SubmittedView, p_scene->view);
					DirectX::XMStoreFloat4x4(&m_SubmittedProj, p_scene->proj);
					m_HasSubmittedCamera = true;
				}
			}
		}
		bool show_frame_marker = m_ParryContact != eParryContact::None;
#if _DEBUG
		show_frame_marker = show_frame_marker || m_FixedQaMode;
#endif
		if (m_CaptureFrames && show_frame_marker && ImGui::GetCurrentContext()) {
			// 保存先の番号と、実際に描画したフレームを画像内でも照合する.
			ImDrawList* p_draw = ImGui::GetForegroundDrawList();
			const ImVec2 origin{ ImGui::GetIO().DisplaySize.x - 160.0f, 8.0f };
			p_draw->AddRectFilled(origin, { origin.x + 6.0f, origin.y + 10.0f }, IM_COL32(255, 0, 255, 255));
			for (unsigned int bit = 0; bit < 16u; ++bit) {
				const float x = origin.x + 8.0f + static_cast<float>(bit) * 8.0f;
				const ImU32 color = (m_Frame & (1u << bit)) ? IM_COL32_WHITE : IM_COL32_BLACK;
				p_draw->AddRectFilled({ x, origin.y }, { x + 6.0f, origin.y + 10.0f }, color);
			}
		}
		m_Rendered = true;
	}

#if _DEBUG
	bool IsFixedQaMode() const noexcept { return m_FixedQaMode; }
	bool IsFixedQaReady() const noexcept { return m_FixedQaMode && m_Ready && m_FixedQaError.empty(); }
	bool IsFixedQaPending() const noexcept { return m_FixedQaPending; }
	const std::string& GetFixedQaError() const noexcept { return m_FixedQaError; }

	nlohmann::json GetFixedQaStatus() const
	{
		nlohmann::json status = {
			{ "available", m_FixedQaMode }, { "ready", IsFixedQaReady() },
			{ "pending", m_FixedQaPending }, { "nextStep", m_Frame }, { "hz", m_FixedQaHz },
			{ "simulationSeconds", m_FixedQaHz ? static_cast<double>(m_Frame) / m_FixedQaHz : 0.0 },
			{ "warmupSteps", m_FixedQaWarmupSteps }, { "seed", 0 }, { "runId", m_FixedQaRunId },
			{ "processId", GetCurrentProcessId() }, { "error", m_FixedQaError },
			{ "timeScale", GameTime::GetTimeScale() }, { "timeScaleRemaining", GameTime::GetDebugTimeScaleRemaining() },
			{ "frameMarker", m_CaptureFrames ? "magenta16-v1" : "none" }, { "captureSelection", "per-step-v1" },
			{ "collisionGeometry", "collision-v2" }, { "initialConditions", "setup-v1" }, { "bossActionSetup", "state-v1" },
			{ "attackAlignment", "attack-alignment-v1" },
			{ "initialConditionsApplied", m_FixedQaInitialConditionsApplied }
		};
		if (Player* p_player = ServiceLocator::Get<Player>()) {
			const DirectX::XMFLOAT3& pos = p_player->GetPosition();
			status["player"] = { { "state", static_cast<int>(p_player->GetCurrentStateID()) },
				{ "hp", p_player->GetHealth().GetHP() }, { "ult", p_player->GetCurrentUltValue() }, { "combo", p_player->GetCombo() },
				{ "clipTime", p_player->GetCurrentAnimationSeconds() }, { "attackActive", p_player->IsAttackColliderActive() },
				{ "damageActive", p_player->IsDamageColliderActive() },
				{ "position", { pos.x, pos.y, pos.z } } };
		}
		if (Boss* p_boss = ServiceLocator::Get<Boss>()) {
			const DirectX::XMFLOAT3& pos = p_boss->GetPosition();
			status["boss"] = { { "state", static_cast<int>(p_boss->GetCurrentStateID()) },
				{ "hp", p_boss->GetHealth().GetHP() }, { "position", { pos.x, pos.y, pos.z } },
				{ "clipTime", p_boss->GetCurrentAnimationSeconds() }, { "attackActive", p_boss->IsAttackColliderActive() },
				{ "damageActive", p_boss->IsDamageColliderActive() } };
		}
		return status;
	}

	nlohmann::json QueueFixedQaStep(const nlohmann::json& Payload)
	{
		if (!IsFixedQaReady() || m_FixedQaPending) { return { { "deferred", false }, { "reason", "not ready or step pending" } }; }
		if (!Payload.contains("step") || !Payload["step"].is_number_integer() ||
			!Payload.contains("held") || !Payload["held"].is_number_integer() ||
			!Payload.contains("extraHeld") || !Payload["extraHeld"].is_number_integer() ||
			!Payload.contains("move") || !Payload["move"].is_array() || Payload["move"].size() != 2 ||
			!Payload["move"][0].is_number() || !Payload["move"][1].is_number()) {
			return { { "deferred", false }, { "reason", "step, held, extraHeld and move are required" } };
		}
		// 縮小変換より先に元の整数を確かめる.
		if (Payload["step"] < 0 || Payload["step"] > (std::numeric_limits<unsigned int>::max)() ||
			Payload["held"] < 0 || Payload["held"] > 10 ||
			Payload["extraHeld"] < 0 || Payload["extraHeld"] > 10) {
			return { { "deferred", false }, { "reason", "invalid or out-of-order step input" } };
		}
		const unsigned int step = Payload["step"].get<unsigned int>();
		const int held = Payload["held"].get<int>();
		const int extra = Payload["extraHeld"].get<int>();
		const float x = Payload["move"][0].get<float>();
		const float y = Payload["move"][1].get<float>();
		if (Payload.contains("observeCollision") && !Payload["observeCollision"].is_boolean()) {
			return { { "deferred", false }, { "reason", "observeCollision must be boolean" } };
		}
		if (Payload.contains("captureStep") && !Payload["captureStep"].is_boolean()) {
			return { { "deferred", false }, { "reason", "captureStep must be boolean" } };
		}
		if (step != m_Frame || held < 0 || held > 10 || extra < 0 || extra > 10 ||
			!std::isfinite(x) || !std::isfinite(y) || x * x + y * y > 1.00001f) {
			return { { "deferred", false }, { "reason", "invalid or out-of-order step input" } };
		}
		if (Payload.contains("initialConditions")) {
			if (step != 0 || m_FixedQaInitialConditionsApplied || !ValidateFixedQaInitialConditions(Payload["initialConditions"])) {
				return { { "deferred", false }, { "reason", "invalid initial conditions or not the first step" } };
			}
			m_FixedQaInitialConditions = Payload["initialConditions"];
		}
		m_FixedQaHeld = static_cast<VirtualPad::eGameAction>(held);
		m_FixedQaExtraHeld = static_cast<VirtualPad::eGameAction>(extra);
		m_FixedQaMove = { x, y };
		m_FixedQaObserveCollision = Payload.value("observeCollision", false);
		m_FixedQaCaptureStep = Payload.value("captureStep", true);
		m_FixedQaPending = true;
		return { { "deferred", true } };
	}

	nlohmann::json FinishFixedQaStep()
	{
		if (!m_FixedQaError.empty()) { throw std::runtime_error(m_FixedQaError); }
		if (!m_FixedQaPending || !m_FixedQaExecuted || !m_Rendered) { throw std::runtime_error("Fixed QA step was not drawn"); }
		const auto capture_start = std::chrono::steady_clock::now();
		const bool capture_step = m_CaptureFrames && m_FixedQaCaptureStep;
		if (capture_step) { Capture(); }
		const double capture_ms = capture_step ? std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - capture_start).count() : 0.0;
		Record();
		if (m_FixedQaObserveCollision) { RecordFixedQaCollision(); }
		Player* p_player = ServiceLocator::Get<Player>();
		Boss* p_boss = ServiceLocator::Get<Boss>();
		if (!p_player || !p_boss) { throw std::runtime_error("Fixed QA lost Player or Boss"); }
		const DirectX::XMFLOAT3& boss_pos = p_boss->GetPosition();
		std::ofstream output = OpenOutput(m_Directory / "fixed_steps.csv", std::ios::app);
		output << std::setprecision(12) << m_Frame << ',' << m_RecordElapsed << ',' << m_RecordSimDt << ','
			<< static_cast<int>(m_FixedQaHeld) << ',' << static_cast<int>(m_FixedQaExtraHeld) << ','
			<< m_FixedQaMove.x << ',' << m_FixedQaMove.y << ',' << m_FixedQaDownMask << ','
			<< m_FixedQaPressMask << ',' << m_FixedQaUpMask << ',' << p_player->GetCombo() << ',' << p_player->GetCurrentUltValue() << ','
			<< p_player->IsAttackColliderActive() << ',' << p_player->IsDamageColliderActive() << ','
			<< static_cast<int>(p_boss->GetCurrentStateID()) << ',' << boss_pos.x << ',' << boss_pos.y << ',' << boss_pos.z << ','
			<< p_boss->GetCurrentAnimationSeconds() << ',' << p_boss->IsAttackColliderActive() << ',' << p_boss->IsDamageColliderActive() << ','
			<< GameTime::GetTimeScale() << ',' << GameTime::GetDebugTimeScaleRemaining() << ','
			<< m_Main.IsFinisherPlaying() << ',' << m_Main.IsFinisherCompleted() << ','
			<< m_Main.IsBuiltinFinisher() << ',' << m_Main.GetFinisherBossReactionStage() << ',' << capture_ms << '\n';
		output.close();
		std::ostringstream filename;
		if (capture_step) { filename << std::setfill('0') << std::setw(4) << m_Frame << ".png"; }
		const char* capture_status = !m_CaptureFrames ? "disabled" : (capture_step ? "saved" : "skipped");
		nlohmann::json result = {
			{ "step", m_Frame }, { "simulationSeconds", m_RecordElapsed }, { "gameDt", m_RecordSimDt },
			{ "downMask", m_FixedQaDownMask }, { "pressMask", m_FixedQaPressMask }, { "upMask", m_FixedQaUpMask },
			{ "captureWallMs", capture_ms }, { "captureStatus", capture_status }, { "image", filename.str() }, { "stateFile", "states.csv" }
		};
		m_FixedQaPending = false;
		m_FixedQaExecuted = false;
		m_Rendered = false;
		++m_Frame;
		result["snapshot"] = GetFixedQaStatus();
		return result;
	}

	void FailFixedQaStep(const std::string& Message)
	{
		m_FixedQaError = Message;
		m_FixedQaPending = false;
		m_FixedQaExecuted = false;
	}
#endif

private:
#if _DEBUG
	static bool ValidateFixedQaInitialConditions(const nlohmann::json& Value)
	{
		if (!Value.is_object() || Value.empty()) { return false; }
		for (const auto& item : Value.items()) {
			if (item.key() == "boss_state") {
				if (!item.value().is_number_integer()) { return false; }
				const long long state = item.value().get<long long>();
				if (state != 3 && state != 4 && state != 5 && state != 6 && state != 7 &&
					state != 10 && state != 11 && state != 12 && state != 13) { return false; }
				continue;
			}
			const bool position = item.key() == "player_position" || item.key() == "boss_position";
			if (!position && item.key() != "player_yaw" && item.key() != "boss_yaw" && item.key() != "charge_ult_ratio") { return false; }
			if (position && (!item.value().is_array() || item.value().size() != 3)) { return false; }
			const auto valid_number = [](const nlohmann::json& Number) {
				return Number.is_number() && std::isfinite(Number.get<double>()) && std::fabs(Number.get<double>()) <= 10000.0;
			};
			if (position) {
				for (const auto& number : item.value()) { if (!valid_number(number)) { return false; } }
			}
			else if (!valid_number(item.value())) { return false; }
			if (item.key() == "charge_ult_ratio" && (item.value().get<double>() < 0.0 || item.value().get<double>() > 1.0)) { return false; }
		}
		return true;
	}

	void ApplyFixedQaInitialConditions()
	{
		if (m_FixedQaInitialConditions.empty()) { return; }
		Player* p_player = ServiceLocator::Get<Player>();
		Boss* p_boss = ServiceLocator::Get<Boss>();
		if (m_Frame != 0 || m_FixedQaInitialConditionsApplied || !p_player || !p_boss ||
			p_player->GetCurrentStateID() != PlayerState::eID::Idle) { throw std::runtime_error("Fixed QA setup requires initial idle actors"); }
		const float pre_ult = p_player->GetCurrentUltValue();
		const auto apply_transform = [this](Transform& Value, const char* Position, const char* Yaw) {
			if (m_FixedQaInitialConditions.contains(Position)) {
				const auto& point = m_FixedQaInitialConditions[Position];
				Value.Position = { point[0].get<float>(), point[1].get<float>(), point[2].get<float>() };
			}
			if (m_FixedQaInitialConditions.contains(Yaw)) { Value.Rotation.y = m_FixedQaInitialConditions[Yaw].get<float>(); }
		};
		Transform player_transform = p_player->GetTransform();
		Transform boss_transform = p_boss->GetTransform();
		apply_transform(player_transform, "player_position", "player_yaw");
		apply_transform(boss_transform, "boss_position", "boss_yaw");
		p_player->SetTransform(player_transform);
		p_boss->SetTransform(boss_transform);
		if (m_FixedQaInitialConditions.contains("charge_ult_ratio")) { p_player->ChargeUltByRatio(m_FixedQaInitialConditions["charge_ult_ratio"].get<float>()); }
		if (m_FixedQaInitialConditions.contains("boss_state")) {
			p_boss->ChangeState(static_cast<BossState::eID>(m_FixedQaInitialConditions["boss_state"].get<int>()));
		}
		const Transform& post_player = p_player->GetTransform();
		const Transform& post_boss = p_boss->GetTransform();
		nlohmann::json record = { { "schema", "setup-v1" }, { "run_id", m_FixedQaRunId }, { "frame", m_Frame },
			{ "conditions", m_FixedQaInitialConditions }, { "pre_ult", pre_ult },
			{ "post_ult", p_player->GetCurrentUltValue() }, { "max_ult", p_player->GetMaxUltValue() },
			{ "post_player_position", { post_player.Position.x, post_player.Position.y, post_player.Position.z } },
			{ "post_boss_position", { post_boss.Position.x, post_boss.Position.y, post_boss.Position.z } },
			{ "post_player_yaw", post_player.Rotation.y }, { "post_boss_yaw", post_boss.Rotation.y },
			{ "post_boss_state", static_cast<int>(p_boss->GetCurrentStateID()) },
			{ "scope", "Explicit QA fixture, not natural AI selection, earned gameplay gauge or a save-state restore" } };
		WriteText(m_Directory / "fixed_setup.json", record.dump(2));
		m_FixedQaInitialConditionsApplied = true;
	}

	void RecordFixedQaCollision()
	{
		const CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>();
		const DirectX12* p_dx = ServiceLocator::Get<DirectX12>();
		if (!p_detector || !p_dx || !m_HasSubmittedCamera || m_SubmittedFrame != m_Frame) {
			throw std::runtime_error("Fixed QA collision snapshot unavailable");
		}
		const D3D12_VIEWPORT* p_viewport = p_dx->GetMainViewport();
		if (!p_viewport) { throw std::runtime_error("Fixed QA viewport unavailable"); }
		const ImDrawData* p_draw_data = ImGui::GetDrawData();
		const ImGuiManager* p_imgui_manager = ServiceLocator::Get<ImGuiManager>();
		if (!p_draw_data || !p_draw_data->Valid || !p_imgui_manager) {
			throw std::runtime_error("Fixed QA submitted UI unavailable");
		}
		const ImTextureID scene_texture = reinterpret_cast<ImTextureID>(p_imgui_manager->GetSceneTextureGpuHandle().ptr);
		nlohmann::json image_rect;
		for (int list = 0; list < p_draw_data->CmdListsCount; ++list) {
			const ImDrawList* p_list = p_draw_data->CmdLists[list];
			for (const ImDrawCmd& command : p_list->CmdBuffer) {
				if (command.TextureId != scene_texture || command.UserCallback || command.ElemCount == 0) { continue; }
				if (!image_rect.is_null() || command.ElemCount != 6) {
					throw std::runtime_error("Fixed QA Game View mapping is ambiguous");
				}
				ImVec2 minimum{ FLT_MAX, FLT_MAX }, maximum{ -FLT_MAX, -FLT_MAX };
				for (unsigned int element = 0; element < command.ElemCount; ++element) {
					const ImDrawVert& vertex = p_list->VtxBuffer[p_list->IdxBuffer[command.IdxOffset + element] + command.VtxOffset];
					minimum.x = (std::min)(minimum.x, vertex.pos.x);
					minimum.y = (std::min)(minimum.y, vertex.pos.y);
					maximum.x = (std::max)(maximum.x, vertex.pos.x);
					maximum.y = (std::max)(maximum.y, vertex.pos.y);
				}
				const float left = (minimum.x - p_draw_data->DisplayPos.x) * p_draw_data->FramebufferScale.x;
				const float top = (minimum.y - p_draw_data->DisplayPos.y) * p_draw_data->FramebufferScale.y;
				if (maximum.x <= minimum.x || maximum.y <= minimum.y) { throw std::runtime_error("Fixed QA empty image quad"); }
				for (unsigned int element = 0; element < command.ElemCount; ++element) {
					const ImDrawVert& vertex = p_list->VtxBuffer[p_list->IdxBuffer[command.IdxOffset + element] + command.VtxOffset];
					const float u = (vertex.pos.x - minimum.x) / (maximum.x - minimum.x);
					const float v = (vertex.pos.y - minimum.y) / (maximum.y - minimum.y);
					if (std::fabs(vertex.uv.x - u) > 0.00001f || std::fabs(vertex.uv.y - v) > 0.00001f) {
						throw std::runtime_error("Fixed QA nonstandard image UV mapping");
					}
				}
				const float clip_left = (command.ClipRect.x - p_draw_data->DisplayPos.x) * p_draw_data->FramebufferScale.x;
				const float clip_top = (command.ClipRect.y - p_draw_data->DisplayPos.y) * p_draw_data->FramebufferScale.y;
				const float clip_right = (command.ClipRect.z - p_draw_data->DisplayPos.x) * p_draw_data->FramebufferScale.x;
				const float clip_bottom = (command.ClipRect.w - p_draw_data->DisplayPos.y) * p_draw_data->FramebufferScale.y;
				if (left < clip_left || top < clip_top ||
					(maximum.x - p_draw_data->DisplayPos.x) * p_draw_data->FramebufferScale.x > clip_right ||
					(maximum.y - p_draw_data->DisplayPos.y) * p_draw_data->FramebufferScale.y > clip_bottom) {
					throw std::runtime_error("Fixed QA Game View image is clipped");
				}
				image_rect = { left, top, (maximum.x - minimum.x) * p_draw_data->FramebufferScale.x,
					(maximum.y - minimum.y) * p_draw_data->FramebufferScale.y };
			}
		}
		if (image_rect.is_null()) { throw std::runtime_error("Fixed QA Game View image missing"); }
		const auto point = [](const DirectX::XMFLOAT3& Value) {
			return nlohmann::json::array({ Value.x, Value.y, Value.z });
		};
		const auto matrix = [](const DirectX::XMFLOAT4X4& Value) {
			nlohmann::json result = nlohmann::json::array();
			for (int row = 0; row < 4; ++row) {
				for (int column = 0; column < 4; ++column) { result.push_back(Value.m[row][column]); }
			}
			return result;
		};
		const std::vector<ColliderBase*>& colliders = p_detector->GetColliders();
		const auto collider_id = [&colliders](const ColliderBase* Value) {
			const auto found = std::find(colliders.begin(), colliders.end(), Value);
			if (found == colliders.end()) { throw std::runtime_error("Fixed QA unregistered collider reference"); }
			return static_cast<std::size_t>(found - colliders.begin());
		};
		nlohmann::json snapshot = {
			{ "schema", "collision-v2" }, { "run_id", m_FixedQaRunId }, { "frame", m_Frame },
			{ "elapsed", m_RecordElapsed }, { "phase", "post_collision_post_draw" },
			{ "hp_phase", "previous_collision_consumed" }, { "draw_frame", m_SubmittedFrame },
			{ "camera", { { "view", matrix(m_SubmittedView) }, { "proj", matrix(m_SubmittedProj) },
				{ "image_rect", image_rect }, { "mapping", "submitted_scene_texture_quad" },
				{ "viewport", { p_viewport->TopLeftX, p_viewport->TopLeftY, p_viewport->Width, p_viewport->Height } } } },
			{ "colliders", nlohmann::json::array() }
		};
		const Player* p_scene_player = ServiceLocator::Get<Player>();
		if (!p_scene_player) { throw std::runtime_error("Fixed QA scene probe lost Player"); }
		const DirectX::XMFLOAT4 body = p_scene_player->GetBodyFramingSphere();
		const std::string* p_clip = p_scene_player->GetDebugAnimationClip();
		if (!p_clip) { throw std::runtime_error("Fixed QA attack clip unavailable"); }
		nlohmann::json alignment = { { "schema", "attack-alignment-v1" },
			{ "state", static_cast<int>(p_scene_player->GetCurrentStateID()) }, { "clip", *p_clip },
			{ "clip_seconds", p_scene_player->GetCurrentAnimationSeconds() },
			{ "clip_duration", p_scene_player->GetCurrentAnimationDurationSeconds() },
			{ "playback_speed", p_scene_player->GetAnimPlaybackSpeed() },
			{ "scale", point(p_scene_player->GetTransform().Scale) },
			{ "combat", nullptr }, { "hands", nlohmann::json::array() } };
		if (const PlayerState::Combat* p_combat = p_scene_player->GetDebugCombatState()) {
			auto& combat = alignment["combat"];
			combat = { { "previous", p_combat->GetDebugPreviousTime() }, { "current", p_combat->GetDebugCurrentTime() },
				{ "animation_speed", p_combat->GetDebugAnimationSpeed() }, { "clip", p_combat->GetDebugAnimationClip() },
				{ "windows", nlohmann::json::array() } };
			for (const PlayerState::ColliderWindow& window : p_combat->GetDebugColliderWindows()) {
				combat["windows"].push_back({ { "start", window.Start }, { "duration", window.Duration }, { "activation", window.ActivationId } });
			}
		}
		for (int side = 0; side < 2; ++side) {
			const char* bone = side == 0 ? "player_Hand_R" : "player_Hand_L";
			nlohmann::json probes = nlohmann::json::array();
			for (const DirectX::XMFLOAT3 local : std::array<DirectX::XMFLOAT3, 4>{
				DirectX::XMFLOAT3{}, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } }) {
				DirectX::XMFLOAT3 world{};
				if (!p_scene_player->TryGetBoneWorldPoint(bone, local, world)) { throw std::runtime_error("Fixed QA hand basis unavailable"); }
				probes.push_back(point(world));
			}
			alignment["hands"].push_back({ { "side", side == 0 ? "R" : "L" }, { "bone", bone },
				{ "collider_id", collider_id(&p_scene_player->GetDebugAttackCollider(side != 0)) }, { "probes", probes } });
		}
		snapshot["attack_alignment"] = std::move(alignment);
		const Boss* p_scene_boss = ServiceLocator::Get<Boss>();
		if (!p_scene_boss) { throw std::runtime_error("Fixed QA Boss probe unavailable"); }
		const std::string* p_boss_clip = p_scene_boss->GetDebugAnimationClip();
		if (!p_boss_clip) { throw std::runtime_error("Fixed QA Boss clip unavailable"); }
		nlohmann::json boss_probe = { { "schema", "boss-collision-probe-v1" },
			{ "state", static_cast<int>(p_scene_boss->GetCurrentStateID()) }, { "clip", *p_boss_clip },
			{ "clip_seconds", p_scene_boss->GetCurrentAnimationSeconds() },
			{ "clip_duration", p_scene_boss->GetCurrentAnimationDurationSeconds() },
			{ "playback_speed", p_scene_boss->GetAnimPlaybackSpeed() },
			{ "position", point(p_scene_boss->GetPosition()) }, { "yaw", p_scene_boss->GetTransform().Rotation.y },
			{ "scale", point(p_scene_boss->GetTransform().Scale) },
			{ "weapon_id", collider_id(&p_scene_boss->GetDebugAttackCollider(false)) },
			{ "laser_id", collider_id(&p_scene_boss->GetLaserAttackCollider()) },
			{ "shout_id", collider_id(&p_scene_boss->GetShoutCollider()) },
			{ "jump_only_id", collider_id(&p_scene_boss->GetJumpOnlyCollider()) },
			{ "hand_bone", "boss_Hand_R" }, { "hand_probes", nlohmann::json::array() },
			{ "snowballs", nlohmann::json::array() } };
		for (const DirectX::XMFLOAT3 local : std::array<DirectX::XMFLOAT3, 4>{
			DirectX::XMFLOAT3{}, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } }) {
			DirectX::XMFLOAT3 world{};
			if (!p_scene_boss->TryGetBoneWorldPoint("boss_Hand_R", local, world)) { throw std::runtime_error("Fixed QA Boss hand basis unavailable"); }
			boss_probe["hand_probes"].push_back(point(world));
		}
		for (std::size_t index = 0; index < Boss::SnowballCapacity; ++index) {
			const LegacySnowball* p_snowball = p_scene_boss->GetSnowball(index);
			if (!p_snowball) { continue; }
			boss_probe["snowballs"].push_back({ { "slot", index },
				{ "collider_id", collider_id(&p_snowball->GetAttackCollider()) },
				{ "phase", static_cast<int>(p_snowball->GetPhase()) }, { "elapsed", p_snowball->GetElapsed() },
				{ "position", point(p_snowball->GetPosition()) }, { "spawn", point(p_snowball->GetSpawn()) },
				{ "target", point(p_snowball->GetTarget()) }, { "scale", point(p_snowball->GetTransform().Scale) } });
		}
		snapshot["boss_probe"] = std::move(boss_probe);
		snapshot["scene"] = { { "schema", "scene-probe-v1" },
			{ "finisher_playing", m_Main.IsFinisherPlaying() }, { "finisher_completed", m_Main.IsFinisherCompleted() },
			{ "finisher_builtin", m_Main.IsBuiltinFinisher() }, { "finisher_reaction_stage", m_Main.GetFinisherBossReactionStage() },
			{ "player_position", point(p_scene_player->GetPosition()) },
			{ "player_framing_sphere", { body.x, body.y, body.z, body.w } },
			{ "framing_limit", "Framing proxy, not actual rendered mesh visibility or depth occlusion" } };
		if (m_FixedQaFeetView) {
			const Player* p_player = ServiceLocator::Get<Player>();
			if (!p_player) { throw std::runtime_error("Fixed QA foot probe lost Player"); }
			snapshot["foot_basis_schema"] = "foot-basis-v1";
			snapshot["foot_bases"] = nlohmann::json::array();
			for (int side = 0; side < 2; ++side) {
				const char* bone = side == 0 ? "player_Foot_L" : "player_Foot_R";
				const char* toe_bone = side == 0 ? "player_Toe_L" : "player_Toe_R";
				DirectX::XMFLOAT3 toe{};
				if (!p_player->TryGetBoneWorldPosition(toe_bone, toe)) { throw std::runtime_error("Fixed QA toe probe unavailable"); }
				nlohmann::json probes = nlohmann::json::array();
				for (const DirectX::XMFLOAT3 local : std::array<DirectX::XMFLOAT3, 4>{
					DirectX::XMFLOAT3{}, { 1.0f, 0.0f, 0.0f }, { 0.0f, 1.0f, 0.0f }, { 0.0f, 0.0f, 1.0f } }) {
					DirectX::XMFLOAT3 world{};
					if (!p_player->TryGetBoneWorldPoint(bone, local, world)) { throw std::runtime_error("Fixed QA foot basis unavailable"); }
					probes.push_back(point(world));
				}
				snapshot["foot_bases"].push_back({ { "side", side == 0 ? "L" : "R" },
					{ "bone", bone }, { "local_unit", 1.0f }, { "probes", probes }, { "toe", point(toe) } });
			}
		}
		for (std::size_t index = 0; index < colliders.size(); ++index) {
			const ColliderBase* p_collider = colliders[index];
			if (!p_collider) { continue; }
			const eCollisionGroup group = p_collider->GetMyMask();
			const bool is_player_weapon = p_collider == &p_scene_player->GetDebugAttackCollider(false)
				|| p_collider == &p_scene_player->GetDebugAttackCollider(true);
			if (!is_player_weapon && group != eCollisionGroup::PlayerAttack && group != eCollisionGroup::PlayerDamage &&
				group != eCollisionGroup::EnemyAttack && group != eCollisionGroup::EnemyDamage && group != eCollisionGroup::PlayerParry &&
				group != eCollisionGroup::PlayerBody && group != eCollisionGroup::EnemyBody && group != eCollisionGroup::BossPush) { continue; }
			nlohmann::json entry = {
				{ "id", index }, { "group", static_cast<std::uint32_t>(group) },
				{ "target", static_cast<std::uint32_t>(p_collider->GetTargetMask()) },
				{ "active", p_collider->IsActive() }, { "activation", p_collider->GetActivationId() },
				{ "source_id", collider_id(p_collider->GetAttackSource()) },
				{ "amount", p_collider->GetAttackAmount() }, { "events", nlohmann::json::array() },
				{ "shape", static_cast<std::uint32_t>(p_collider->GetShapeType()) }
			};
			for (const CollisionInfo& info : p_collider->GetCollisionEvents()) {
				if (!info.IsHit) { continue; }
				entry["events"].push_back({ { "other_id", collider_id(info.OtherCollider) },
					{ "self_activation", info.SelfActivationId }, { "other_activation", info.AttackActivationId },
					{ "amount", info.AttackAmount }, { "contact", point(info.ContactPoint) } });
			}
			if (p_collider->GetShapeType() == ColliderBase::eShapeType::Capsule) {
				const CapsuleCollider* p_capsule = static_cast<const CapsuleCollider*>(p_collider);
				DirectX::XMFLOAT3 start{}, end{};
				DirectX::XMVECTOR a{}, b{};
				p_capsule->GetSegment(a, b);
				DirectX::XMStoreFloat3(&start, a);
				DirectX::XMStoreFloat3(&end, b);
				entry["start"] = point(start);
				entry["end"] = point(end);
				entry["radius"] = p_capsule->GetRadius();
				entry["vertical_sweep"] = p_capsule->IsVerticalSweepActive();
				if (p_capsule->IsVerticalSweepActive()) {
					const CapsuleCollider::Pose begin = p_capsule->GetMotionStart();
					entry["sweep_begin"] = { { "center", point(begin.Center) }, { "radius", begin.Radius }, { "height", begin.Height } };
				}
				entry["has_trace"] = p_capsule->IsSampledTraceSet();
				entry["trace_pending"] = p_capsule->IsSampledTracePending();
				entry["trace"] = nlohmann::json::array();
				for (const CapsuleCollider::SegmentSample& sample : p_capsule->GetSampledTrace()) {
					entry["trace"].push_back({ { "start", point(sample.Start) }, { "end", point(sample.End) },
						{ "radius", sample.Radius }, { "fraction", sample.FrameFraction }, { "activation", sample.SourceActivationId },
						{ "sphere_sweep", sample.SweepSphereFromPrevious } });
				}
			}
			snapshot["colliders"].push_back(std::move(entry));
		}
		std::ofstream output = OpenOutput(m_Directory / "collision_geometry.jsonl", std::ios::app);
		output << snapshot.dump() << '\n';
		output.close();
		if (!output) { throw std::runtime_error("Fixed QA collision record failed"); }
	}

	void UpdateFixedQa()
	{
		if (!m_FixedQaError.empty()) { return; }
		GameView::OpenRef() = true;
		GameView::Draw();
		VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
		if (!p_pad) { throw std::runtime_error("Fixed QA requires VirtualPad"); }
		if (!m_Ready) {
			p_pad->SetReplayInput(VirtualPad::eGameAction::None, {});
			m_Main.Update();
			++m_FixedQaWarmupSteps;
			Player* p_player = ServiceLocator::Get<Player>();
			Boss* p_boss = ServiceLocator::Get<Boss>();
			if (p_player && p_boss && p_player->GetCurrentAnimationSeconds() > 0.0f && p_boss->GetCurrentAnimationSeconds() > 0.0f) {
				m_Ready = true;
			}
			return;
		}
		if (!m_FixedQaPending || m_FixedQaExecuted) { throw std::runtime_error("Fixed QA step was not queued exactly once"); }
		if (m_Frame == 0) { ApplyFixedQaInitialConditions(); }
		if (m_FixedQaSideView && m_Frame == 0) {
			CameraManager* p_cameras = ServiceLocator::Get<CameraManager>();
			ThirdPersonCamera* p_camera = p_cameras ? dynamic_cast<ThirdPersonCamera*>(p_cameras->Find("Third")) : nullptr;
			if (!p_camera) { throw std::runtime_error("Fixed QA side view requires ThirdPersonCamera"); }
			p_cameras->SetActive("Third");
			p_camera->SetOrbitSpeed(0.0f);
			p_camera->SetDistance(m_FixedQaFeetView ? 2.8f : (m_FixedQaReverseView ? 8.5f : 6.0f));
			p_camera->SetLookOffset({ 0.0f, m_FixedQaFeetView ? 0.45f : 1.0f, 0.0f });
			p_camera->SetPitch(m_FixedQaFeetView ? 0.25f : 0.12f);
			p_camera->SetYaw(m_FixedQaFeetView ? DirectX::XM_PIDIV4 : (m_FixedQaReverseView ? -DirectX::XM_PIDIV2 : DirectX::XM_PIDIV2));
		}
		p_pad->SetReplayInput(m_FixedQaHeld, m_FixedQaMove, m_FixedQaExtraHeld);
		m_FixedQaDownMask = m_FixedQaPressMask = m_FixedQaUpMask = 0;
		for (int action = 1; action <= 10; ++action) {
			const VirtualPad::eGameAction current = static_cast<VirtualPad::eGameAction>(action);
			const unsigned int bit = 1u << action;
			if (p_pad->IsActionDown(current)) { m_FixedQaDownMask |= bit; }
			if (p_pad->IsActionPress(current)) { m_FixedQaPressMask |= bit; }
			if (p_pad->IsActionUp(current)) { m_FixedQaUpMask |= bit; }
		}
		m_Held = m_FixedQaHeld;
		m_Move = m_FixedQaMove;
		m_RecordElapsed = static_cast<double>(m_Frame + 1u) / m_FixedQaHz;
		m_RecordSimDt = GameTime::GetDeltaTime();
		m_Rendered = false;
		m_Main.Update();
		m_FixedQaExecuted = true;
	}
#endif
	struct TitleSnapshot
	{
		int                     Selected;
		bool                    TransitionPending;
		VirtualPad::eGameAction Held;
		float                   AxisY;
		bool                    HasPlayer;
		bool                    HasBoss;

		TitleSnapshot() noexcept
			: Selected          { 0 }
			, TransitionPending { false }
			, Held              { VirtualPad::eGameAction::None }
			, AxisY             { 0.0f }
			, HasPlayer         { false }
			, HasBoss           { false }
		{}
	};
	struct RetrySnapshot
	{
		unsigned int            Frame;
		double                  Elapsed;
		bool                    Ready;
		int                     PlayerState;
		int                     BossState;
		int                     Combo;
		float                   PlayerClip;
		float                   BossClip;
		float                   PlayerHp;
		float                   PlayerMaxHp;
		float                   BossHp;
		float                   BossMaxHp;
		float                   Ult;
		float                   MaxUlt;
		float                   SimDt;
		float                   TimeScale;
		bool                    Paused;
		bool                    Rewind;
		DirectX::XMFLOAT3       PlayerPosition;
		DirectX::XMFLOAT3       BossPosition;
		DirectX::XMFLOAT2       Move;
		VirtualPad::eGameAction Held;

		RetrySnapshot() noexcept
			: Frame          { 0 }
			, Elapsed        { 0.0 }
			, Ready          { false }
			, PlayerState    { 0 }
			, BossState      { 0 }
			, Combo          { 0 }
			, PlayerClip     { 0.0f }
			, BossClip       { 0.0f }
			, PlayerHp       { 0.0f }
			, PlayerMaxHp    { 0.0f }
			, BossHp         { 0.0f }
			, BossMaxHp      { 0.0f }
			, Ult            { 0.0f }
			, MaxUlt         { 0.0f }
			, SimDt          { 0.0f }
			, TimeScale      { 0.0f }
			, Paused         { false }
			, Rewind         { false }
			, PlayerPosition {}
			, BossPosition   {}
			, Move           {}
			, Held           { VirtualPad::eGameAction::None }
		{}
	};
	struct RetryObserver
	{
		std::filesystem::path                 Directory;
		std::filesystem::path                 RootDirectory;
		std::chrono::steady_clock::time_point Start;
		RetrySnapshot                         Snapshot;
		DirectX::XMFLOAT2                     Move;
		unsigned int                          Frames;
		unsigned int                          ReadyFrames;
		bool                                  Pending;
		bool                                  Active;
		bool                                  Finished;
		bool                                  Rendered;
		bool                                  NoHistory;
		bool                                  BothDefeat;
		bool                                  NaturalDefeat;
		bool                                  VictoryReturn;
		bool                                  AwaitTitle;
		bool                                  TitleActive;
		bool                                  TitleRendered;
		bool                                  VictoryTitleEnd;
		bool                                  VictoryNaturalHit;
		bool                                  RepeatDefeat;
		bool                                  RepeatCombat;
		bool                                  RepeatSecondPost;
		bool                                  RepeatDamageObserved;
		bool                                  RepeatContinueSent;
		bool                                  RepeatApproachComplete;
		bool                                  RepeatPreviousAfterActive;
		bool                                  RepeatRenderedRewind;
		float                                 RepeatPreviousHp;
		unsigned int                          RepeatRewindFrames;
		std::chrono::steady_clock::time_point RepeatDeathTime;
		std::chrono::steady_clock::time_point RepeatContinueTime;
		std::chrono::steady_clock::time_point TitleStart;
		TitleSnapshot                         TitleSample;
		unsigned int                          TitleFrames;
		unsigned int                          TitleDrawFrames;
		double                                TitleElapsed;
		VirtualPad::eGameAction               TitleHeld;
		float                                 TitleAxisY;

		RetryObserver() noexcept
			: Directory                 {}
			, RootDirectory             {}
			, Start                     {}
			, Snapshot                  {}
			, Move                      {}
			, Frames                    { 0 }
			, ReadyFrames               { 0 }
			, Pending                   { false }
			, Active                    { false }
			, Finished                  { false }
			, Rendered                  { false }
			, NoHistory                 { false }
			, BothDefeat                { false }
			, NaturalDefeat             { false }
			, VictoryReturn             { false }
			, AwaitTitle                { false }
			, TitleActive               { false }
			, TitleRendered             { false }
			, VictoryTitleEnd           { false }
			, VictoryNaturalHit         { false }
			, RepeatDefeat              { false }
			, RepeatCombat              { false }
			, RepeatSecondPost          { false }
			, RepeatDamageObserved      { false }
			, RepeatContinueSent        { false }
			, RepeatApproachComplete    { false }
			, RepeatPreviousAfterActive { false }
			, RepeatRenderedRewind      { false }
			, RepeatPreviousHp          { 0.0f }
			, RepeatRewindFrames        { 0 }
			, RepeatDeathTime           {}
			, RepeatContinueTime        {}
			, TitleStart                {}
			, TitleSample               {}
			, TitleFrames               { 0 }
			, TitleDrawFrames           { 0 }
			, TitleElapsed              { 0.0 }
			, TitleHeld                 { VirtualPad::eGameAction::None }
			, TitleAxisY                { 0.0f }
		{}
	};
	static void WriteTitleSnapshot(const RetryObserver& Observer)
	{
		const TitleSnapshot& snapshot = Observer.TitleSample;
		std::ofstream states = OpenOutput(Observer.Directory / "title" / "states.csv", std::ios::app);
		states << std::setprecision(9) << Observer.TitleFrames << ',' << Observer.TitleElapsed << ',' << snapshot.Selected
			<< ',' << snapshot.TransitionPending << ',' << static_cast<int>(snapshot.Held) << ',' << snapshot.AxisY
			<< ',' << snapshot.HasPlayer << ',' << snapshot.HasBoss << '\n';
		states.close();
	}
	static void FailTitleEndObservation(const char* Message) noexcept
	{
		RetryObserver& observer = RetryObservation();
		observer.Finished = true;
		observer.TitleActive = observer.AwaitTitle = observer.Pending = observer.Active = false;
		try { WriteText(observer.Directory / "result.txt", std::string{ "failed: " } + Message + "\n"); }
		catch (...) {}
	}
	static void FinishTitleEndObservation()
	{
		RetryObserver& observer = RetryObservation();
		const TitleSnapshot& snapshot = observer.TitleSample;
		// 最終フレームは命令記録中なので、CPUの行だけを残す.
		WriteTitleSnapshot(observer);
		++observer.TitleFrames;
		observer.TitleRendered = false;
		const bool observed = observer.TitleFrames == 13 && observer.TitleDrawFrames == 13 && snapshot.Selected == 1 &&
			snapshot.TransitionPending && snapshot.Held == VirtualPad::eGameAction::Cancel && snapshot.AxisY == 0.0f &&
			!snapshot.HasPlayer && !snapshot.HasBoss &&
			std::chrono::steady_clock::now() - observer.TitleStart < std::chrono::seconds(10);
		std::ofstream result = OpenOutput(observer.Directory / "title" / "exit_result.json");
		result << "{\n  \"observed\": " << (observed ? "true" : "false")
			<< ",\n  \"real_root_title_scene\": true,\n  \"rows\": " << observer.TitleFrames
			<< ",\n  \"images\": " << observer.TitleFrames - 1
			<< ",\n  \"fixture\": \"" << (observer.VictoryNaturalHit ? "natural_hit earned gauge" : "charged_hit fixture")
			<< " -> actual root Title -> END\",\n  \"scope\": \"CPU END request observed; final GPU frame not captured; natural exit requires runner validation\"\n}\n";
		result.close();
		WriteText(observer.Directory / "result.txt", observed ? "success: actual Title END requested\n" : "failed: Title END CPU observation mismatch\n");
		observer.Finished = true;
		observer.TitleActive = false;
	}
	static bool ObserveTitleBeforeUpdate(SceneBase* pScene, bool SceneLoaded)
	{
		RetryObserver& observer = RetryObservation();
		bool title_loaded = false;
		if (observer.AwaitTitle) {
			if (!SceneLoaded || !dynamic_cast<TitleScene*>(pScene)) {
				throw std::runtime_error("Victory return requires newly created root TitleScene");
			}
			observer.AwaitTitle = false;
			observer.TitleActive = true;
			observer.TitleStart = std::chrono::steady_clock::now();
			title_loaded = true;
			std::filesystem::create_directory(observer.Directory / "title");
			WriteText(observer.Directory / "title" / "states.csv", "frame,elapsed,selected,transition_pending,held,axis_y,has_player,has_boss\n");
			WriteText(observer.Directory / "title" / "captures.csv", "frame,elapsed,filename\n");
		}
		if (observer.TitleRendered) {
			const TitleSnapshot& snapshot = observer.TitleSample;
			WriteTitleSnapshot(observer);
			CaptureAt(observer.Directory / "title", observer.TitleFrames, observer.TitleElapsed);
			const int expected_selected = observer.TitleFrames >= 3 && (observer.VictoryTitleEnd || observer.TitleFrames < 7) ? 1 : 0;
			if (snapshot.Selected != expected_selected || snapshot.TransitionPending != (observer.TitleFrames == 12) ||
				snapshot.HasPlayer || snapshot.HasBoss) { throw std::runtime_error("Title selection/release guard or actor services mismatch"); }
			observer.TitleRendered = false;
			++observer.TitleFrames;
		}
		if (std::chrono::steady_clock::now() - observer.TitleStart >= std::chrono::seconds(10) || observer.TitleDrawFrames >= 60) {
			throw std::runtime_error("Victory return Title timeout");
		}
		if (!title_loaded && SceneLoaded && dynamic_cast<MainScene*>(pScene)) {
			if (observer.TitleFrames != 13 || !observer.TitleSample.TransitionPending) {
				throw std::runtime_error("MainScene loaded before observed Title START");
			}
			observer.TitleActive = false;
			observer.Pending = true;
			return false;
		}
		if (!dynamic_cast<TitleScene*>(pScene) || (!title_loaded && SceneLoaded)) {
			throw std::runtime_error("Unexpected scene during Title observation");
		}
		observer.TitleElapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - observer.TitleStart).count();
		observer.TitleHeld = observer.TitleFrames <= 1 || observer.TitleFrames == 12 ? VirtualPad::eGameAction::Cancel : VirtualPad::eGameAction::None;
		observer.TitleAxisY = observer.TitleFrames == 3 ? -1.0f : (!observer.VictoryTitleEnd && observer.TitleFrames == 7 ? 1.0f : 0.0f);
		VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
		if (!p_pad) { throw std::runtime_error("Title observation requires VirtualPad"); }
		p_pad->SetReplayInput(observer.TitleHeld, { 0.0f, observer.TitleAxisY });
		return true;
	}
	static RetryObserver& RetryObservation()
	{
		static RetryObserver observer;
		return observer;
	}
	static void BeginRepeatDefeat()
	{
		RetryObserver& observer = RetryObservation();
		observer.RepeatCombat = true;
		observer.RepeatApproachComplete = false;
		observer.Rendered = false;
		observer.Frames = observer.ReadyFrames = 0;
		observer.Move = {};
		observer.Start = std::chrono::steady_clock::now();
		observer.RepeatPreviousHp = ReadRetrySnapshot(observer).PlayerHp;
		std::filesystem::create_directory(observer.RootDirectory / "repeat_defeat");
		WriteText(observer.RootDirectory / "repeat_defeat" / "control.txt",
			"hp=unchanged\nai=unchanged\nactor_mutation=none\nstarting_position=continued_from_post_retry\ninput=approach_until_aggro_then_neutral_until_continue\n");
		WriteText(observer.RootDirectory / "repeat_defeat" / "states.csv", RetryCsvHeader());
		WriteText(observer.RootDirectory / "repeat_defeat" / "captures.csv", "frame,elapsed,filename\n");
		WriteText(observer.RootDirectory / "repeat_defeat" / "rewind_render.csv", "frame,active_after_draw,rendered_rewind\n");
	}
	static bool ObserveRepeatDefeatBeforeUpdate(SceneBase* pScene, bool SceneLoaded)
	{
		RetryObserver& observer = RetryObservation();
		const auto now = std::chrono::steady_clock::now();
		const std::filesystem::path directory = observer.RootDirectory / "repeat_defeat";
		if (observer.Rendered) {
			const RetrySnapshot& snapshot = observer.Snapshot;
			std::ofstream states = OpenOutput(directory / "states.csv", std::ios::app);
			WriteRetrySnapshot(states, snapshot);
			states.close();
			std::ofstream rewind = OpenOutput(directory / "rewind_render.csv", std::ios::app);
			rewind << snapshot.Frame << ',' << snapshot.Rewind << ',' << observer.RepeatRenderedRewind << '\n';
			rewind.close();
			if (observer.RepeatRenderedRewind) { ++observer.RepeatRewindFrames; }
			const bool hp_changed = snapshot.PlayerHp != observer.RepeatPreviousHp;
			if (snapshot.PlayerHp < observer.RepeatPreviousHp) { observer.RepeatDamageObserved = true; }
			if (snapshot.PlayerHp <= 0.0f && observer.RepeatDeathTime == std::chrono::steady_clock::time_point{}) {
				if (snapshot.Elapsed >= 40.0) { throw std::runtime_error("Repeat natural defeat timeout"); }
				if (!observer.RepeatDamageObserved) { throw std::runtime_error("Repeat defeat without observed HP decrease"); }
				observer.RepeatDeathTime = now;
				std::ostringstream death;
				death << std::setprecision(9) << "frame=" << snapshot.Frame << "\nelapsed=" << snapshot.Elapsed << "\nplayer_hp=" << snapshot.PlayerHp << '\n';
				WriteText(directory / "death.txt", death.str());
			}
			if (snapshot.Frame % 15u == 0u || hp_changed || snapshot.PlayerHp <= 0.0f || observer.RepeatRenderedRewind) {
				CaptureAt(directory, snapshot.Frame, snapshot.Elapsed);
			}
			observer.RepeatPreviousHp = snapshot.PlayerHp;
			observer.Rendered = false;
			++observer.Frames;
		}
		if (SceneLoaded) {
			if (!dynamic_cast<MainScene*>(pScene) || !observer.RepeatContinueSent || observer.RepeatRewindFrames != 45u ||
				now - observer.RepeatContinueTime >= std::chrono::seconds(50)) {
				throw std::runtime_error("Repeat handoff requires actual root MainScene after 45 rewind frames");
			}
			std::ofstream handoff = OpenOutput(directory / "handoff.json");
			handoff << "{\n  \"observed\": true,\n  \"real_root_main_scene\": true,\n  \"rewind_frames\": " << observer.RepeatRewindFrames << "\n}\n";
			handoff.close();
			observer.Directory = directory;
			observer.RepeatCombat = false;
			observer.RepeatPreviousAfterActive = observer.RepeatRenderedRewind = false;
			observer.RepeatSecondPost = true;
			observer.VictoryReturn = false;
			observer.NaturalDefeat = true;
			observer.Active = false;
			observer.Pending = true;
			observer.Frames = observer.ReadyFrames = 0;
			observer.Move = {};
			observer.Snapshot = RetrySnapshot{};
			return false;
		}
		if (!dynamic_cast<MainScene*>(pScene)) { throw std::runtime_error("Repeat combat lost root MainScene"); }
		if (observer.RepeatDeathTime == std::chrono::steady_clock::time_point{} && now - observer.Start >= std::chrono::seconds(40)) {
			throw std::runtime_error("Repeat natural defeat timeout");
		}
		if (observer.RepeatContinueSent && now - observer.RepeatContinueTime >= std::chrono::seconds(50)) {
			throw std::runtime_error("Repeat Continue handoff timeout");
		}
		VirtualPad::eGameAction held = VirtualPad::eGameAction::None;
		if (!observer.RepeatContinueSent && observer.RepeatDeathTime != std::chrono::steady_clock::time_point{} &&
			now - observer.RepeatDeathTime >= std::chrono::milliseconds(1500)) {
			held = VirtualPad::eGameAction::Cancel;
			observer.RepeatContinueSent = true;
			observer.RepeatContinueTime = now;
			std::ostringstream input;
			input << std::setprecision(9) << "frame=" << observer.Frames << "\nelapsed=" << std::chrono::duration<double>(now - observer.Start).count()
				<< "\nheld=" << static_cast<int>(held) << "\nnative=false\n";
			WriteText(directory / "input.txt", input.str());
		}
		VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
		if (!p_pad) { throw std::runtime_error("Repeat input service unavailable"); }
		DirectX::XMFLOAT2 move{};
		if (!observer.RepeatContinueSent && observer.RepeatDeathTime == std::chrono::steady_clock::time_point{} &&
			!observer.RepeatApproachComplete) {
			const Player* cp_player = ServiceLocator::Get<Player>();
			const Boss* cp_boss = ServiceLocator::Get<Boss>();
			if (!cp_player || !cp_boss) { throw std::runtime_error("Repeat approach actor service unavailable"); }
			const RetrySnapshot current = ReadRetrySnapshot(observer);
			// Runへの切替直後はclip時刻が0になる.
			const float player_duration = cp_player->GetCurrentAnimationDurationSeconds();
			const float boss_duration = cp_boss->GetCurrentAnimationDurationSeconds();
			if (std::isfinite(player_duration) && player_duration > 0.0f &&
				std::isfinite(boss_duration) && boss_duration > 0.0f && current.PlayerHp > 0.0f) {
				const float dx = current.BossPosition.x - current.PlayerPosition.x;
				const float dz = current.BossPosition.z - current.PlayerPosition.z;
				const float distance = std::hypot(dx, dz);
				const float aggro_range = cp_boss->GetAggroRange();
				const float run_speed = cp_player->GetRunMoveSpeed();
				const float delta_time = GameTime::GetDeltaTime();
				if (!std::isfinite(distance) || distance <= 0.0f || !std::isfinite(aggro_range) || aggro_range <= 0.0f ||
					!std::isfinite(run_speed) || run_speed <= 0.0f || !std::isfinite(delta_time) || delta_time < 0.0f) {
					throw std::runtime_error("Repeat approach invalid distance, range, speed or delta time");
				}
				const PlayerState::eID state = cp_player->GetCurrentStateID();
				if (distance <= aggro_range) { observer.RepeatApproachComplete = true; }
				else if ((state == PlayerState::eID::Idle || state == PlayerState::eID::Run) && delta_time > 0.0f) {
					CameraManager* p_cameras = ServiceLocator::Get<CameraManager>();
					CameraBase* p_camera = p_cameras ? p_cameras->GetActive() : nullptr;
					if (!p_camera) { throw std::runtime_error("Repeat approach camera missing"); }
					DirectX::XMFLOAT3 forward{}, right{};
					p_camera->GetMovementBasis(forward, right);
					const float f_length = std::sqrt(forward.x * forward.x + forward.z * forward.z);
					const float r_length = std::sqrt(right.x * right.x + right.z * right.z);
					if (!std::isfinite(f_length) || !std::isfinite(r_length) || f_length < 0.0001f || r_length < 0.0001f) {
						throw std::runtime_error("Repeat approach movement basis invalid");
					}
					const float dir_x = dx / distance;
					const float dir_z = dz / distance;
					move = { (dir_x * right.x + dir_z * right.z) / r_length, (dir_x * forward.x + dir_z * forward.z) / f_length };
					const float axis_length = std::hypot(move.x, move.y);
					if (!std::isfinite(axis_length) || axis_length < 0.0001f) { throw std::runtime_error("Repeat approach axis invalid"); }
					// 一度の移動でBossを通り越さないようにする.
					const float axis_limit = static_cast<float>((std::min)(1.0,
						(static_cast<double>(distance) - static_cast<double>(aggro_range) * 0.5) /
						(static_cast<double>(run_speed) * static_cast<double>(delta_time))));
					move.x = move.x / axis_length * axis_limit;
					move.y = move.y / axis_length * axis_limit;
				}
			}
		}
		p_pad->SetReplayInput(held, move);
		return true;
	}
	static const char* RetryCsvHeader() noexcept
	{
		return "frame,elapsed,actor_ready,player_state,boss_state,player_clip,boss_clip,player_hp,player_max_hp,boss_hp,boss_max_hp,ult,max_ult,combo,player_x,player_y,player_z,boss_x,boss_y,boss_z,input_x,input_y,held,simulation_dt,time_scale,paused,rewind_active\n";
	}
	static RetrySnapshot ReadRetrySnapshot(const RetryObserver& Observer)
	{
		Player* p_player = ServiceLocator::Get<Player>();
		Boss* p_boss = ServiceLocator::Get<Boss>();
		DirectX12* p_dx = ServiceLocator::Get<DirectX12>();
		if (!p_player || !p_boss || !p_dx) { throw std::runtime_error("Retry actor or DirectX service unavailable"); }
		RetrySnapshot snapshot{};
		snapshot.Frame = Observer.Frames;
		snapshot.Elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - Observer.Start).count();
		snapshot.PlayerClip = p_player->GetCurrentAnimationSeconds();
		snapshot.BossClip = p_boss->GetCurrentAnimationSeconds();
		snapshot.Ready = snapshot.PlayerClip > 0.0f && snapshot.BossClip > 0.0f;
		snapshot.PlayerState = static_cast<int>(p_player->GetCurrentStateID());
		snapshot.BossState = static_cast<int>(p_boss->GetCurrentStateID());
		snapshot.PlayerHp = p_player->GetHealth().GetHP();
		snapshot.PlayerMaxHp = p_player->GetHealth().GetMaxHP();
		snapshot.BossHp = p_boss->GetHealth().GetHP();
		snapshot.BossMaxHp = p_boss->GetHealth().GetMaxHP();
		snapshot.Ult = p_player->GetCurrentUltValue();
		snapshot.MaxUlt = p_player->GetMaxUltValue();
		snapshot.Combo = p_player->GetCombo();
		snapshot.PlayerPosition = p_player->GetPosition();
		snapshot.BossPosition = p_boss->GetPosition();
		snapshot.Move = Observer.Move;
		if (Observer.RepeatCombat) {
			VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>();
			if (!p_pad) { throw std::runtime_error("Repeat snapshot lost VirtualPad"); }
			snapshot.Move = p_pad->GetAxisInput(VirtualPad::eGameAxisAction::Move);
			snapshot.Held = p_pad->IsActionPress(VirtualPad::eGameAction::Cancel) ? VirtualPad::eGameAction::Cancel : VirtualPad::eGameAction::None;
		}
		snapshot.SimDt = GameTime::GetDeltaTime();
		snapshot.TimeScale = GameTime::GetTimeScale();
		snapshot.Paused = GameTime::IsPaused();
		snapshot.Rewind = p_dx->IsRewindActive();
		const float values[] = { snapshot.PlayerClip, snapshot.BossClip, snapshot.PlayerHp, snapshot.PlayerMaxHp,
			snapshot.BossHp, snapshot.BossMaxHp, snapshot.Ult, snapshot.MaxUlt, snapshot.SimDt, snapshot.TimeScale,
			snapshot.PlayerPosition.x, snapshot.PlayerPosition.y, snapshot.PlayerPosition.z,
			snapshot.BossPosition.x, snapshot.BossPosition.y, snapshot.BossPosition.z };
		for (float value : values) {
			if (!std::isfinite(value)) { throw std::runtime_error("Retry snapshot contains non-finite data"); }
		}
		return snapshot;
	}
	static void WriteRetrySnapshot(std::ostream& Output, const RetrySnapshot& Snapshot)
	{
		Output << std::setprecision(9) << Snapshot.Frame << ',' << Snapshot.Elapsed << ',' << Snapshot.Ready
			<< ',' << Snapshot.PlayerState << ',' << Snapshot.BossState << ',' << Snapshot.PlayerClip << ',' << Snapshot.BossClip
			<< ',' << Snapshot.PlayerHp << ',' << Snapshot.PlayerMaxHp << ',' << Snapshot.BossHp << ',' << Snapshot.BossMaxHp
			<< ',' << Snapshot.Ult << ',' << Snapshot.MaxUlt << ',' << Snapshot.Combo
			<< ',' << Snapshot.PlayerPosition.x << ',' << Snapshot.PlayerPosition.y << ',' << Snapshot.PlayerPosition.z
			<< ',' << Snapshot.BossPosition.x << ',' << Snapshot.BossPosition.y << ',' << Snapshot.BossPosition.z
			<< ',' << Snapshot.Move.x << ',' << Snapshot.Move.y << ',' << static_cast<int>(Snapshot.Held)
			<< ',' << Snapshot.SimDt << ',' << Snapshot.TimeScale << ',' << Snapshot.Paused << ',' << Snapshot.Rewind << '\n';
	}
	static bool FinishRetryObservation(bool Observed, const char* Message, bool Stop = true) noexcept
	{
		RetryObserver& observer = RetryObservation();
		if (Stop) {
			observer.Active = observer.Pending = observer.AwaitTitle = observer.TitleActive = false;
			observer.Finished = true;
			if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) { p_pad->ClearReplayInput(); }
		}
		bool saved = false;
		try {
			if (!observer.RepeatCombat) {
				std::ofstream result = OpenOutput(observer.Directory / "post_retry" / "result.json");
				result << "{\n  \"observed\": " << (Observed ? "true" : "false")
					<< ",\n  \"frames\": " << observer.Frames << ",\n  \"ready_frames\": " << observer.ReadyFrames
					<< ",\n  \"real_root_main_scene\": " << (observer.Start != std::chrono::steady_clock::time_point{} ? "true" : "false")
					<< ",\n  \"fixture\": \"" << (observer.VictoryReturn ? (observer.VictoryNaturalHit ? "natural_hit earned gauge -> actual root Title -> START" : "charged_hit fixture -> actual root Title -> START") : (observer.BothDefeat ? "both_defeat" : "player_defeat"))
					<< (observer.VictoryReturn ? "" : (observer.NaturalDefeat ? ": actual Boss damage, neutral input" : ": SetHealth(0), ChargeUltByRatio(.25)"))
					<< "\",\n  \"no_history\": " << (observer.NoHistory ? "true" : "false")
					<< ",\n  \"unverified\": \"independent HP/gauge/pixel/input validation; full game regression\"\n}\n";
				result.close();
				saved = true;
			}
			if (observer.RepeatDefeat && observer.RepeatSecondPost && Observed && saved) {
				WriteText(observer.Directory / "result.json",
					"{\n  \"observed\": true,\n  \"result_cycles\": 2,\n  \"fixture\": \"first charged_hit fixture; second actual Boss damage\",\n  \"unverified\": \"independent HP/input/rewind/pixel validation\"\n}\n");
			}
		}
		catch (...) { saved = false; }
		if (!Stop) { return Observed && saved; }
		try {
			const std::filesystem::path& root = observer.RepeatDefeat ? observer.RootDirectory : observer.Directory;
			WriteText(root / "result.txt", observer.RepeatDefeat && Observed && saved ?
				"success: repeated victory and defeat observed\n" : std::string{ Observed && saved ? "success: " : "failed: " } + Message + "\n");
		}
		catch (...) { saved = false; }
		PostQuitMessage(Observed && saved ? 0 : 1);
		return Observed && saved;
	}

	struct UpdateSample
	{
		std::chrono::steady_clock::time_point Start;
		unsigned int                          ReplayFrame;
		int                                   RecordedFrame;
		bool                                  Ready;
		double                                RecordMs;
		double                                MainMs;
		double                                LateMs;
		double                                UpdateMs;
		double                                SceneMs;
		double                                RecordCpuMs;
		double                                RecordCycles;
		double                                RecordFaults;
		double                                RecordReadOps;
		double                                RecordWriteOps;
		double                                RecordReadBytes;
		double                                RecordWriteBytes;
		double                                RecordSamplerMs;
		double                                MainCpuMs;
		double                                MainCycles;
		double                                MainFaults;
		double                                MainReadOps;
		double                                MainWriteOps;
		double                                MainReadBytes;
		double                                MainWriteBytes;
		double                                MainSamplerMs;
		unsigned int                          RecordValid;
		unsigned int                          MainValid;

		UpdateSample() noexcept
			: Start            {}
			, ReplayFrame      { 0 }
			, RecordedFrame    { -1 }
			, Ready            { false }
			, RecordMs         { -1.0 }
			, MainMs           { -1.0 }
			, LateMs           { -1.0 }
			, UpdateMs         { -1.0 }
			, SceneMs          { -1.0 }
			, RecordCpuMs      { -1.0 }
			, RecordCycles     { -1.0 }
			, RecordFaults     { -1.0 }
			, RecordReadOps    { -1.0 }
			, RecordWriteOps   { -1.0 }
			, RecordReadBytes  { -1.0 }
			, RecordWriteBytes { -1.0 }
			, RecordSamplerMs  { -1.0 }
			, MainCpuMs        { -1.0 }
			, MainCycles       { -1.0 }
			, MainFaults       { -1.0 }
			, MainReadOps      { -1.0 }
			, MainWriteOps     { -1.0 }
			, MainReadBytes    { -1.0 }
			, MainWriteBytes   { -1.0 }
			, MainSamplerMs    { -1.0 }
			, RecordValid      { 0 }
			, MainValid        { 0 }
		{}
	};
	struct CounterSnapshot
	{
		FILETIME     Kernel;
		FILETIME     User;
		ULONG64      Cycles;
		DWORD        Faults;
		IO_COUNTERS  Io;
		unsigned int Valid;

		CounterSnapshot() noexcept
			: Kernel {}
			, User   {}
			, Cycles { 0 }
			, Faults { 0 }
			, Io     {}
			, Valid  { 0 }
		{}
	};
	static constexpr std::size_t UPDATE_SAMPLE_LIMIT = 8192;

	static double SplitMilliseconds(std::chrono::steady_clock::time_point Start)
	{
		return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - Start).count();
	}

	static CounterSnapshot ReadCounters()
	{
		CounterSnapshot value{};
		FILETIME creation{}, exit{};
		if (GetThreadTimes(GetCurrentThread(), &creation, &exit, &value.Kernel, &value.User)) { value.Valid |= 1u; }
		if (QueryThreadCycleTime(GetCurrentThread(), &value.Cycles)) { value.Valid |= 2u; }
		PROCESS_MEMORY_COUNTERS memory{};
		memory.cb = sizeof(memory);
		if (K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory))) { value.Faults = memory.PageFaultCount; value.Valid |= 4u; }
		if (GetProcessIoCounters(GetCurrentProcess(), &value.Io)) { value.Valid |= 8u; }
		return value;
	}

	static unsigned long long FileTimeValue(const FILETIME& value)
	{
		return (static_cast<unsigned long long>(value.dwHighDateTime) << 32) | value.dwLowDateTime;
	}

	void StoreCounterDelta(UpdateSample& sample, bool record, const CounterSnapshot& before, std::chrono::steady_clock::time_point sampler_start, std::chrono::steady_clock::time_point wall_start, std::chrono::steady_clock::time_point wall_end)
	{
		const CounterSnapshot after = ReadCounters();
		const auto sampler_end = std::chrono::steady_clock::now();
		const double sampler_ms = std::chrono::duration<double, std::milli>((wall_start - sampler_start) + (sampler_end - wall_end)).count();
		const unsigned int valid = before.Valid & after.Valid;
		unsigned int& status = record ? sample.RecordValid : sample.MainValid;
		double fields[7]{ -1.0, -1.0, -1.0, -1.0, -1.0, -1.0, -1.0 };
		status = 0;
		if ((valid & 1u) && FileTimeValue(after.Kernel) >= FileTimeValue(before.Kernel) && FileTimeValue(after.User) >= FileTimeValue(before.User)) {
			fields[0] = (static_cast<double>(FileTimeValue(after.Kernel) - FileTimeValue(before.Kernel)) +
				static_cast<double>(FileTimeValue(after.User) - FileTimeValue(before.User))) / 10000.0;
			status |= 1u;
		}
		if ((valid & 2u) && after.Cycles >= before.Cycles) { fields[1] = static_cast<double>(after.Cycles - before.Cycles); status |= 2u; }
		if ((valid & 4u) && after.Faults >= before.Faults) { fields[2] = static_cast<double>(after.Faults - before.Faults); status |= 4u; }
		if ((valid & 8u) && after.Io.ReadOperationCount >= before.Io.ReadOperationCount && after.Io.WriteOperationCount >= before.Io.WriteOperationCount && after.Io.ReadTransferCount >= before.Io.ReadTransferCount && after.Io.WriteTransferCount >= before.Io.WriteTransferCount) {
			fields[3] = static_cast<double>(after.Io.ReadOperationCount - before.Io.ReadOperationCount); fields[4] = static_cast<double>(after.Io.WriteOperationCount - before.Io.WriteOperationCount);
			fields[5] = static_cast<double>(after.Io.ReadTransferCount - before.Io.ReadTransferCount); fields[6] = static_cast<double>(after.Io.WriteTransferCount - before.Io.WriteTransferCount);
			status |= 8u;
		}
		if (record) {
			sample.RecordCpuMs = fields[0]; sample.RecordCycles = fields[1]; sample.RecordFaults = fields[2]; sample.RecordReadOps = fields[3]; sample.RecordWriteOps = fields[4]; sample.RecordReadBytes = fields[5]; sample.RecordWriteBytes = fields[6]; sample.RecordSamplerMs = sampler_ms;
		}
		else {
			sample.MainCpuMs = fields[0]; sample.MainCycles = fields[1]; sample.MainFaults = fields[2]; sample.MainReadOps = fields[3]; sample.MainWriteOps = fields[4]; sample.MainReadBytes = fields[5]; sample.MainWriteBytes = fields[6]; sample.MainSamplerMs = sampler_ms;
		}
	}

	void FlushUpdateSplit()
	{
		// 計測用CSV自体のI/Oは、通常フレームを測り終えてから行う。
		std::ofstream output = OpenOutput(m_Directory / "update_split.csv");
		output << "update_ordinal,replay_frame,recorded_frame,ready,exit_only,start_ns,record_ms,main_update_ms,main_late_ms,replay_update_ms,scene_span_ms,record_cpu_ms,record_cycles,record_page_fault_delta,record_read_ops,record_write_ops,record_read_bytes,record_write_bytes,record_counter_valid,record_sampler_ms,main_cpu_ms,main_cycles,main_page_fault_delta,main_read_ops,main_write_ops,main_read_bytes,main_write_bytes,main_counter_valid,main_sampler_ms\n";
		std::size_t ordinal = 0;
		for (const UpdateSample& sample : m_UpdateSamples) {
			output << std::setprecision(12) << ++ordinal << ',' << sample.ReplayFrame << ',' << sample.RecordedFrame
				<< ',' << sample.Ready << ',' << (sample.MainMs < 0.0) << ','
				<< std::chrono::duration_cast<std::chrono::nanoseconds>(sample.Start.time_since_epoch()).count()
				<< ',' << sample.RecordMs << ',' << sample.MainMs << ',' << sample.LateMs << ','
				<< sample.UpdateMs << ',' << sample.SceneMs << ','
				<< sample.RecordCpuMs << ',' << sample.RecordCycles << ',' << sample.RecordFaults << ',' << sample.RecordReadOps << ',' << sample.RecordWriteOps << ',' << sample.RecordReadBytes << ',' << sample.RecordWriteBytes << ',' << sample.RecordValid << ',' << sample.RecordSamplerMs << ','
				<< sample.MainCpuMs << ',' << sample.MainCycles << ',' << sample.MainFaults << ',' << sample.MainReadOps << ',' << sample.MainWriteOps << ',' << sample.MainReadBytes << ',' << sample.MainWriteBytes << ',' << sample.MainValid << ',' << sample.MainSamplerMs << '\n';
		}
		output.close();
	}

	static bool ReadUpdateSplit()
	{
		char value[8]{};
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_UPDATE_SPLIT", value, sizeof(value));
		if (length == 0 || (length == 1 && value[0] == '0')) { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		throw std::runtime_error("Replay update split flag must be 0 or 1");
	}

	static bool ReadCpuSplit()
	{
		char value[8]{};
		SetLastError(ERROR_SUCCESS);
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_CPU_SPLIT", value, sizeof(value));
		if (length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { return false; }
		if (length == 1 && value[0] == '0') { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		throw std::runtime_error("Replay CPU split flag must be 0 or 1");
	}

	enum class eParryContact { None, Control, Parry, Dodge };

	enum class eContactAttack { Attack, Attack2, Beam, Jump, Spin, MoveContinue, Shout, JumpOnly, Throwing };

	enum class eFinisher
	{
		None,
		ChargedHit,
		EmptyHit,
		ChargedMiss,
		NaturalHit,
		Interrupted
	};

	enum class eReplayOutcome
	{
		None,
		BossDefeat,
		PlayerDefeat,
		BothDefeat
	};

	static std::ofstream OpenOutput(const std::filesystem::path& Path, std::ios::openmode Mode = std::ios::out)
	{
		std::ofstream output;
		output.exceptions(std::ios::failbit | std::ios::badbit);
		output.open(Path, Mode);
		return output;
	}
	static void WriteText(const std::filesystem::path& Path, const std::string& Text)
	{
		std::ofstream output = OpenOutput(Path);
		output << Text;
		output.close();
	}
	static bool ReadCloseup()
	{
		char value_buffer[8] = {};
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_CLOSEUP", value_buffer, static_cast<DWORD>(sizeof(value_buffer)));
		if (length == 0) { return false; }
		if (length >= static_cast<DWORD>(sizeof(value_buffer))) { throw std::runtime_error("Replay closeup flag is too long"); }
		const std::string value{ value_buffer, length };
		if (value == "1") { return true; }
		if (value == "0") { return false; }
		throw std::runtime_error("Replay closeup flag must be 0 or 1");
	}
	static eParryContact ReadParryContact()
	{
		char value[16] = {};
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_PARRY_CONTACT", value, sizeof(value));
		if (length == 0) { return eParryContact::None; }
		if (length >= sizeof(value)) { throw std::runtime_error("Replay contact mode is too long"); }
		const std::string mode{ value, length };
		if (mode == "none") { return eParryContact::None; }
		if (mode == "control") { return eParryContact::Control; }
		if (mode == "parry") { return eParryContact::Parry; }
		if (mode == "dodge") { return eParryContact::Dodge; }
		throw std::runtime_error("Unknown replay contact mode");
	}
	static eFinisher ReadFinisher()
	{
		char value_buffer[16] = {};
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_FINISHER", value_buffer, sizeof(value_buffer));
		if (length == 0) { return eFinisher::None; }
		if (length >= sizeof(value_buffer)) { throw std::runtime_error("Replay finisher mode is too long"); }
		const std::string value{ value_buffer, length };
		if (value == "none") { return eFinisher::None; }
		if (value == "charged_hit") { return eFinisher::ChargedHit; }
		if (value == "empty_hit") { return eFinisher::EmptyHit; }
		if (value == "charged_miss") { return eFinisher::ChargedMiss; }
		if (value == "natural_hit") { return eFinisher::NaturalHit; }
		if (value == "interrupted") { return eFinisher::Interrupted; }
		throw std::runtime_error("Unknown replay finisher mode");
	}
	static bool ReadFinisherVfxTwoView()
	{
		char value[8]{};
		SetLastError(ERROR_SUCCESS);
		const DWORD length = GetEnvironmentVariableA("SENZAN_FINISHER_VFX_TWO_VIEW", value, sizeof(value));
		if (length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { return false; }
		if (length != 1 || value[0] != '1') { throw std::runtime_error("Finisher VFX two-view flag must be 1 or unset"); }
#if _DEBUG
		return true;
#else
		throw std::runtime_error("Finisher VFX two-view is Debug-only");
#endif
	}
	static bool ReadNaturalDefenseChain()
	{
		char value[8]{};
		SetLastError(ERROR_SUCCESS);
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_NATURAL_DEFENSE_CHAIN",value,sizeof(value));
		if (length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		throw std::runtime_error("NaturalDefenseChain flag must be 1 or unset");
	}
	static std::string ReadFinisherClear()
	{
		char text[16]{};
		SetLastError(ERROR_SUCCESS);
		const DWORD length = GetEnvironmentVariableA("SENZAN_FINISHER_CLEAR", text, sizeof(text));
		if (length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { return {}; }
		if (length == 0 || length >= sizeof(text)) { throw std::runtime_error("Finisher clear mode must be playing or completed"); }
		const std::string value{ text,length };
		if (value != "playing" && value != "completed") { throw std::runtime_error("Finisher clear mode must be playing or completed"); }
#if _DEBUG
		return value;
#else
		throw std::runtime_error("Finisher clear is Debug-only");
#endif
	}
	static std::string ReadInitialCamera()
	{
		char value[16]{};
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_INITIAL_CAMERA", value, sizeof(value));
		if (length == 0) { return {}; }
		if (length >= sizeof(value)) { throw std::runtime_error("Replay initial camera is too long"); }
		const std::string name{ value, length };
		if (name == "Third" || name == "LockOn") { return name; }
		throw std::runtime_error("Replay initial camera must be Third or LockOn");
	}
	static bool ReadCrossing()
	{
		char value[8]{};
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_CROSSING", value, sizeof(value));
		if (length == 0 || (length == 1 && value[0] == '0')) { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		throw std::runtime_error("Replay crossing flag must be 0 or 1");
	}
	static bool ReadFinisherFloor()
	{
		char value_buffer[8] = {};
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_FINISHER_FLOOR", value_buffer, static_cast<DWORD>(sizeof(value_buffer)));
		if (length == 0) { return false; }
		if (length >= static_cast<DWORD>(sizeof(value_buffer))) { throw std::runtime_error("Replay finisher floor flag is too long"); }
		const std::string value{ value_buffer, length };
		if (value == "1") { return true; }
		if (value == "0") { return false; }
		throw std::runtime_error("Replay finisher floor flag must be 0 or 1");
	}
	static bool ReadFinisherReadyHold()
	{
		char value[8]{};
		SetLastError(ERROR_SUCCESS);
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_READY_HOLD", value, sizeof(value));
		if (length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { return false; }
		if (length == 1 && value[0] == '0') { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		throw std::runtime_error("Replay ready hold flag must be 0 or 1");
	}
	static const char* FinisherName(eFinisher Mode) noexcept
	{
		switch (Mode) {
		case eFinisher::ChargedHit: return "charged_hit";
		case eFinisher::EmptyHit: return "empty_hit";
		case eFinisher::ChargedMiss: return "charged_miss";
		case eFinisher::NaturalHit: return "natural_hit";
		case eFinisher::Interrupted: return "interrupted";
		default: return "none";
		}
	}
	static bool ReadContactAttack(eContactAttack& Attack)
	{
		char value[16] = {};
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_CONTACT_ATTACK", value, sizeof(value));
		if (length == 0) { return false; }
		if (length >= sizeof(value)) { throw std::runtime_error("Replay contact attack is too long"); }
		const std::string name{ value, length };
		if (name == "attack") { Attack = eContactAttack::Attack; return true; }
		if (name == "attack2") { Attack = eContactAttack::Attack2; return true; }
		if (name == "beam") { Attack = eContactAttack::Beam; return true; }
		if (name == "jump") { Attack = eContactAttack::Jump; return true; }
		if (name == "spin") { Attack = eContactAttack::Spin; return true; }
		if (name == "move_continue") { Attack = eContactAttack::MoveContinue; return true; }
		if (name == "shout") { Attack = eContactAttack::Shout; return true; }
		if (name == "jump_only") { Attack = eContactAttack::JumpOnly; return true; }
		if (name == "throwing") { Attack = eContactAttack::Throwing; return true; }
		throw std::runtime_error("Unknown replay contact attack");
	}
	static bool ReadIdleTail()
	{
		char value_buffer[8] = {};
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_IDLE_TAIL", value_buffer, static_cast<DWORD>(sizeof(value_buffer)));
		if (length == 0) { return false; }
		if (length >= static_cast<DWORD>(sizeof(value_buffer))) { throw std::runtime_error("Replay idle tail flag is too long"); }
		const std::string value{ value_buffer, length };
		if (value == "1") { return true; }
		if (value == "0") { return false; }
		throw std::runtime_error("Replay idle tail flag must be 0 or 1");
	}
	static bool ReadCameraTrace()
	{
		char value_buffer[8] = {};
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_CAMERA_TRACE", value_buffer, static_cast<DWORD>(sizeof(value_buffer)));
		if (length == 0) { return false; }
		if (length >= static_cast<DWORD>(sizeof(value_buffer))) { throw std::runtime_error("Replay camera trace flag is too long"); }
		const std::string value{ value_buffer, length };
		if (value == "1") { return true; }
		if (value == "0") { return false; }
		throw std::runtime_error("Replay camera trace flag must be 0 or 1");
	}
	static bool ReadChain()
	{
		char value_buffer[8] = {};
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_CHAIN", value_buffer, static_cast<DWORD>(sizeof(value_buffer)));
		if (length == 0) { return false; }
		if (length >= static_cast<DWORD>(sizeof(value_buffer))) { throw std::runtime_error("Replay chain flag is too long"); }
		const std::string value{ value_buffer, length };
		if (value == "1") { return true; }
		if (value == "0") { return false; }
		throw std::runtime_error("Replay chain flag must be 0 or 1");
	}
	static bool ReadChainContact()
	{
		char value[8]{};
		SetLastError(ERROR_SUCCESS);
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_CHAIN_CONTACT", value, sizeof(value));
		if (length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		throw std::runtime_error("Replay chain contact flag must be unset or 1");
	}
	static bool ReadParryAfterIdle()
	{
		char value_buffer[8] = {};
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_PARRY_AFTER_IDLE", value_buffer, static_cast<DWORD>(sizeof(value_buffer)));
		if (length == 0) { return false; }
		if (length >= static_cast<DWORD>(sizeof(value_buffer))) { throw std::runtime_error("Replay parry after idle flag is too long"); }
		const std::string value{ value_buffer, length };
		if (value == "1") { return true; }
		if (value == "0") { return false; }
		throw std::runtime_error("Replay parry after idle flag must be 0 or 1");
	}
	static bool ReadOutcomeContinue()
	{
		char value[8]{};
		SetLastError(ERROR_SUCCESS);
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_OUTCOME_CONTINUE", value, sizeof(value));
		if (length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { return false; }
		if (length == 1 && value[0] == '0') { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		throw std::runtime_error("Replay outcome Continue flag must be 0 or 1");
	}
	static bool ReadOutcomeNoHistory()
	{
		char value[8]{};
		SetLastError(ERROR_SUCCESS);
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_OUTCOME_NO_HISTORY", value, sizeof(value));
		if (length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { return false; }
		if (length == 1 && value[0] == '0') { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		throw std::runtime_error("Replay outcome no-history flag must be 0 or 1");
	}
	static bool ReadOutcomeVerifyReload()
	{
		char value[8]{};
		SetLastError(ERROR_SUCCESS);
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_OUTCOME_VERIFY_RELOAD", value, sizeof(value));
		if (length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { return false; }
		if (length == 1 && value[0] == '0') { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		throw std::runtime_error("Replay reload verification flag must be 0 or 1");
	}
	static bool ReadVictoryRepeatDefeat()
	{
		char value[8]{};
		SetLastError(ERROR_SUCCESS);
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_VICTORY_REPEAT_DEFEAT", value, sizeof(value));
		if (length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { return false; }
		if (length == 1 && value[0] == '0') { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		throw std::runtime_error("Replay VictoryRepeatDefeat flag must be 0 or 1");
	}
	static bool ReadVictoryTitleEnd()
	{
		char value[8]{};
		SetLastError(ERROR_SUCCESS);
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_VICTORY_TITLE_END", value, sizeof(value));
		if (length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { return false; }
		if (length == 1 && value[0] == '0') { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		throw std::runtime_error("Replay Victory Title END flag must be 0 or 1");
	}
	static bool ReadVictoryReturn()
	{
		char value[8]{};
		SetLastError(ERROR_SUCCESS);
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_VICTORY_RETURN", value, sizeof(value));
		if (length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { return false; }
		if (length == 1 && value[0] == '0') { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		throw std::runtime_error("Replay victory return flag must be 0 or 1");
	}
	static bool ReadOutcomeNaturalDefeat()
	{
		char value[8]{};
		SetLastError(ERROR_SUCCESS);
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_OUTCOME_NATURAL_DEFEAT", value, sizeof(value));
		if (length == 0 && GetLastError() == ERROR_ENVVAR_NOT_FOUND) { return false; }
		if (length == 1 && value[0] == '0') { return false; }
		if (length == 1 && value[0] == '1') { return true; }
		throw std::runtime_error("Replay natural defeat flag must be 0 or 1");
	}
	static eReplayOutcome ReadOutcome()
	{
		char value_buffer[16] = {};
		const DWORD length = GetEnvironmentVariableA("SENZAN_GAMEPLAY_REPLAY_OUTCOME", value_buffer, static_cast<DWORD>(sizeof(value_buffer)));
		if (length == 0) { return eReplayOutcome::None; }
		if (length >= static_cast<DWORD>(sizeof(value_buffer))) { throw std::runtime_error("Replay outcome case is too long"); }
		const std::string value{ value_buffer, length };
		if (value == "none") { return eReplayOutcome::None; }
		if (value == "boss_defeat") { return eReplayOutcome::BossDefeat; }
		if (value == "player_defeat") { return eReplayOutcome::PlayerDefeat; }
		if (value == "both_defeat") { return eReplayOutcome::BothDefeat; }
		throw std::runtime_error("Replay outcome case is unknown");
	}
	static const char* OutcomeName(eReplayOutcome Outcome) noexcept
	{
		switch (Outcome) {
		case eReplayOutcome::BossDefeat: return "boss_defeat";
		case eReplayOutcome::PlayerDefeat: return "player_defeat";
		case eReplayOutcome::BothDefeat: return "both_defeat";
		default: return "none";
		}
	}
	static const char* ContactAttackName(eContactAttack Attack) noexcept
	{
		switch (Attack) {
		case eContactAttack::Attack2: return "attack2";
		case eContactAttack::Beam: return "beam";
		case eContactAttack::Jump: return "jump";
		case eContactAttack::Spin: return "spin";
		case eContactAttack::MoveContinue: return "move_continue";
		case eContactAttack::Shout: return "shout";
		case eContactAttack::JumpOnly: return "jump_only";
		case eContactAttack::Throwing: return "throwing";
		default: return "attack";
		}
	}
	static BossState::eID ContactAttackState(eContactAttack Attack) noexcept
	{
		switch (Attack) {
		case eContactAttack::Attack2: return BossState::eID::Attack2;
		case eContactAttack::Beam: return BossState::eID::BeamAttack;
		case eContactAttack::Jump: return BossState::eID::JumpAttack;
		case eContactAttack::Spin: return BossState::eID::SpinAttack;
		case eContactAttack::MoveContinue: return BossState::eID::MoveContinue;
		case eContactAttack::Shout: return BossState::eID::Shout;
		case eContactAttack::JumpOnly: return BossState::eID::JumpOnly;
		case eContactAttack::Throwing: return BossState::eID::Throwing;
		default: return BossState::eID::Attack;
		}
	}
	static float ContactAttackWindup(eContactAttack Attack) noexcept
	{
		const CombatTuningData& tuning = CombatTuning::Get();
		switch (Attack) {
		case eContactAttack::Attack2: return tuning.Boss2Windup;
		case eContactAttack::Beam: return tuning.BeamWindup;
		case eContactAttack::Jump: return tuning.JumpCrouch + (std::min)(tuning.JumpAirTime, LegacyBossStomp::RiseSeconds + LegacyBossStomp::FallSeconds);
		case eContactAttack::Spin: return tuning.SpinWindup;
		case eContactAttack::MoveContinue: return 0.0f;
		case eContactAttack::Shout: return 1.95f / 1.5f;
		case eContactAttack::JumpOnly: return 0.9f + 6.0f/120.0f + 1.6f;
		case eContactAttack::Throwing: return 1.95f/2.0f;
		default: return tuning.Boss1Windup;
		}
	}
	static constexpr int CAPTURE_MILESTONE_COUNT = 12;
	static constexpr double CAPTURE_MILESTONES[CAPTURE_MILESTONE_COUNT] =
	{
		0.50, 0.75, 1.00, 1.35, 1.75, 2.00, 2.75, 3.00, 4.65, 4.85, 5.85, 6.20
	};
	static constexpr double DODGE_TIME = 4.50;
	static constexpr double PARRY_TIME = 5.70;
	static constexpr double FINISH_TIME = 7.00;
	static constexpr double IDLE_TAIL_FINISH_TIME = 10.0;
	static constexpr double OUTCOME_APPLY_TIME = 0.25;
	static constexpr double CHAIN_TIMEOUT = 12.0;
	static constexpr unsigned int FINISHER_TAIL_FRAMES = 15u;
	static constexpr float FINISHER_TIMEOUT = 12.0f;
	static constexpr float FINISHER_EMPTY_SECONDS = 1.0f;

	void EnableNeutralInput()
	{
		if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) {
			p_pad->SetReplayInput(VirtualPad::eGameAction::None, {});
		}
	}
	void UpdateParryContact(double Elapsed, Player* p_player, Boss* p_boss, VirtualPad::eGameAction& Held, DirectX::XMFLOAT2& Move)
	{
		if (!p_player || !p_boss) { throw std::runtime_error("Contact replay requires both actors"); }
		if (!m_ContactForced && Elapsed >= 0.25) {
			if (p_player->GetCurrentStateID() != PlayerState::eID::Idle) { throw std::runtime_error("Contact replay requires idle Player"); }
			const BossState::eID attack_state = ContactAttackState(m_ContactAttack);
			const float windup = ContactAttackWindup(m_ContactAttack);
			Transform transform = p_boss->GetTransform();
			transform.Position = p_player->GetPosition();
			transform.Position.z += 2.0f;
			if (m_ContactAttack == eContactAttack::MoveContinue || m_ContactAttack == eContactAttack::Throwing) { transform.Position.z += 10.0f; }
			if (m_ParryContact == eParryContact::Dodge) { transform.Position.z += 10.0f; }
			transform.Rotation.y = DirectX::XM_PI;
			p_boss->SetTransform(transform);
			p_boss->ChangeState(attack_state);
			m_ContactForced = true;
			std::ostringstream setup;
			const DirectX::XMFLOAT3 player_pos = p_player->GetPosition();
			setup << std::setprecision(9) << "mode=" << (m_ParryContact == eParryContact::Dodge ? "dodge" : (m_ParryContact == eParryContact::Parry ? "parry" : "control"))
				<< "\ncontact_attack=" << ContactAttackName(m_ContactAttack)
				<< "\nboss_attack_state=" << static_cast<int>(attack_state)
				<< "\nframe=" << m_Frame << "\nelapsed=" << Elapsed << "\nwindup=" << windup
				<< "\nplayer=" << player_pos.x << ',' << player_pos.y << ',' << player_pos.z
				<< "\nboss=" << transform.Position.x << ',' << transform.Position.y << ',' << transform.Position.z << '\n';
			WriteText(m_Directory / "parry_contact_setup.txt", setup.str());
		}
		if (!m_ContactForced) { return; }
		if (m_ParryContact == eParryContact::Dodge) {
			if (m_DodgeSent) {
				if (m_JdPhaseSeen && !m_JdReturned) { Move = {1.0f, 0.0f}; }
				return;
			}
			if (!p_boss->IsAttackColliderActive() || p_boss->GetCurrentStateID() != BossState::eID::Attack) { return; }
			CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>();
			if (!p_detector) { throw std::runtime_error("Dodge contact lost detector"); }
			const CapsuleCollider* cp_source = nullptr;
			for (const ColliderBase* cp_collider : p_detector->GetColliders()) {
				if (!cp_collider || !cp_collider->IsActive() || cp_collider->GetMyMask() != eCollisionGroup::EnemyAttack ||
					(cp_collider->GetTargetMask() & eCollisionGroup::PlayerParry) == eCollisionGroup::None ||
					cp_collider->GetShapeType() != ColliderBase::eShapeType::Capsule) { continue; }
				if (cp_source) { throw std::runtime_error("Dodge contact source is ambiguous"); }
				cp_source = static_cast<const CapsuleCollider*>(cp_collider);
			}
			if (!cp_source) { return; }
			DirectX::XMFLOAT3 center = cp_source->GetPosition();
			if (cp_source->IsSampledTraceSet()) {
				const auto trace = cp_source->GetSampledTrace();
				if (trace.empty()) { return; }
				center = {(trace.front().Start.x + trace.front().End.x) * 0.5f,
					(trace.front().Start.y + trace.front().End.y) * 0.5f,
					(trace.front().Start.z + trace.front().End.z) * 0.5f};
			}
			const CombatTuningData& tuning = CombatTuning::Get();
			const float delta = GameTime::GetDeltaTime();
			if (!std::isfinite(delta) || delta <= 0.0f || !std::isfinite(tuning.DodgeDuration) ||
				tuning.DodgeDuration <= 0.0f || !std::isfinite(tuning.DodgeDistance) || tuning.DodgeDistance <= 0.0f) {
				throw std::runtime_error("Dodge contact motion parameters invalid");
			}
			const float step = DodgeRootMotion::Sample(std::min(delta / tuning.DodgeDuration, 1.0f)) * tuning.DodgeDistance;
			Transform fixture = p_player->GetTransform();
			fixture.Position.x = center.x;
			fixture.Position.z = center.z - step;
			fixture.Rotation.y = 0.0f;
			p_player->SetTransform(fixture);
			m_JdPreUlt = p_player->GetCurrentUltValue();
			m_JdPreHp = p_player->GetHealth().GetHP();
			m_JdPreBossHp = p_boss->GetHealth().GetHP();
			m_DodgeSent = true;
			Held = VirtualPad::eGameAction::Dodge;
			std::ostringstream cue;
			cue << std::setprecision(9) << "frame=" << m_Frame << "\nelapsed=" << Elapsed
				<< "\nfixture=controlled_pose_before_real_Dodge_input\nsource_id=" << cp_source->GetActivationId()
				<< "\nsource_center=" << center.x << ',' << center.y << ',' << center.z
				<< "\nnormal_dodge_step=" << step << "\npre_ult=" << m_JdPreUlt << "\npre_hp=" << m_JdPreHp
				<< "\npre_boss_hp=" << m_JdPreBossHp << "\nplayer_state_not_forced=1\nhp_gauge_time_unchanged=1\n";
			WriteText(m_Directory / "just_dodge_input.txt", cue.str());
			return;
		}
		if (m_ContactAttack == eContactAttack::MoveContinue) { return; }
		if (m_ContactAttack == eContactAttack::Throwing) {
			if (m_ParryContact != eParryContact::Parry || m_ParrySent) { return; }
			for (std::size_t i = 0; i < Boss::SnowballCapacity; ++i) {
				const LegacySnowball* p_snowball = p_boss->GetSnowball(i);
				if (!p_snowball || p_snowball->GetPhase() != LegacySnowball::Phase::Flight) { continue; }
				const auto next = LegacySnowballMotion::Flight(p_snowball->GetSpawn(), p_snowball->GetTarget(), p_snowball->GetElapsed()+0.1f);
				const auto& player = p_player->GetPosition();
				const float dx = next.x-player.x, dz = next.z-player.z;
				const float radius = p_snowball->GetAttackCollider().GetRadius();
				if (dx*dx+dz*dz > radius*radius) { continue; }
				m_ParrySent = true;
				Held = VirtualPad::eGameAction::Parry;
				WriteText(m_Directory / "parry_contact_cue.txt", "frame=" + std::to_string(m_Frame) + "\nprojectile_slot=" + std::to_string(i) + "\n");
				break;
			}
			return;
		}
		// Bossの予備動作と同じ時計で入力を予約する.
		m_ContactElapsed += GameTime::GetDeltaTime();
		const float windup = ContactAttackWindup(m_ContactAttack);
		const float wait = windup > 0.1f ? windup - 0.1f : 0.0f;
		if (m_ParryContact == eParryContact::Parry && !m_ParrySent && m_ContactElapsed >= wait) {
			m_ParrySent = true;
			Held = VirtualPad::eGameAction::Parry;
			std::ostringstream cue;
			cue << std::setprecision(9) << "frame=" << m_Frame << "\nelapsed=" << Elapsed
				<< "\ncontact_time=" << m_ContactElapsed << "\npre_state=" << static_cast<int>(p_player->GetCurrentStateID()) << '\n';
			WriteText(m_Directory / "parry_contact_cue.txt", cue.str());
		}
	}
	bool ShouldCaptureContact()
	{
		if (m_ContactCaptureCount >= 48u) { return false; }
		if (m_ParryContact == eParryContact::Dodge) {
			if (!m_DodgeSent) { return false; }
			++m_ContactCaptureCount;
			return true;
		}
		if (m_ContactAttack == eContactAttack::Throwing) {
			Boss* p_boss = ServiceLocator::Get<Boss>();
			bool active = false, capture = false;
			for (std::size_t i = 0; p_boss && i < Boss::SnowballCapacity; ++i) {
				const LegacySnowball* p_snowball = p_boss->GetSnowball(i);
				const int phase = p_snowball ? static_cast<int>(p_snowball->GetPhase()) : 0;
				capture = capture || phase != m_SnowballCapturePhases[i];
				m_SnowballCapturePhases[i] = phase;
				active = active || phase != 0;
			}
			capture = capture || (active && m_Frame % 8u == 0u);
			while (m_CaptureIndex < CAPTURE_MILESTONE_COUNT && CAPTURE_MILESTONES[m_CaptureIndex] <= m_RecordElapsed) {
				capture = true;
				++m_CaptureIndex;
			}
			if (capture) { ++m_ContactCaptureCount; }
			return capture;
		}
		if (m_ContactAttack == eContactAttack::Beam || m_ContactAttack == eContactAttack::Shout || m_ContactAttack == eContactAttack::JumpOnly || (m_ParryContact == eParryContact::Control &&
			(m_ContactAttack == eContactAttack::Attack || m_ContactAttack == eContactAttack::Spin || m_ContactAttack == eContactAttack::Jump))) {
			Boss* p_boss = ServiceLocator::Get<Boss>();
			bool capture = p_boss && (p_boss->GetLaserAttackCollider().IsActive() || p_boss->IsAttackColliderActive() || p_boss->GetShoutCollider().IsActive());
			if (p_boss && m_ContactAttack == eContactAttack::JumpOnly) { capture = capture || p_boss->GetJumpOnlyCollider().IsActive() || p_boss->GetJumpOnlyWarning().w > 0.0f; }
			while (m_CaptureIndex < CAPTURE_MILESTONE_COUNT && CAPTURE_MILESTONES[m_CaptureIndex] <= m_RecordElapsed) {
				capture = true;
				++m_CaptureIndex;
			}
			if (capture) { ++m_ContactCaptureCount; }
			return capture;
		}
		if (m_ContactAttack == eContactAttack::MoveContinue) {
			bool capture = false;
			while (m_CaptureIndex < CAPTURE_MILESTONE_COUNT && CAPTURE_MILESTONES[m_CaptureIndex] <= m_RecordElapsed) {
				capture = true;
				++m_CaptureIndex;
			}
			if (capture) { ++m_ContactCaptureCount; }
			return capture;
		}
		CameraManager* p_cameras = ServiceLocator::Get<CameraManager>();
		Player* p_player = ServiceLocator::Get<Player>();
		const bool shot = p_cameras && p_cameras->GetActiveName() == "ParryReaction";
		if (shot) { m_ContactSawShot = true; }
		bool capture = shot || (p_player && p_player->GetCurrentStateID() == PlayerState::eID::Parry);
		if (!shot && m_ContactSawShot && m_ContactReturnFrames < 2u) { ++m_ContactReturnFrames; capture = true; }
		if (capture) { ++m_ContactCaptureCount; }
		return capture;
	}
	void RecordJustDodgePhase(Player& PlayerActor, Boss& BossActor, double Elapsed,
		const DirectX::XMFLOAT3& Before, const DirectX::XMFLOAT3& TargetBefore)
	{
		const float delta = GameTime::GetDeltaTime();
		if (m_JdPhaseSeen && std::isfinite(delta) && delta > 0.0f) { m_JdSimElapsed += delta; }
		const PlayerState::eID state = PlayerActor.GetCurrentStateID();
		const float duration = PlayerActor.GetCurrentAnimationDurationSeconds();
		const float speed = PlayerActor.GetAnimPlaybackSpeed();
		if (!m_JdPhaseSeen && state == PlayerState::eID::DodgeExecute && speed == 2.0f &&
			std::fabs(duration - 6.65f) < 0.0001f && PlayerActor.GetCurrentUltValue() - m_JdPreUlt >= 900.0f) {
			m_JdPhaseSeen = true;
		}
		if (m_JdPhaseSeen && (state == PlayerState::eID::Idle || state == PlayerState::eID::Run) &&
			PlayerActor.IsDamageColliderActive() && speed == 1.0f && PlayerActor.GetHealth().GetHP() == m_JdPreHp &&
			BossActor.GetHealth().GetHP() < m_JdPreBossHp) { m_JdReturned = true; }
		const DirectX::XMFLOAT3 position = PlayerActor.GetPosition();
		std::ofstream output = OpenOutput(m_Directory / "just_dodge_phase.csv", std::ios::app);
		output << std::setprecision(9) << m_Frame << ',' << Elapsed << ',' << delta << ',' << (m_JdReturned ? 2 : (m_JdPhaseSeen ? 1 : 0))
			<< ',' << m_JdSimElapsed << ',' << static_cast<int>(m_Held) << ',' << m_Move.x << ',' << m_Move.y
			<< ',' << static_cast<int>(state) << ',' << PlayerActor.GetCurrentAnimationSeconds() << ',' << duration << ',' << speed
			<< ',' << PlayerActor.GetCurrentUltValue() << ',' << PlayerActor.GetHealth().GetHP() << ',' << BossActor.GetHealth().GetHP()
			<< ',' << PlayerActor.IsDamageColliderActive() << ',' << Before.x << ',' << Before.y << ',' << Before.z
			<< ',' << position.x << ',' << position.y << ',' << position.z << ',' << PlayerActor.GetTransform().Rotation.y
			<< ',' << TargetBefore.x << ',' << TargetBefore.z << '\n';
	}
	void RecordChainContact(Player& PlayerActor, Boss& BossActor)
	{
		CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>();
		if (!p_detector) { throw std::runtime_error("Chain contact lost CollisionDetector"); }
		std::array<std::size_t, 2> events{};
		std::size_t hand_count = 0, sample_count = 0;
		std::uint32_t minimum_id = 0, maximum_id = 0;
		float attack_amount = 0.0f;
		for (const ColliderBase* p_collider : p_detector->GetColliders()) {
			if (!p_collider || p_collider->GetMyMask() != eCollisionGroup::PlayerAttack) { continue; }
			if (hand_count >= events.size() || p_collider->GetShapeType() != ColliderBase::eShapeType::Capsule) {
				throw std::runtime_error("Unexpected Player attack collider layout");
			}
			const CapsuleCollider& capsule = static_cast<const CapsuleCollider&>(*p_collider);
			sample_count += capsule.GetSampledTrace().size();
			events[hand_count++] = capsule.GetCollisionEvents().size();
			attack_amount = capsule.GetAttackAmount();
			for (const CollisionInfo& event : capsule.GetCollisionEvents()) {
				const std::uint32_t id = event.SelfActivationId;
				if (id != 0 && (minimum_id == 0 || id < minimum_id)) { minimum_id = id; }
				maximum_id = std::max(maximum_id, id);
			}
		}
		if (PlayerActor.IsAttackColliderActive() && hand_count != events.size()) {
			throw std::runtime_error("Active chain contact requires both Player hands");
		}
		std::ofstream output = OpenOutput(m_Directory / "chain_contact.csv", std::ios::app);
		output << std::setprecision(9) << m_Frame << ',' << m_RecordElapsed << ',' << m_RecordSimDt
			<< ',' << static_cast<int>(PlayerActor.GetCurrentStateID()) << ',' << PlayerActor.GetCurrentAnimationSeconds()
			<< ',' << (PlayerActor.IsAttackColliderActive() ? 1 : 0) << ',' << attack_amount
			<< ',' << events[0] << ',' << events[1] << ',' << sample_count
			<< ',' << minimum_id << ',' << maximum_id << ',' << PlayerActor.GetCombo()
			<< ',' << PlayerActor.GetCurrentUltValue() << ',' << PlayerActor.GetHealth().GetHP()
			<< ',' << BossActor.GetHealth().GetHP() << '\n';
		output.close();
		if (!output) { throw std::runtime_error("Chain contact write failed"); }
	}
	void RecordContact(Player& PlayerActor, Boss* p_boss)
	{
		CameraManager* p_cameras = ServiceLocator::Get<CameraManager>();
		CameraBase* p_camera = p_cameras ? p_cameras->GetActive() : nullptr;
		if (!p_boss || !p_camera) { throw std::runtime_error("Contact record requires Boss/camera"); }
		DirectX::XMFLOAT4X4 projection{};
		DirectX::XMStoreFloat4x4(&projection, p_camera->GetProjMatrix());
		float aspect = -1.0f;
		if (std::isfinite(projection._11) && std::isfinite(projection._22) && projection._11 > 0.0f && projection._22 > 0.0f) {
			const float ratio = projection._22 / projection._11;
			if (std::isfinite(ratio) && ratio > 0.0f) { aspect = ratio; }
		}
		const DirectX::XMFLOAT3 eye = p_camera->GetPosition();
		const DirectX::XMFLOAT3 look = p_camera->GetLook();
		const DirectX::XMFLOAT4 boss_body = p_boss->GetBodyFramingSphere();
		const DirectX::XMFLOAT4 player_body = PlayerActor.GetBodyFramingSphere();
		std::ofstream camera = OpenOutput(m_Directory / "contact_camera.csv", std::ios::app);
		camera << std::setprecision(9) << m_Frame << ',' << m_RecordElapsed << ',' << p_cameras->GetActiveName()
			<< ',' << eye.x << ',' << eye.y << ',' << eye.z << ',' << look.x << ',' << look.y << ',' << look.z
			<< ',' << p_camera->GetFovY() << ',' << aspect << ',' << static_cast<int>(p_boss->GetCurrentStateID())
			<< ',' << (PlayerActor.HasParryReactionTarget() ? 1 : 0)
			<< ',' << boss_body.x << ',' << boss_body.y << ',' << boss_body.z << ',' << boss_body.w
			<< ',' << player_body.x << ',' << player_body.y << ',' << player_body.z << ',' << player_body.w << '\n';
		camera.close();
		if (m_ParryContact == eParryContact::Control && (m_ContactAttack == eContactAttack::Attack ||
			m_ContactAttack == eContactAttack::Spin || m_ContactAttack == eContactAttack::Jump)) {
			const auto position = p_boss->GetPosition();
			const auto target = p_boss->GetTargetPos();
			std::ofstream pose = OpenOutput(m_Directory / "boss_yaw_pose.csv", std::ios::app);
			pose << std::setprecision(9) << m_Frame << ',' << m_RecordElapsed << ',' << m_RecordSimDt << ','
				<< static_cast<int>(p_boss->GetCurrentStateID()) << ',' << p_boss->GetTransform().Rotation.y << ','
				<< position.x << ',' << position.y << ',' << position.z << ',' << target.x << ',' << target.z << ','
				<< p_boss->GetCurrentAnimationSeconds() << ',' << p_boss->GetCurrentAnimationDurationSeconds() << ','
				<< p_boss->IsAttackColliderActive() << ',' << p_boss->GetLaserAttackCollider().IsActive() << ','
				<< PlayerActor.GetHealth().GetHP() << '\n';
			pose.close();
			if (!pose) { throw std::runtime_error("Boss yaw pose record failed"); }
		}
		if (m_ContactAttack == eContactAttack::Shout) {
			const CapsuleCollider& shout = p_boss->GetShoutCollider();
			const auto boss = p_boss->GetPosition(), player = PlayerActor.GetPosition(), center = shout.GetPosition();
			int parry_active = -1;
#if _DEBUG
			parry_active = PlayerActor.IsParryColliderActive() ? 1 : 0;
#endif
			std::ofstream output = OpenOutput(m_Directory / "boss_shout.csv", std::ios::app);
			output << std::setprecision(9) << m_Frame << ',' << m_RecordElapsed << ',' << m_RecordSimDt << ','
				<< static_cast<int>(p_boss->GetCurrentStateID()) << ',' << boss.x << ',' << boss.y << ',' << boss.z << ','
				<< p_boss->GetTransform().Rotation.y << ',' << p_boss->GetCurrentAnimationSeconds() << ',' << p_boss->GetCurrentAnimationDurationSeconds() << ','
				<< shout.IsActive() << ',' << shout.GetRadius() << ',' << shout.GetHeight() << ',' << center.x << ',' << center.y << ',' << center.z << ','
				<< static_cast<std::uint32_t>(shout.GetMyMask()) << ',' << static_cast<std::uint32_t>(shout.GetTargetMask()) << ',' << shout.GetAttackAmount() << ',' << shout.GetActivationId() << ','
				<< player.x << ',' << player.y << ',' << player.z << ',' << PlayerActor.GetHealth().GetHP() << ',' << PlayerActor.GetCurrentUltValue() << ','
				<< PlayerActor.HasParryReactionTarget() << ',' << parry_active << ',' << p_boss->IsAttackColliderActive() << ',' << p_boss->GetLaserAttackCollider().IsActive() << '\n';
			output.close();
			if (!output) { throw std::runtime_error("Shout record failed"); }
		}
		if (m_ContactAttack == eContactAttack::JumpOnly) {
			const CapsuleCollider& drop = p_boss->GetJumpOnlyCollider();
			const auto boss = p_boss->GetPosition(), player = PlayerActor.GetPosition(), center = drop.GetPosition(), target = p_boss->GetTargetPos();
			const auto& warning = p_boss->GetJumpOnlyWarning();
			int parry_active = -1;
#if _DEBUG
			parry_active = PlayerActor.IsParryColliderActive() ? 1 : 0;
#endif
			std::ofstream output = OpenOutput(m_Directory / "boss_jump_only.csv", std::ios::app);
			output << std::setprecision(9) << m_Frame << ',' << m_RecordElapsed << ',' << m_RecordSimDt << ','
				<< static_cast<int>(p_boss->GetCurrentStateID()) << ',' << boss.x << ',' << boss.y << ',' << boss.z << ',' << p_boss->GetTransform().Rotation.y << ','
				<< p_boss->GetCurrentAnimationSeconds() << ',' << p_boss->GetCurrentAnimationDurationSeconds() << ',' << p_boss->IsJumpOnlyVisible() << ','
				<< warning.x << ',' << warning.y << ',' << warning.z << ',' << warning.w << ',' << drop.IsActive() << ',' << drop.GetRadius() << ',' << drop.GetHeight() << ','
				<< center.x << ',' << center.y << ',' << center.z << ',' << static_cast<std::uint32_t>(drop.GetMyMask()) << ',' << static_cast<std::uint32_t>(drop.GetTargetMask()) << ','
				<< drop.GetAttackAmount() << ',' << drop.GetActivationId() << ',' << target.x << ',' << target.y << ',' << target.z << ','
				<< player.x << ',' << player.y << ',' << player.z << ',' << PlayerActor.GetHealth().GetHP() << ',' << PlayerActor.GetCurrentUltValue() << ',' << PlayerActor.HasParryReactionTarget() << ','
				<< parry_active << ',' << p_boss->IsAttackColliderActive() << ',' << p_boss->GetLaserAttackCollider().IsActive() << '\n';
			output.close();
			if (!output) { throw std::runtime_error("JumpOnly record failed"); }
		}
		if (m_ContactAttack == eContactAttack::Throwing) {
			const auto& player = PlayerActor.GetPosition();
			int parry_active = -1;
#if _DEBUG
			parry_active = PlayerActor.IsParryColliderActive() ? 1 : 0;
#endif
			std::ofstream output = OpenOutput(m_Directory / "boss_throwing.csv", std::ios::app);
			for (std::size_t i = 0; i < Boss::SnowballCapacity; ++i) {
				const LegacySnowball* p_snowball = p_boss->GetSnowball(i);
				if (!p_snowball) { throw std::runtime_error("Snowball not prepared"); }
				const auto& position = p_snowball->GetPosition();
				const auto& spawn = p_snowball->GetSpawn();
				const auto& target = p_snowball->GetTarget();
				const auto& back = p_snowball->GetReturnFrom();
				const auto& collider = p_snowball->GetAttackCollider();
				output << std::setprecision(9) << m_Frame << ',' << m_RecordSimDt << ',' << static_cast<int>(p_boss->GetCurrentStateID()) << ',' << p_boss->GetHealth().GetHP() << ','
					<< p_boss->GetCurrentAnimationSeconds() << ',' << p_boss->GetCurrentAnimationDurationSeconds() << ',' << i << ',' << static_cast<int>(p_snowball->GetPhase()) << ','
					<< position.x << ',' << position.y << ',' << position.z << ',' << spawn.x << ',' << spawn.y << ',' << spawn.z << ',' << target.x << ',' << target.y << ',' << target.z << ','
					<< p_snowball->GetElapsed() << ',' << p_snowball->GetOpacity() << ',' << p_snowball->IsBroken() << ',' << collider.IsActive() << ',' << collider.GetActivationId() << ','
					<< collider.GetAttackAmount() << ',' << collider.GetRadius() << ',' << collider.GetHeight() << ',' << static_cast<std::uint32_t>(collider.GetMyMask()) << ',' << static_cast<std::uint32_t>(collider.GetTargetMask()) << ','
					<< player.x << ',' << player.y << ',' << player.z << ',' << PlayerActor.GetHealth().GetHP() << ',' << PlayerActor.GetCurrentUltValue() << ',' << PlayerActor.HasParryReactionTarget() << ',' << parry_active << ','
					<< back.x << ',' << back.y << ',' << back.z << '\n';
			}
			output.close();
			if (!output) { throw std::runtime_error("Throwing record failed"); }
		}
		if (m_ContactAttack == eContactAttack::Beam) {
			const CapsuleCollider& laser = p_boss->GetLaserAttackCollider();
			const DirectX::XMFLOAT3 position = p_boss->GetPosition();
			const DirectX::XMFLOAT3 center = laser.GetPosition();
			const CapsuleCollider::Pose sweep = laser.GetMotionStart();
			std::ofstream output = OpenOutput(m_Directory / "boss_laser.csv", std::ios::app);
			output << std::setprecision(9) << m_Frame << ',' << m_RecordElapsed << ',' << m_RecordSimDt << ','
				<< static_cast<int>(p_boss->GetCurrentStateID()) << ',' << position.x << ',' << position.y << ',' << position.z << ','
				<< p_boss->GetTransform().Rotation.y << ',' << p_boss->GetCurrentAnimationSeconds() << ','
				<< p_boss->GetCurrentAnimationDurationSeconds() << ',' << p_boss->IsAttackColliderActive() << ',' << laser.IsActive() << ','
				<< center.x << ',' << center.y << ',' << center.z << ',' << laser.GetRadius() << ',' << laser.GetHeight() << ','
				<< laser.GetActivationId() << ',' << static_cast<std::uint32_t>(laser.GetTargetMask()) << ','
				<< PlayerActor.GetHealth().GetHP() << ',' << static_cast<int>(PlayerActor.GetCurrentStateID()) << ','
				<< PlayerActor.HasParryReactionTarget() << ',' << PlayerActor.GetCurrentUltValue() << ',' << laser.IsVerticalSweepActive() << ','
				<< sweep.Center.x << ',' << sweep.Center.y << ',' << sweep.Center.z << ',' << sweep.Radius << ',' << sweep.Height << '\n';
			output.close();
			if (!output) { throw std::runtime_error("Laser geometry record failed"); }
		}
		if (m_ContactAttack == eContactAttack::MoveContinue) {
			std::ofstream movement = OpenOutput(m_Directory / "boss_movement.csv", std::ios::app);
			const DirectX::XMFLOAT3 position = p_boss->GetPosition();
			const DirectX::XMFLOAT3 target = p_boss->GetTargetPos();
			movement << std::setprecision(9) << m_Frame << ',' << m_RecordElapsed << ',' << m_RecordSimDt << ','
				<< static_cast<int>(p_boss->GetCurrentStateID()) << ',' << p_boss->GetCurrentAnimationSeconds() << ','
				<< p_boss->GetCurrentAnimationDurationSeconds() << ',' << p_boss->GetAnimPlaybackSpeed() << ','
				<< position.x << ',' << position.y << ',' << position.z << ',' << target.x << ',' << target.y << ',' << target.z << ','
				<< (p_boss->IsAttackColliderActive() ? 1 : 0) << '\n';
		}
		if (m_SubmittedFrame != m_Frame) { throw std::runtime_error("Stale contact draw snapshot"); }
		std::ofstream submitted = OpenOutput(m_Directory / "scene_cb_camera.csv", std::ios::app);
		submitted << std::setprecision(9) << m_Frame << ',' << m_SubmittedFrame << ',' << m_SubmittedSlot
			<< ',' << (m_HasSubmittedCamera ? 1 : 0) << ',' << m_SubmittedEye.x << ',' << m_SubmittedEye.y << ',' << m_SubmittedEye.z;
		for (int row = 0; row < 4; ++row) { for (int column = 0; column < 4; ++column) { submitted << ',' << m_SubmittedView.m[row][column]; } }
		for (int row = 0; row < 4; ++row) { for (int column = 0; column < 4; ++column) { submitted << ',' << m_SubmittedProj.m[row][column]; } }
		submitted << '\n';
		submitted.close();
	}

	void RecordFinisher(Player& PlayerActor, Boss* p_boss)
	{
		if (!p_boss) { throw std::runtime_error("Finisher record requires Boss service"); }
		ParticleSystem* p_particles = ServiceLocator::Get<ParticleSystem>();
		if (!p_particles) { throw std::runtime_error("Finisher record requires ParticleSystem service"); }
		const LegacyFinisherEffects& legacy_effects = p_particles->GetLegacyFinisherEffects();
		const int player_attack_active = PlayerActor.IsAttackColliderActive() ? 1 : 0;
		const int player_damage_active = PlayerActor.IsDamageColliderActive() ? 1 : 0;
		const int boss_attack_active = p_boss->IsAttackColliderActive() ? 1 : 0;
		const int boss_damage_active = p_boss->IsDamageColliderActive() ? 1 : 0;
		SoundManager* p_sound_manager = ServiceLocator::Get<SoundManager>();
		const int finisher_hit_voices = p_sound_manager ? p_sound_manager->GetActiveVoiceCount("se_finisher_legacy_hit") : -1;
		const int finisher_final_voices = p_sound_manager ? p_sound_manager->GetActiveVoiceCount("se_finisher_legacy_final") : -1;
		std::ofstream finisher = OpenOutput(m_Directory / "finisher.csv", std::ios::app);
		finisher << std::setprecision(9)
			<< m_Frame << ',' << m_RecordElapsed << ',' << static_cast<int>(m_Held) << ','
			<< static_cast<int>(PlayerActor.GetCurrentStateID()) << ','
			<< PlayerActor.GetCurrentAnimationSeconds() << ',' << PlayerActor.GetCurrentAnimationDurationSeconds() << ','
			<< PlayerActor.GetCurrentUltValue() << ',' << PlayerActor.GetMaxUltValue() << ','
			<< p_boss->GetHealth().GetHP() << ','
			<< (m_Main.IsFinisherPlaying() ? 1 : 0) << ',' << (m_Main.IsFinisherCompleted() ? 1 : 0) << ','
			<< (m_Main.IsBuiltinFinisher() ? 1 : 0) << ',' << m_Main.GetFinisherBossReactionStage() << ','
			<< p_boss->GetCurrentAnimationSeconds() << ',' << p_boss->GetCurrentAnimationDurationSeconds() << ','
			<< player_attack_active << ',' << player_damage_active << ','
			<< boss_attack_active << ',' << boss_damage_active << ','
			<< finisher_hit_voices << ',' << finisher_final_voices << ','
			<< (legacy_effects.IsFinishTriggered() ? 1 : 0) << ',' << legacy_effects.CountFinishQuads() << ','
			<< legacy_effects.CountQuads(LegacyFinisherEffects::Texture::Particle) << '\n';
		finisher.close();
#if _DEBUG
		std::ofstream afterimages = OpenOutput(m_Directory / "afterimages.csv", std::ios::app);
		afterimages << std::setprecision(9);
		bool has_live = false;
		for (size_t slot = 0; slot < 12; ++slot) {
			unsigned int serial = 0;
			DirectX::XMFLOAT3 position{};
			float alpha = 0.0f;
			std::uint64_t cpu_hash = 0;
			std::uint64_t upload_hash = 0;
			if (!PlayerActor.TryGetAfterimageDebugSample(slot, serial, position, alpha, cpu_hash, upload_hash)) { continue; }
			afterimages << m_Frame << ',' << slot << ',' << serial << ','
				<< position.x << ',' << position.y << ',' << position.z << ',' << alpha << ','
				<< cpu_hash << ',' << upload_hash << '\n';
			has_live = true;
		}
		if (!has_live) { afterimages << m_Frame << ",-1,0,0,0,0,0,0,0\n"; }
		afterimages.close();
		if (!afterimages) { throw std::runtime_error("Finisher afterimage write failed"); }
#endif
	}

	/**********************************************************
	* @brief     : リプレイ検証用の勝敗状態を適用する.
	* @param[in] : pPlayer プレイヤーが敗北する場合に必要.
	* @param[in] : pBoss   ボスが敗北する場合に必要.
	**********************************************************/
	void ApplyOutcome(Player* pPlayer, Boss* pBoss)
	{
		// 両者が敗北する場合も、必要なキャラクターを先に確認する.
		const bool is_boss_defeat{ m_Outcome == eReplayOutcome::BossDefeat || m_Outcome == eReplayOutcome::BothDefeat };
		const bool is_player_defeat{ m_Outcome == eReplayOutcome::PlayerDefeat || m_Outcome == eReplayOutcome::BothDefeat };
		if (is_boss_defeat && !pBoss) { throw std::runtime_error("Replay outcome requires Boss service"); }
		if (is_player_defeat && !pPlayer) { throw std::runtime_error("Replay outcome requires Player service"); }

		if (is_boss_defeat) {
			pBoss->SetHealth(pBoss->GetHealth().GetMaxHP(), 0.0f);
		}
		if (is_player_defeat) {
			if (m_OutcomeVerifyReload) { pPlayer->ChargeUltByRatio(0.25f); }
			pPlayer->SetHealth(pPlayer->GetHealth().GetMaxHP(), 0.0f);
		}
		if (m_OutcomeVerifyReload) {
			RetryObserver fixture;
			fixture.Frames = m_Frame;
			fixture.Start = m_ReadyTime;
			std::ofstream pre_retry = OpenOutput(m_Directory / "pre_retry.csv");
			pre_retry << RetryCsvHeader();
			WriteRetrySnapshot(pre_retry, ReadRetrySnapshot(fixture));
			pre_retry.close();
		}
		WriteText(m_Directory / "outcome_case.txt", std::string{ OutcomeName(m_Outcome) } + "\n");
		m_OutcomeApplied = true;
	}

	void SetupInspectionView()
	{
		CameraManager* p_cameras = ServiceLocator::Get<CameraManager>();
		if (!p_cameras) { throw std::runtime_error("Replay closeup requires CameraManager service"); }
		ThirdPersonCamera* p_camera = dynamic_cast<ThirdPersonCamera*>(p_cameras->GetActive());
		if (!p_camera) { throw std::runtime_error("Replay closeup requires active ThirdPersonCamera"); }
		p_camera->SetDistance(7.0f);
		p_camera->SetOrbitSpeed(0.0f);
		WriteText(m_Directory / "inspection_view.txt",
			"closeup=1\nplayer_start=-18,0,-6\ncamera_distance=7\norbit_speed=0\n");
	}

	void SetupFinisher(double Elapsed)
	{
		Player* p_player = ServiceLocator::Get<Player>();
		Boss* p_boss = ServiceLocator::Get<Boss>();
		if (!p_player || !p_boss) { throw std::runtime_error("Finisher replay requires both actors"); }
		const PlayerState::eID pre_state = p_player->GetCurrentStateID();
		if (pre_state != PlayerState::eID::Idle) { throw std::runtime_error("Finisher replay requires idle Player"); }
		const float pre_ult = p_player->GetCurrentUltValue();
		const float pre_max_ult = p_player->GetMaxUltValue();
		if (!std::isfinite(pre_ult) || !std::isfinite(pre_max_ult) || pre_max_ult <= 0.0f) {
			throw std::runtime_error("Finisher replay has invalid gauge");
		}
		if (m_Finisher == eFinisher::EmptyHit) {
			if (pre_ult != 0.0f) { throw std::runtime_error("Finisher empty replay requires empty gauge"); }
			if (p_boss->GetHealth().GetHP() != p_boss->GetHealth().GetMaxHP()) {
				throw std::runtime_error("Finisher empty replay requires full boss HP");
			}
		}
		// 構図は位置と向きだけ決める. スケールやコライダーは触らない.
		Transform player_transform = p_player->GetTransform();
		player_transform.Position = { 0.0f, 0.0f, 2.5f };
		player_transform.Rotation.y = 0.0f;
		if (m_Finisher == eFinisher::Interrupted) { player_transform.Rotation.y = DirectX::XM_PI; }
		p_player->SetTransform(player_transform);
		Transform boss_transform = p_boss->GetTransform();
		if (m_Finisher == eFinisher::ChargedMiss) {
			boss_transform.Position = { -15.0f, 0.0f, 30.0f };
		}
		else {
			boss_transform.Position = { 0.0f, 0.0f, 4.5f };
			boss_transform.Rotation.y = DirectX::XM_PI;
		}
		if (m_Finisher == eFinisher::Interrupted) { boss_transform.Position.z = 5.0f; }
		p_boss->SetTransform(boss_transform);
		p_boss->ChangeState(m_Finisher == eFinisher::Interrupted ? BossState::eID::Attack : BossState::eID::Idle);
		if (m_FinisherFloor) {
			// 実Bossの生成時と同じ下限HPに揃える. ダメージ計算は通さない.
			const float boss_max_hp = p_boss->GetHealth().GetMaxHP();
			p_boss->SetHealth(boss_max_hp, boss_max_hp * 0.05f);
		}
		if (m_Finisher != eFinisher::EmptyHit) { p_player->ChargeUltByRatio(1.0f); }
		const float post_ult = p_player->GetCurrentUltValue();
		const float post_max_ult = p_player->GetMaxUltValue();
		const DirectX::XMFLOAT3 player_pos = p_player->GetPosition();
		const DirectX::XMFLOAT3 boss_pos = p_boss->GetPosition();
		m_FinisherSetupBossHp = p_boss->GetHealth().GetHP();
		m_FinisherSetupFrame = m_Frame;
		m_FinisherSetupElapsed = Elapsed;
		std::ostringstream setup;
		setup << std::setprecision(9) << "mode=" << FinisherName(m_Finisher)
			<< "\nfinisher_floor=" << (m_FinisherFloor ? 1 : 0)
			<< "\nframe=" << m_Frame << "\nelapsed=" << Elapsed
			<< "\npre_state=" << static_cast<int>(pre_state)
			<< "\npre_ult=" << pre_ult << "\npre_max_ult=" << pre_max_ult
			<< "\npost_ult=" << post_ult << "\npost_max_ult=" << post_max_ult
			<< "\nplayer_position=" << player_pos.x << ',' << player_pos.y << ',' << player_pos.z
			<< "\nboss_position=" << boss_pos.x << ',' << boss_pos.y << ',' << boss_pos.z
			<< "\nplayer_hp=" << p_player->GetHealth().GetHP()
			<< "\nboss_hp=" << m_FinisherSetupBossHp << '\n';
		if (m_FinisherReadyHold) { setup << "ready_hold_seconds=1.2\n"; }
		WriteText(m_Directory / "finisher_setup.txt", setup.str());
		m_FinisherSetup = true;
	}

	void CheckFinisherRecord()
	{
		Player* p_player = ServiceLocator::Get<Player>();
		Boss* p_boss = ServiceLocator::Get<Boss>();
		if (!p_player || !p_boss) { throw std::runtime_error("Finisher replay requires both actors"); }
		const PlayerState::eID state = p_player->GetCurrentStateID();
		const bool playing = m_Main.IsFinisherPlaying();
		const bool completed = m_Main.IsFinisherCompleted();
		const float boss_hp = p_boss->GetHealth().GetHP();
		if (!std::isfinite(boss_hp)) { throw std::runtime_error("Finisher replay has invalid boss HP"); }
		if (m_Finisher == eFinisher::Interrupted) {
			if (playing || completed || boss_hp != m_FinisherSetupBossHp) { throw std::runtime_error("Interrupted replay unexpectedly hit Boss"); }
			if (state == PlayerState::eID::SpecialMove) { m_FinisherSawSpecialMove = true; }
			if (m_FinisherSawSpecialMove && state == PlayerState::eID::KnockBack && p_player->GetHealth().GetHP() < 100.0f) { m_FinisherSawInterrupted = true; }
			if (m_FinisherSawInterrupted && state == PlayerState::eID::Idle) {
				if (++m_FinisherIdleFrames >= FINISHER_TAIL_FRAMES) { FinishFinisherSuccess(); }
			}
			return;
		}
		if (m_Finisher == eFinisher::ChargedHit || m_Finisher == eFinisher::NaturalHit) {
			if (state == PlayerState::eID::SpecialMove) { m_FinisherSawSpecialMove = true; }
			if (playing) { m_FinisherSawPlaying = true; }
			if (completed) {
				if (!m_FinisherSawSpecialMove || !m_FinisherSawPlaying) {
					throw std::runtime_error("Finisher completed without observed activation");
				}
				if (boss_hp > 0.0f) { throw std::runtime_error("Finisher completed with boss HP remaining"); }
				if (m_VictoryReturn) { m_FinisherSawCompleted = true; return; }
				// 完了を観測した後、描画15フレーム分を記録してから成功とする.
				if (m_FinisherSawCompleted) {
					++m_FinisherCompletedFrames;
					if (m_FinisherCompletedFrames >= FINISHER_TAIL_FRAMES) { FinishFinisherSuccess(); }
				}
				else {
					m_FinisherSawCompleted = true;
				}
			}
			return;
		}
		if (m_Finisher == eFinisher::ChargedMiss) {
			if (playing || completed) { throw std::runtime_error("Finisher miss replay started the finisher"); }
			if (boss_hp < m_FinisherSetupBossHp) { throw std::runtime_error("Finisher miss replay decreased boss HP"); }
			if (state == PlayerState::eID::SpecialMove) { m_FinisherSawSpecialMove = true; }
			if (m_FinisherSawSpecialMove && state == PlayerState::eID::Idle) {
				// Idleへ戻った後、描画15フレーム分を記録してから成功とする.
				if (m_FinisherReturnedIdle) {
					++m_FinisherIdleFrames;
					if (m_FinisherIdleFrames >= FINISHER_TAIL_FRAMES) { FinishFinisherSuccess(); }
				}
				else {
					m_FinisherReturnedIdle = true;
				}
			}
			return;
		}
		// 残りはempty_hit. 空ゲージのまま何も起きないことを確認する.
		if (state == PlayerState::eID::SpecialMove || playing || completed) {
			throw std::runtime_error("Finisher empty replay observed activation");
		}
		if (boss_hp != m_FinisherSetupBossHp) { throw std::runtime_error("Finisher empty replay changed boss HP"); }
		if (m_FinisherSimElapsed >= FINISHER_EMPTY_SECONDS) { FinishFinisherSuccess(); }
	}

	void UpdateCrossing(double Elapsed, DirectX::XMFLOAT2& Move)
	{
		if (m_Frame == 0 || Elapsed >= 6.0) { return; }
		DirectX::XMFLOAT2 world{};
		if (Elapsed < 1.0) { world.x = 1.0f; }
		else if (Elapsed < 3.0) { world.y = 1.0f; }
		else if (Elapsed < 4.0) { world.x = -1.0f; }
		else { world.y = -1.0f; }
		CameraManager* p_cameras = ServiceLocator::Get<CameraManager>();
		CameraBase* p_camera = p_cameras ? p_cameras->GetActive() : nullptr;
		if (!p_camera) { throw std::runtime_error("Crossing camera missing"); }
		DirectX::XMFLOAT3 forward{}, right{};
		p_camera->GetMovementBasis(forward, right);
		const float f_length = std::sqrt(forward.x * forward.x + forward.z * forward.z);
		const float r_length = std::sqrt(right.x * right.x + right.z * right.z);
		if (!std::isfinite(f_length) || !std::isfinite(r_length) || f_length < 0.0001f || r_length < 0.0001f) { throw std::runtime_error("Crossing movement basis invalid"); }
		Move = { (world.x * right.x + world.y * right.z) / r_length, (world.x * forward.x + world.y * forward.z) / f_length };
	}

	void UpdateNaturalCombat(Player& PlayerActor, Boss& BossActor, VirtualPad::eGameAction& Held, DirectX::XMFLOAT2& Move)
	{
		// 初回のCamera更新前には移動基底がまだ無い.
		if (m_Frame == 0) { return; }
		if (PlayerActor.GetHealth().GetHP() <= 0.0f) { throw std::runtime_error("Natural replay Player defeated"); }
		if (m_Main.IsFinisherPlaying() || m_Main.IsFinisherCompleted()) { return; }
		const BossState::eID boss_state = BossActor.GetCurrentStateID();
		if (boss_state != m_NaturalBossState) { m_NaturalBossState = boss_state; m_NaturalBossElapsed = 0.0f; }
		else { m_NaturalBossElapsed += GameTime::GetDeltaTime(); }
		const PlayerState::eID state = PlayerActor.GetCurrentStateID();
		if (m_NaturalDefenseChain && !BossActor.IsAttackColliderActive()) { m_DefenseDodgeAwaitInactive = false; }
		if (m_NaturalDefenseChain && m_DefenseStage != 3) {
			if (m_DefenseStage == 2 || state == PlayerState::eID::DodgeExecute || PlayerActor.HasParryReactionTarget() ||
				state == PlayerState::eID::AttackCombo_0 || state == PlayerState::eID::AttackCombo_1 || state == PlayerState::eID::AttackCombo_2) { return; }
			if (m_DefenseStage == 1 && (state == PlayerState::eID::Idle || state == PlayerState::eID::Run) && BossActor.IsAttackColliderActive()) {
				if (!m_DefenseDodgeAwaitInactive && m_Held != VirtualPad::eGameAction::Dodge) {
					m_DefenseDodgeUlt = PlayerActor.GetCurrentUltValue();
					m_DefenseDodgeSent = true;
					m_DefenseDodgeAwaitInactive = true;
					Held = VirtualPad::eGameAction::Dodge;
				}
				return;
			}
		}
		if (m_NaturalDefenseChain && state == PlayerState::eID::DodgeExecute) { return; }
		if (state == PlayerState::eID::SpecialMove || state == PlayerState::eID::DodgeExecute || state == PlayerState::eID::KnockBack) { return; }

		if (m_NaturalDefenseChain && m_DefenseStage == 3 && BossActor.IsAttackColliderActive() &&
			(state == PlayerState::eID::Idle || state == PlayerState::eID::Run || state == PlayerState::eID::AttackCombo_0 ||
				state == PlayerState::eID::AttackCombo_1 || state == PlayerState::eID::AttackCombo_2)) {
			// 連携入力より先に防御キャンセルを通す.
			Move = {};
			Held = VirtualPad::eGameAction::None;
			if (!m_DefenseDodgeAwaitInactive && m_Held != VirtualPad::eGameAction::Dodge) {
				m_DefenseDodgeAwaitInactive = true;
				Held = VirtualPad::eGameAction::Dodge;
			}
			return;
		}

		// 接近や連携を優先すると、防御入力が届く前に攻撃を受ける.
		const CombatTuningData& tuning = CombatTuning::Get();
		const bool dodge_attack = BossActor.GetLaserAttackCollider().IsActive() ||
			(boss_state == BossState::eID::BeamAttack && m_NaturalBossElapsed <= tuning.BeamWindup + tuning.BeamActive) ||
			BossActor.GetJumpOnlyCollider().IsActive() || BossActor.GetJumpOnlyWarning().w > 0.0f;
		if (dodge_attack) {
			if (m_Held != VirtualPad::eGameAction::Dodge) { Held = VirtualPad::eGameAction::Dodge; }
			return;
		}
		if (state == PlayerState::eID::Parry) { return; }
		bool parry_attack = BossActor.IsAttackColliderActive();
		for (std::size_t index = 0; index < Boss::SnowballCapacity; ++index) {
			const LegacySnowball* p_snowball = BossActor.GetSnowball(index);
			if (p_snowball && p_snowball->GetPhase() == LegacySnowball::Phase::Flight) { parry_attack = true; }
		}
		float active_end = 0.0f;
		switch (boss_state) {
		case BossState::eID::Attack: active_end = tuning.Boss1Windup + tuning.Boss1Active; break;
		case BossState::eID::Attack2: active_end = tuning.Boss2Windup + tuning.Boss2Active; break;
		case BossState::eID::JumpAttack: active_end = ContactAttackWindup(eContactAttack::Jump); break;
		case BossState::eID::SpinAttack: active_end = tuning.SpinWindup + tuning.SpinActive; break;
		default: break;
		}
		if (parry_attack || (active_end > 0.0f && m_NaturalBossElapsed <= active_end)) {
			if (m_Held != VirtualPad::eGameAction::Parry) { Held = VirtualPad::eGameAction::Parry; }
			return;
		}

		const DirectX::XMFLOAT3 player_pos = PlayerActor.GetPosition();
		const DirectX::XMFLOAT3 boss_pos = BossActor.GetPosition();
		const float dx = boss_pos.x - player_pos.x;
		const float dz = boss_pos.z - player_pos.z;
		const float distance = std::sqrt(dx * dx + dz * dz);
		if (!std::isfinite(distance) || distance < 0.0001f) { throw std::runtime_error("Natural replay invalid actor separation"); }
		const float dir_x = dx / distance;
		const float dir_z = dz / distance;
		const float yaw = PlayerActor.GetTransform().Rotation.y;
		const bool facing = std::sin(yaw) * dir_x + std::cos(yaw) * dir_z > 0.98f;
		if ((state == PlayerState::eID::Idle || state == PlayerState::eID::Run) && (distance > 2.6f || !facing)) {
			CameraManager* p_cameras = ServiceLocator::Get<CameraManager>();
			CameraBase* p_camera = p_cameras ? p_cameras->GetActive() : nullptr;
			if (!p_camera) { throw std::runtime_error("Natural replay camera missing"); }
			DirectX::XMFLOAT3 forward{}, right{};
			p_camera->GetMovementBasis(forward, right);
			const float f_length = std::sqrt(forward.x * forward.x + forward.z * forward.z);
			const float r_length = std::sqrt(right.x * right.x + right.z * right.z);
			if (!std::isfinite(f_length) || !std::isfinite(r_length) || f_length < 0.0001f || r_length < 0.0001f) { throw std::runtime_error("Natural replay movement basis invalid"); }
			Move = { (dir_x * right.x + dir_z * right.z) / r_length, (dir_x * forward.x + dir_z * forward.z) / f_length };
			return;
		}
		if (state == PlayerState::eID::AttackCombo_0 || state == PlayerState::eID::AttackCombo_1) {
			Held = VirtualPad::eGameAction::Attack;
			return;
		}
		if (state == PlayerState::eID::AttackCombo_2) { return; }
		if (m_NaturalDefenseChain && m_DefenseStage == 1) { return; }
		if (PlayerActor.GetCurrentUltValue() >= PlayerActor.GetMaxUltValue()) { Held = VirtualPad::eGameAction::SpecialAttack; }
		else { Held = VirtualPad::eGameAction::Attack; }
		if (m_NaturalDefenseChain && m_DefenseStage == 0) { Held = VirtualPad::eGameAction::None; }
	}

	bool ShouldCaptureNaturalDefense() const
	{
		if (!m_NaturalDefenseChain) { return false; }
		const Player* p_player = ServiceLocator::Get<Player>();
		return m_DefenseStage == 2 || (m_DefenseObserveElapsed >= 0.0f && m_DefenseObserveElapsed <= 2.0f) ||
			(p_player && p_player->GetCurrentStateID() == PlayerState::eID::DodgeExecute);
	}

	void RecordStartup(const char* Phase) const
	{
		const Player* cp_player = ServiceLocator::Get<Player>();
		const Boss* cp_boss = ServiceLocator::Get<Boss>();
		const double wait_elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_WaitStart).count();
		std::ofstream output = OpenOutput(m_Directory / "startup.csv", std::ios::app);
		output << std::setprecision(9) << m_StartupTick << ',' << Phase << ',' << wait_elapsed << ',' << (m_Ready ? 1 : 0);
		if (cp_player) {
			const DirectX::XMFLOAT3 position = cp_player->GetPosition();
			output << ',' << cp_player->GetHealth().GetHP() << ',' << static_cast<int>(cp_player->GetCurrentStateID())
				<< ',' << (cp_player->IsAttackColliderActive() ? 1 : 0) << ',' << position.x << ',' << position.z
				<< ',' << cp_player->GetCurrentAnimationSeconds() << ',' << cp_player->GetCurrentAnimationDurationSeconds();
		}
		else { output << ",,,,,,,"; }
		if (cp_boss) {
			const DirectX::XMFLOAT3 position = cp_boss->GetPosition();
			output << ',' << cp_boss->GetHealth().GetHP() << ',' << static_cast<int>(cp_boss->GetCurrentStateID())
				<< ',' << (cp_boss->IsAttackColliderActive() ? 1 : 0) << ',' << position.x << ',' << position.z
				<< ',' << cp_boss->GetCurrentAnimationSeconds() << ',' << cp_boss->GetCurrentAnimationDurationSeconds();
		}
		else { output << ",,,,,,,"; }
		output << '\n';
		output.close();
	}

	void RecordNaturalDefense(Player& PlayerActor, Boss* p_boss)
	{
		if (!p_boss) { throw std::runtime_error("NaturalDefenseChain requires Boss service"); }
		const bool reacting = PlayerActor.HasParryReactionTarget();
		if (m_DefenseStage == 0 && reacting) { m_DefenseStage = 1; }
		else if (m_DefenseStage == 1 && m_DefenseDodgeSent && PlayerActor.GetCurrentStateID() == PlayerState::eID::DodgeExecute &&
			PlayerActor.GetCurrentUltValue()-m_DefenseDodgeUlt >= 900.0f && p_boss->GetHealth().GetHP() > p_boss->GetHealth().GetMaxHP()*0.2f) {
			m_DefenseStage = 2;
			m_DefenseObserveElapsed = 0.0f;
		}
		else if (m_DefenseStage >= 2) {
			if (std::isfinite(m_RecordSimDt) && m_RecordSimDt > 0.0f) { m_DefenseObserveElapsed += m_RecordSimDt; }
			if (m_DefenseStage == 2 && m_DefenseObserveElapsed >= 1.3f) { m_DefenseStage = 3; m_DefenseResumeCombo = PlayerActor.GetCombo(); }
		}
		if (m_DefenseStage == 3 && PlayerActor.GetCombo() > m_DefenseResumeCombo) { m_DefenseCounterHit = true; }
		std::ofstream output = OpenOutput(m_Directory / "natural_defense.csv",std::ios::app);
		output << std::setprecision(9) << m_Frame << ',' << m_RecordElapsed << ',' << m_DefenseStage << ',' << m_DefenseDodgeUlt
			<< ',' << m_DefenseObserveElapsed << ',' << PlayerActor.GetCurrentUltValue() << ',' << PlayerActor.GetHealth().GetHP()
			<< ',' << p_boss->GetHealth().GetHP() << ',' << p_boss->GetHealth().GetMaxHP() << ',' << (reacting ? 1 : 0)
			<< ',' << static_cast<int>(PlayerActor.GetCurrentStateID()) << ',' << static_cast<int>(m_Held)
			<< ',' << (p_boss->IsAttackColliderActive() ? 1 : 0) << ',' << PlayerActor.GetCombo() << ',' << (m_DefenseCounterHit ? 1 : 0);
#if _DEBUG
		ParticleSystem* p_particles = ServiceLocator::Get<ParticleSystem>();
		if (!p_particles) { throw std::runtime_error("NaturalDefenseChain requires ParticleSystem service"); }
		DirectX::XMFLOAT3 center{};
		float remaining = 0.0f;
		const bool active = p_particles->TryGetMovingSlashDebugSample(0,center,remaining);
		output << ",1," << (active ? 1 : 0) << ',' << center.x << ',' << center.y << ',' << center.z << ',' << remaining;
#else
		output << ",0,-1,,,,";
#endif
		output << '\n';
		output.close();
		if (!output) { throw std::runtime_error("NaturalDefenseChain record failed"); }
	}

	void RecordLaserGpuDiagnostics()
	{
#if _DEBUG
		DirectX12* p_dx = ServiceLocator::Get<DirectX12>();
		if (!p_dx || !p_dx->GetDevice()) { throw std::runtime_error("No device for laser diagnostics"); }
		p_dx->WaitForGPU();
		MyComPtr<ID3D12InfoQueue> info;
		if (FAILED(p_dx->GetDevice()->QueryInterface(IID_PPV_ARGS(info.ReleaseAndGetAddressOf())))) { throw std::runtime_error("No laser InfoQueue"); }
		const UINT64 count = info->GetNumStoredMessagesAllowedByRetrievalFilter();
		if (count > 10000) { throw std::runtime_error("Laser diagnostic limit exceeded"); }
		UINT64 errors = 0, warnings = 0;
		std::ofstream messages = OpenOutput(m_Directory / "boss_laser_gpu_messages.txt");
		for (UINT64 index = 0; index < count; ++index) {
			SIZE_T size = 0;
			if (FAILED(info->GetMessage(index, nullptr, &size))) { throw std::runtime_error("Laser diagnostic size failed"); }
			std::vector<unsigned char> bytes(size);
			D3D12_MESSAGE* p_message = reinterpret_cast<D3D12_MESSAGE*>(bytes.data());
			if (FAILED(info->GetMessage(index, p_message, &size))) { throw std::runtime_error("Laser diagnostic read failed"); }
			if (p_message->Severity == D3D12_MESSAGE_SEVERITY_ERROR || p_message->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION) { ++errors; }
			if (p_message->Severity == D3D12_MESSAGE_SEVERITY_WARNING) { ++warnings; }
			messages << p_message->ID << ':' << (p_message->pDescription ? p_message->pDescription : "") << '\n';
		}
		messages.close();
		std::ofstream summary = OpenOutput(m_Directory / "boss_laser_gpu.csv");
		summary << "messages,errors,warnings,discarded,available\n" << count << ',' << errors << ',' << warnings << ','
			<< info->GetNumMessagesDiscardedByMessageCountLimit() << ",1\n";
		summary.close();
		if (!messages || !summary) { throw std::runtime_error("Laser diagnostics write failed"); }
#else
		WriteText(m_Directory / "boss_laser_gpu.csv", "messages,errors,warnings,discarded,available\n,,,,0\n");
#endif
	}

	void FinishFinisherSuccess()
	{
		if (m_NaturalDefenseChain && (m_DefenseStage != 3 || !m_DefenseCounterHit)) {
			throw std::runtime_error("NaturalDefenseChain did not observe parry, just dodge and counter hit");
		}
#if _DEBUG
		// 勝利往復のobserverはこの終了経路を通らない.
		DirectX12* p_dx = ServiceLocator::Get<DirectX12>();
		if (!p_dx || !p_dx->GetDevice()) { throw std::runtime_error("No device for finisher GPU diagnostics"); }
		p_dx->WaitForGPU();
		MyComPtr<ID3D12InfoQueue> info;
		if (FAILED(p_dx->GetDevice()->QueryInterface(IID_PPV_ARGS(info.ReleaseAndGetAddressOf()))) || !info) {
			throw std::runtime_error("No D3D12 InfoQueue for finisher diagnostics");
		}
		const UINT64 messages = info->GetNumStoredMessagesAllowedByRetrievalFilter();
		const UINT64 discarded = info->GetNumMessagesDiscardedByMessageCountLimit();
		UINT64 errors = 0;
		UINT64 warnings = 0;
		std::ofstream message_output = OpenOutput(m_Directory / "finisher_gpu_messages.csv");
		message_output << "index,severity,id,message\n";
		for (UINT64 index = 0; index < messages; ++index) {
			SIZE_T size = 0;
			if (FAILED(info->GetMessage(index, nullptr, &size)) || size < sizeof(D3D12_MESSAGE)) {
				throw std::runtime_error("Finisher GPU message size query failed");
			}
			std::vector<unsigned char> buffer(size);
			D3D12_MESSAGE* p_message = reinterpret_cast<D3D12_MESSAGE*>(buffer.data());
			if (FAILED(info->GetMessage(index, p_message, &size))) { throw std::runtime_error("Finisher GPU message query failed"); }
			if (p_message->Severity == D3D12_MESSAGE_SEVERITY_ERROR || p_message->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION) { ++errors; }
			if (p_message->Severity == D3D12_MESSAGE_SEVERITY_WARNING) { ++warnings; }
			message_output << index << ',' << static_cast<int>(p_message->Severity) << ',' << static_cast<int>(p_message->ID) << ",\"";
			for (const char* p_char = p_message->pDescription; p_char && *p_char; ++p_char) {
				if (*p_char == '\"') { message_output << "\"\""; }
				else if (*p_char == '\r' || *p_char == '\n') { message_output << ' '; }
				else { message_output << *p_char; }
			}
			message_output << "\"\n";
		}
		message_output.close();
		if (!message_output) { throw std::runtime_error("Finisher GPU message write failed"); }
		std::ofstream diagnostics = OpenOutput(m_Directory / "finisher_gpu_diagnostics.csv");
		diagnostics << "messages,errors,warnings,discarded,available\n" << messages << ',' << errors << ',' << warnings << ',' << discarded << ",1\n";
		diagnostics.close();
		if (!diagnostics) { throw std::runtime_error("Finisher GPU diagnostic write failed"); }
#endif
		if (VirtualPad* p_pad = ServiceLocator::Get<VirtualPad>()) { p_pad->ClearReplayInput(); }
		WriteText(m_Directory / "result.txt", "success: frames=" + std::to_string(m_Frame) + "\n");
		m_Finished = true;
		PostQuitMessage(0);
	}

	void Record()
	{
		if (m_OutcomeNaturalDefeat) { RecordNaturalDefeat(); }
		Player* p_player = ServiceLocator::Get<Player>();
		Boss* p_boss = ServiceLocator::Get<Boss>();
		if (!p_player) { throw std::runtime_error("Replay requires Player service"); }
		const DirectX::XMFLOAT3& pos = p_player->GetPosition();
		std::ofstream states = OpenOutput(m_Directory / "states.csv", std::ios::app);
		states << std::setprecision(9)
			<< m_Frame << ',' << m_RecordElapsed << ',' << m_RecordSimDt << ','
			<< m_Move.x << ',' << m_Move.y << ',' << static_cast<int>(m_Held) << ','
			<< static_cast<int>(p_player->GetCurrentStateID()) << ','
			<< p_player->GetCurrentAnimationSeconds() << ',' << p_player->GetAnimPlaybackSpeed() << ','
			<< pos.x << ',' << pos.y << ',' << pos.z << ',' << p_player->GetTransform().Rotation.y << ','
			<< p_player->GetHealth().GetHP() << ',' << (p_boss ? p_boss->GetHealth().GetHP() : -1.0f) << '\n';
		states.close();
		if (m_ChainContact) {
			if (!p_boss) { throw std::runtime_error("Chain contact lost Boss"); }
			RecordChainContact(*p_player, *p_boss);
		}
		if (m_OutcomeContinue) {
			DirectX12* p_dx = ServiceLocator::Get<DirectX12>();
			std::ofstream outcome = OpenOutput(m_Directory / "outcome_continue.csv", std::ios::app);
			outcome << std::setprecision(9) << m_Frame << ',' << m_RecordElapsed << ',' << static_cast<int>(m_Held)
				<< ',' << (m_RenderedRewind ? 1 : 0) << ',' << (p_dx && p_dx->IsRewindActive() ? 1 : 0) << '\n';
			outcome.close();
		}

		DirectX::XMFLOAT3 toe_l{};
		DirectX::XMFLOAT3 toe_r{};
		if (!p_player->TryGetBoneWorldPosition("player_Toe_L", toe_l)) { throw std::runtime_error("Replay missing bone: player_Toe_L"); }
		if (!p_player->TryGetBoneWorldPosition("player_Toe_R", toe_r)) { throw std::runtime_error("Replay missing bone: player_Toe_R"); }
		std::ofstream feet = OpenOutput(m_Directory / "feet_world.csv", std::ios::app);
		feet << std::setprecision(9) << m_Frame << ',' << m_RecordElapsed << ",L," << toe_l.x << ',' << toe_l.y << ',' << toe_l.z << '\n';
		feet << std::setprecision(9) << m_Frame << ',' << m_RecordElapsed << ",R," << toe_r.x << ',' << toe_r.y << ',' << toe_r.z << '\n';
		feet.close();
		if (m_Chain) {
			DirectX::XMFLOAT3 hand_l{};
			DirectX::XMFLOAT3 hand_r{};
			if (!p_player->TryGetBoneWorldPosition("player_Hand_L", hand_l)) { throw std::runtime_error("Replay missing bone: player_Hand_L"); }
			if (!p_player->TryGetBoneWorldPosition("player_Hand_R", hand_r)) { throw std::runtime_error("Replay missing bone: player_Hand_R"); }
			const Transform transform = p_player->GetTransform();
			std::ofstream poses = OpenOutput(m_Directory / "chain_pose.csv", std::ios::app);
			poses << std::setprecision(9) << m_Frame << ',' << static_cast<int>(p_player->GetCurrentStateID()) << ','
				<< p_player->GetCurrentAnimationSeconds() << ','
				<< hand_l.x << ',' << hand_l.y << ',' << hand_l.z << ','
				<< hand_r.x << ',' << hand_r.y << ',' << hand_r.z << ','
				<< transform.Position.x << ',' << transform.Position.y << ',' << transform.Position.z << ','
				<< transform.Rotation.x << ',' << transform.Rotation.y << ',' << transform.Rotation.z << ','
				<< transform.Scale.x << ',' << transform.Scale.y << ',' << transform.Scale.z << '\n';
			poses.close();
		}
		if (m_Finisher != eFinisher::None) { RecordFinisher(*p_player, p_boss); }
		if (m_NaturalDefenseChain) { RecordNaturalDefense(*p_player,p_boss); }
		if (m_ParryContact != eParryContact::None || m_CameraTrace) { RecordContact(*p_player, p_boss); }
	}

	void RecordNaturalDefeat()
	{
		const RetrySnapshot& snapshot = m_NaturalSnapshot;
		std::ofstream trace = OpenOutput(m_Directory / "natural_defeat.csv", std::ios::app);
		trace << std::setprecision(9) << snapshot.Frame << ',' << m_RecordElapsed << ',' << snapshot.PlayerHp
			<< ',' << snapshot.BossHp << ',' << snapshot.BossState << ',' << m_NaturalPlayerAttack << ',' << m_NaturalPlayerDamage
			<< ',' << m_NaturalBossAttack << ',' << m_NaturalBossDamage << ',' << snapshot.Ult
			<< ',' << static_cast<int>(m_Held) << ',' << m_RenderedRewind
			<< ',' << snapshot.PlayerPosition.x << ',' << snapshot.PlayerPosition.y << ',' << snapshot.PlayerPosition.z
			<< ',' << snapshot.BossPosition.x << ',' << snapshot.BossPosition.y << ',' << snapshot.BossPosition.z
			<< ',' << m_NaturalBossYaw << '\n';
		trace.close();
		if (snapshot.PlayerHp < m_NaturalPreviousHp) { m_NaturalSawHpDrop = true; }
		if (!m_NaturalDeathObserved && snapshot.PlayerHp <= 0.0f) {
			if (snapshot.Elapsed >= 40.0) { throw std::runtime_error("Natural defeat exceeded 40 seconds"); }
			if (!m_NaturalSawHpDrop) { throw std::runtime_error("Natural defeat has no observed HP decrease"); }
			m_NaturalDeathObserved = true;
			m_NaturalDeathElapsed = snapshot.Elapsed;
			std::ofstream pre_retry = OpenOutput(m_Directory / "pre_retry.csv");
			pre_retry << RetryCsvHeader();
			WriteRetrySnapshot(pre_retry, snapshot);
			pre_retry.close();
			std::ostringstream marker;
			marker << std::setprecision(9) << "frame=" << snapshot.Frame << "\nlast_draw_frame=" << snapshot.Frame
				<< "\nelapsed=" << snapshot.Elapsed << "\nsource=observed_hp_decrease\n";
			WriteText(m_Directory / "natural_defeat_death.txt", marker.str());
		}
		m_NaturalPreviousHp = snapshot.PlayerHp;
	}

	void Capture()
	{
		CaptureAt(m_Directory, m_Frame, m_RecordElapsed);
	}

	static void CaptureAt(const std::filesystem::path& Directory, unsigned int Frame, double Elapsed)
	{
		DirectX12* p_dx = ServiceLocator::Get<DirectX12>();
		if (!p_dx) { throw std::runtime_error("DirectX service missing"); }
		const auto device{ p_dx->GetDevice() };
		if (!device) { throw std::runtime_error("DirectX device missing"); }
		ID3D12Resource* p_back_buffer{ p_dx->GetBackBuffer(p_dx->GetFrameIndex()) };
		if (!p_back_buffer) { throw std::runtime_error("Capture backbuffer missing"); }
		// 別キューの読み出しは描画完了後に行う.
		p_dx->WaitForGPU();
		D3D12_COMMAND_QUEUE_DESC desc{};
		desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
		MyComPtr<ID3D12CommandQueue> queue;
		if (FAILED(device->CreateCommandQueue(&desc, IID_PPV_ARGS(queue.ReleaseAndGetAddressOf())))) {
			throw std::runtime_error("Capture queue creation failed");
		}
		DirectX::ScratchImage image;
		if (FAILED(DirectX::CaptureTexture(queue.Get(), p_back_buffer, false,
			image, D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_PRESENT))) {
			throw std::runtime_error("Backbuffer capture failed");
		}
		std::ostringstream filename;
		filename << std::setfill('0') << std::setw(4) << Frame << ".png";
		const std::filesystem::path output = Directory / filename.str();
		if (std::filesystem::exists(output)) { throw std::runtime_error("Capture output already exists"); }
		if (FAILED(DirectX::SaveToWICFile(*image.GetImages(), DirectX::WIC_FLAGS_NONE,
			DirectX::GetWICCodec(DirectX::WIC_CODEC_PNG), output.c_str()))) {
			throw std::runtime_error("PNG save failed");
		}
		std::ofstream captures = OpenOutput(Directory / "captures.csv", std::ios::app);
		captures << std::setprecision(9) << Frame << ',' << Elapsed << ',' << filename.str() << '\n';
		captures.close();
	}

	MainScene m_Main;
	std::filesystem::path m_Directory;
	std::chrono::steady_clock::time_point m_WaitStart;
	std::chrono::steady_clock::time_point m_ReadyTime;
	double m_RecordElapsed;
	float m_RecordSimDt;
	unsigned int m_Frame;
	int m_CaptureIndex;
	bool m_CaptureFrames;
	bool m_Closeup;
	bool m_ChainContact;
	bool m_IdleTail;
	bool m_ParryAfterIdle;
	eParryContact m_ParryContact;
	bool m_CameraTrace;
	bool m_UpdateSplit;
	bool m_CpuSplit;
	std::vector<UpdateSample> m_UpdateSamples;
	eContactAttack m_ContactAttack;
	bool m_ContactForced;
	bool m_ContactSawShot;
	bool m_JumpParryProcessed;
	bool m_JdPhaseSeen;
	bool m_JdReturned;
	float m_JdPreUlt;
	float m_JdPreHp;
	float m_JdPreBossHp;
	float m_JdSimElapsed;
	float m_ContactElapsed;
	unsigned int m_ContactCaptureCount;
	unsigned int m_ContactReturnFrames;
	std::array<int, Boss::SnowballCapacity> m_SnowballCapturePhases;
	bool m_HasSubmittedCamera;
	unsigned int m_SubmittedFrame;
	unsigned int m_SubmittedSlot;
	DirectX::XMFLOAT3 m_SubmittedEye;
	DirectX::XMFLOAT4X4 m_SubmittedView;
	DirectX::XMFLOAT4X4 m_SubmittedProj;
	bool m_OutcomeApplied;
	bool m_OutcomeContinue;
	bool m_OutcomeNoHistory;
	bool m_OutcomeVerifyReload;
	bool m_OutcomeNaturalDefeat;
	bool m_VictoryReturn;
	bool m_VictoryReturnSent;
	bool m_VictoryMenuSeen;
	bool m_VictoryTitleEnd;
	bool m_VictoryRepeatDefeat;
	std::chrono::steady_clock::time_point m_VictoryMenuTime;
	RetrySnapshot m_NaturalSnapshot;
	float m_NaturalBossYaw;
	float m_NaturalPreviousHp;
	double m_NaturalDeathElapsed;
	bool m_NaturalSawHpDrop;
	bool m_NaturalDeathObserved;
	bool m_NaturalPlayerAttack;
	bool m_NaturalPlayerDamage;
	bool m_NaturalBossAttack;
	bool m_NaturalBossDamage;
	bool m_OutcomeContinueSent;
	bool m_RenderedRewind;
	bool m_SawOutcomeRewind;
	unsigned int m_OutcomeRewindCaptureIndex;
	bool m_Ready;
	bool m_Rendered;
	bool m_Finished;
	bool m_AttackSent;
	bool m_DodgeSent;
	bool m_ParrySent;
	bool m_Chain;
	bool m_ChainFirstSent;
	bool m_ChainSawThird;
	bool m_ChainReturnedIdle;
	eFinisher m_Finisher;
	bool m_FinisherFloor;
	bool m_FinisherReadyHold;
	bool m_FinisherVfxTwoView;
	std::string m_FinisherClear;
	bool m_FinisherClearApplied;
	bool m_NaturalDefenseChain;
	unsigned int m_StartupTick;
	int m_DefenseStage; // 0=Parry待ち, 1=JD待ち, 2=観測, 3=元の自然戦闘.
	bool m_DefenseDodgeSent;
	bool m_DefenseDodgeAwaitInactive;
	bool m_DefenseCounterHit;
	float m_DefenseDodgeUlt;
	float m_DefenseObserveElapsed;
	int m_DefenseResumeCombo;
#if _DEBUG
	bool m_FixedQaMode;
	bool m_FixedQaObserveCollision;
	bool m_FixedQaSideView;
	bool m_FixedQaReverseView;
	bool m_FixedQaFeetView;
	bool m_FixedQaCaptureStep; // このステップで画像を保存する.
	bool m_FixedQaPending;
	bool m_FixedQaInitialConditionsApplied;
	nlohmann::json m_FixedQaInitialConditions;
	bool m_FixedQaExecuted;
	unsigned int m_FixedQaHz;
	unsigned int m_FixedQaWarmupSteps;
	unsigned int m_FixedQaDownMask;
	unsigned int m_FixedQaPressMask;
	unsigned int m_FixedQaUpMask;
	VirtualPad::eGameAction m_FixedQaHeld;
	VirtualPad::eGameAction m_FixedQaExtraHeld;
	DirectX::XMFLOAT2 m_FixedQaMove;
	std::string m_FixedQaRunId;
	std::string m_FixedQaError;
	bool m_HasEditorSceneViewSnapshot;
	bool m_WasEditorSceneViewOpen;
#endif
	std::string m_InitialCamera;
	bool m_Crossing;
	BossState::eID m_NaturalBossState;
	float m_NaturalBossElapsed;
	bool m_FinisherSetup;
	unsigned int m_FinisherSetupFrame;
	double m_FinisherSetupElapsed;
	bool m_FinisherInputSent;
	float m_FinisherSimElapsed;
	float m_FinisherSetupBossHp;
	bool m_FinisherSawSpecialMove;
	bool m_FinisherSawInterrupted;
	bool m_FinisherSawPlaying;
	bool m_FinisherSawCompleted;
	bool m_FinisherReturnedIdle;
	unsigned int m_FinisherCompletedFrames;
	unsigned int m_FinisherIdleFrames;
	unsigned int m_FinisherCaptureIndex;
	VirtualPad::eGameAction m_Held;
	DirectX::XMFLOAT2 m_Move;
	eReplayOutcome m_Outcome;
};

// 出力先と各リプレイの開始状態を設定する.
inline GameplayReplayScene::GameplayReplayScene(const std::filesystem::path& Directory, bool CaptureFrames)
	: m_Directory                   { Directory }
	, m_WaitStart                   {}
	, m_ReadyTime                   {}
	, m_RecordElapsed               { 0.0 }
	, m_RecordSimDt                 { 0.0f }
	, m_Frame                       { 0 }
	, m_CaptureIndex                { 0 }
	, m_CaptureFrames               { CaptureFrames }
	, m_Closeup                     { false }
	, m_ChainContact                { false }
	, m_IdleTail                    { false }
	, m_ParryAfterIdle              { false }
	, m_ParryContact                { eParryContact::None }
	, m_CameraTrace                 { false }
	, m_UpdateSplit                 { false }
	, m_CpuSplit                    { false }
	, m_ContactAttack               { eContactAttack::Attack }
	, m_ContactForced               { false }
	, m_ContactSawShot              { false }
	, m_JumpParryProcessed          { false }
	, m_JdPhaseSeen                 { false }
	, m_JdReturned                  { false }
	, m_JdPreUlt                    { 0.0f }
	, m_JdPreHp                     { 0.0f }
	, m_JdPreBossHp                 { 0.0f }
	, m_JdSimElapsed                { 0.0f }
	, m_ContactElapsed              { 0.0f }
	, m_ContactCaptureCount         { 0 }
	, m_ContactReturnFrames         { 0 }
	, m_SnowballCapturePhases       {}
	, m_HasSubmittedCamera          { false }
	, m_SubmittedFrame              { 0 }
	, m_SubmittedSlot               { 0 }
	, m_SubmittedEye                {}
	, m_SubmittedView               {}
	, m_SubmittedProj               {}
	, m_OutcomeApplied              { false }
	, m_OutcomeContinue             { false }
	, m_OutcomeNoHistory            { false }
	, m_OutcomeVerifyReload         { false }
	, m_OutcomeNaturalDefeat        { false }
	, m_VictoryReturn               { false }
	, m_VictoryReturnSent           { false }
	, m_VictoryMenuSeen             { false }
	, m_VictoryTitleEnd             { false }
	, m_VictoryRepeatDefeat         { false }
	, m_VictoryMenuTime             {}
	, m_NaturalSnapshot             {}
	, m_NaturalBossYaw              { 0.0f }
	, m_NaturalPreviousHp           { 0.0f }
	, m_NaturalDeathElapsed         { 0.0 }
	, m_NaturalSawHpDrop            { false }
	, m_NaturalDeathObserved        { false }
	, m_NaturalPlayerAttack         { false }
	, m_NaturalPlayerDamage         { false }
	, m_NaturalBossAttack           { false }
	, m_NaturalBossDamage           { false }
	, m_OutcomeContinueSent         { false }
	, m_RenderedRewind              { false }
	, m_SawOutcomeRewind            { false }
	, m_OutcomeRewindCaptureIndex   { 0 }
	, m_Ready                       { false }
	, m_Rendered                    { false }
	, m_Finished                    { false }
	, m_AttackSent                  { false }
	, m_DodgeSent                   { false }
	, m_ParrySent                   { false }
	, m_Chain                       { false }
	, m_ChainFirstSent              { false }
	, m_ChainSawThird               { false }
	, m_ChainReturnedIdle           { false }
	, m_Finisher                    { eFinisher::None }
	, m_FinisherFloor               { false }
	, m_FinisherReadyHold           { false }
	, m_FinisherVfxTwoView          { false }
	, m_FinisherClearApplied        { false }
	, m_NaturalDefenseChain         { false }
	, m_StartupTick                 { 0 }
	, m_DefenseStage                { 0 }
	, m_DefenseDodgeSent            { false }
	, m_DefenseDodgeAwaitInactive   { false }
	, m_DefenseCounterHit           { false }
	, m_DefenseDodgeUlt             { -1.0f }
	, m_DefenseObserveElapsed       { -1.0f }
	, m_DefenseResumeCombo          { 0 }
#if _DEBUG
	, m_FixedQaMode                      { false }
	, m_FixedQaObserveCollision          { false }
	, m_FixedQaSideView                  { false }
	, m_FixedQaReverseView               { false }
	, m_FixedQaFeetView                  { false }
	, m_FixedQaCaptureStep               { true }
	, m_FixedQaPending                   { false }
	, m_FixedQaInitialConditionsApplied  { false }
	, m_FixedQaInitialConditions         ( nlohmann::json::object() )
	, m_FixedQaExecuted                  { false }
	, m_FixedQaHz                        { 0 }
	, m_FixedQaWarmupSteps               { 0 }
	, m_FixedQaDownMask                  { 0 }
	, m_FixedQaPressMask                 { 0 }
	, m_FixedQaUpMask                    { 0 }
	, m_FixedQaHeld                      { VirtualPad::eGameAction::None }
	, m_FixedQaExtraHeld                 { VirtualPad::eGameAction::None }
	, m_FixedQaMove                      {}
	, m_FixedQaRunId                     {}
	, m_FixedQaError                     {}
	, m_HasEditorSceneViewSnapshot       { false }
	, m_WasEditorSceneViewOpen           { false }
#endif
	, m_Crossing                    { false }
	, m_NaturalBossState            { BossState::eID::None }
	, m_NaturalBossElapsed          { 0.0f }
	, m_FinisherSetup               { false }
	, m_FinisherSetupFrame          { 0 }
	, m_FinisherSetupElapsed        { 0.0 }
	, m_FinisherInputSent           { false }
	, m_FinisherSimElapsed          { 0.0f }
	, m_FinisherSetupBossHp         { 0.0f }
	, m_FinisherSawSpecialMove      { false }
	, m_FinisherSawInterrupted      { false }
	, m_FinisherSawPlaying          { false }
	, m_FinisherSawCompleted        { false }
	, m_FinisherReturnedIdle        { false }
	, m_FinisherCompletedFrames     { 0 }
	, m_FinisherIdleFrames          { 0 }
	, m_FinisherCaptureIndex        { 0 }
	, m_Held                        { VirtualPad::eGameAction::None }
	, m_Move                        {}
	, m_Outcome                     { eReplayOutcome::None }
{
}
