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

private:
	std::shared_ptr<MmdlRenderer> m_pMmdlRenderer;
	std::unique_ptr<MmdlActor> m_upBaselineActor;
	std::unique_ptr<MmdlActor> m_upCandidateActor;
	std::unique_ptr<DebugGrid> m_upDebugGrid;
	std::vector<std::string> m_BaselineOptions;
	std::vector<std::string> m_CandidateOptions;
	std::string m_BaselineClip;
	std::string m_CandidateClip;
	std::string m_LoadError;
	float m_PlaybackSpeed;
	float m_ScrubSeconds;
	float m_ViewYawDegrees;
	float m_ActorScale;
	float m_Travel;
	float m_MoveSpeed;
	float m_GaitReferenceSpeed;
	bool m_LinkGaitSpeed;
	bool m_MotionMatching;
	bool m_FootIKEnabled;
	bool m_ShowFootMarkers;
	bool m_Paused;
	unsigned int m_FootSamples;
	unsigned int m_LockedSamples[2];
	float m_MaxAnchorError[2];
	std::filesystem::path m_ProbeDirectory;
	unsigned int m_ProbeFrameIndex;
	unsigned int m_ProbeFrameCount;
	unsigned int m_ProbeCaptureStride;
	unsigned int m_ProbeWarmupFrames;
	float m_ProbeStepSeconds;
	bool m_ProbeRequested;
	bool m_ProbeEnabled;
	bool m_ProbeFinished;
	bool m_ProbeMatchingInitialized;
	bool m_ProbeOneShot;
	bool m_ProbeRendered;
	bool m_SequenceEnabled;
	bool m_SequenceSamplePoses;
	bool m_SequencePaused;
	int m_SequenceIndex;
	float m_SequenceSeconds;
	bool m_SequenceAtEnd;
	unsigned int m_SequenceCycles;
	std::vector<std::string> m_SequenceClips;
	std::vector<std::string> m_ReviewClips;
	bool m_DeadBlendRightEnabled;
	bool m_DeadBlendProbe;
	bool m_DeadBlendBaseline;
	float m_DeadBlendBaseSpeed;
};

#endif
