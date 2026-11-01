#pragma once

#if _DEBUG

#include <memory>
#include <filesystem>
#include <string>
#include <vector>

#include "00_Game/00_Scene/00_Base/SceneBase.h"

class DebugGrid;
class MmdlActor;
class MmdlRenderer;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/10/09.
* @brief     : Playerの移動クリップを並べて確認するデバッグシーン.
**********************************************************************************/
class MotionCompareScene final : public SceneBase
{
public:
	explicit MotionCompareScene(bool Sequence = false);
	~MotionCompareScene() override;

	void Initialize() override;
	void Create() override;
	void Update() override;
	void LateUpdate() override;
	void Draw() override;

private:
	void DrawControls();
	void RestartClips();
	void UpdateCamera();
	void CaptureProbeFrame();
	void FailProbe(const char* Message) noexcept;
	void StartSequenceClip(int Index);
	void DrawSequenceControls();
	void SwitchCompareClips(const std::string& Clip);
	void UpdateDeadBlendProbeTransitions();
	void AppendDeadBlendProbeFrame();

	std::shared_ptr<MmdlRenderer> m_pMmdlRenderer;
	std::unique_ptr<MmdlActor> m_upBaselineActor;
	std::unique_ptr<MmdlActor> m_upCandidateActor;
	std::unique_ptr<DebugGrid> m_upDebugGrid;
	std::vector<std::string> m_BaselineOptions;
	std::vector<std::string> m_CandidateOptions;
	std::string m_BaselineClip = "player_run";
	std::string m_CandidateClip = "player_run_speed8_stride_v4";
	std::string m_LoadError;
	float m_PlaybackSpeed = 1.0f;
	float m_ScrubSeconds = 0.0f;
	float m_ViewYawDegrees = 0.0f;
	float m_ActorScale = 1.0f;
	float m_Travel = 0.0f;
	float m_MoveSpeed = 8.0f;
	float m_GaitReferenceSpeed = 8.0f;
	bool m_LinkGaitSpeed = true;
	bool m_MotionMatching = false;
	bool m_FootIKEnabled = false;
	bool m_ShowFootMarkers = true;
	bool m_Paused = false;
	unsigned int m_FootSamples = 0;
	unsigned int m_LockedSamples[2]{};
	float m_MaxAnchorError[2]{};
	std::filesystem::path m_ProbeDirectory;
	unsigned int m_ProbeFrameIndex = 0;
	unsigned int m_ProbeFrameCount = 60;
	unsigned int m_ProbeCaptureStride = 1;
	unsigned int m_ProbeWarmupFrames = 2;
	float m_ProbeStepSeconds = 1.0f / 30.0f;
	bool m_ProbeRequested = false;
	bool m_ProbeEnabled = false;
	bool m_ProbeFinished = false;
	bool m_ProbeMatchingInitialized = false;
	bool m_ProbeOneShot = false;
	bool m_ProbeRendered = false;
	bool m_SequenceEnabled = false;
	bool m_SequenceSamplePoses = false;
	bool m_SequencePaused = false;
	int m_SequenceIndex = 0;
	float m_SequenceSeconds = 0.0f;
	bool m_SequenceAtEnd = false;
	unsigned int m_SequenceCycles = 0;
	std::vector<std::string> m_SequenceClips;
	std::vector<std::string> m_ReviewClips;
	bool m_DeadBlendRightEnabled = false;
	bool m_DeadBlendProbe = false;
	bool m_DeadBlendBaseline = false;
	float m_DeadBlendBaseSpeed = 0.0f;
};

#endif
