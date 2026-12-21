#pragma once

#if _DEBUG

#include <memory>
#include <filesystem>
#include <string>
#include <vector>
#include <DirectXMath.h>

#include "00_Game/00_Scene/00_Base/SceneBase.h"

class DebugGrid;
class MmdlActor;
class MmdlRenderer;
class MotionBricksTrial;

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
	// 撮影の失敗を記録する.
	void FailProbe(const char* Message) noexcept;
	// 撮影結果を保存する.
	void CaptureProbeFrame();
	// 比較中のクリップを先頭から再生する.
	void RestartClips();
	// 比較中のクリップを切り替える.
	void SwitchCompareClips(const std::string& Clip);
	// ブレンド比較の切り替えを進める.
	void UpdateDeadBlendProbeTransitions();
	// ブレンド比較の結果を記録する.
	void AppendDeadBlendProbeFrame();
	// 比較用の操作画面を描画する.
	void DrawControls();
	// 指定した順番のクリップを再生する.
	void StartSequenceClip(int Index);
	// 連続再生用の操作画面を描画する.
	void DrawSequenceControls();
	// カメラを移動量と角度に合わせる.
	void UpdateCamera();
	// 連続再生中の姿勢を更新する.
	void UpdateSequencePose(const DirectX::XMMATRIX& ModelScale);
	/**********************************************************
	* @brief     : 比較中の左右の姿勢と接地の記録を更新する.
	* @param[in] : ModelScale 拡大行列.
	* @param[in] : HoldProbeStart 撮影の先頭姿勢を保持するか.
	**********************************************************/
	void UpdateComparePoses(const DirectX::XMMATRIX& ModelScale, bool HoldProbeStart);

private:
	std::shared_ptr<MmdlRenderer> m_spMmdlRenderer; // モデル描画.
	std::unique_ptr<MmdlActor> m_upBaselineActor;   // 比較元のモデル.
	std::unique_ptr<MmdlActor> m_upCandidateActor;  // 比較先のモデル.
	std::unique_ptr<DebugGrid> m_upDebugGrid;       // 床の目盛り.
	std::unique_ptr<MotionBricksTrial> m_upMotionBricks; // 開発用の入力・姿勢比較.

	std::vector<std::string> m_CompareOptions; // 左右で共通のクリップ候補.
	std::string m_BaselineClip;                // 比較元のクリップ.
	std::string m_CandidateClip;               // 比較先のクリップ.
	std::string m_LoadError;                   // 読込・撮影時のエラー.

	float m_PlaybackSpeed;      // 手動の再生速度.
	float m_ScrubSeconds;       // 停止中の再生位置(秒).
	float m_ViewYawDegrees;     // カメラの向き(度).
	float m_ActorScale;         // モデルの拡大率.
	float m_Travel;             // 移動距離.
	float m_MoveSpeed;          // 移動速度.
	float m_GaitReferenceSpeed; // 歩幅に対する基準速度.
	bool m_IsLinkGaitSpeed;     // 移動速度に再生速度を合わせる.
	bool m_IsMotionMatching;    // モーションマッチングを使う.
	bool m_IsFootIKEnabled;     // 足IKを使う.
	bool m_IsShowFootMarkers;   // 足のマーカーを表示する.
	bool m_IsPaused;            // 再生停止中.

	unsigned int m_FootSamples;      // 足の計測数.
	unsigned int m_LockedSamples[2]; // 左右の足の接地数.
	float m_MaxAnchorError[2];       // 左右の足の最大接地誤差.

	std::filesystem::path m_ProbeDirectory; // 撮影結果の保存先.
	unsigned int m_ProbeFrameIndex;         // 現在の撮影フレーム.
	unsigned int m_ProbeFrameCount;         // 撮影するフレーム数.
	unsigned int m_ProbeCaptureStride;      // 撮影間隔.
	unsigned int m_ProbeWarmupFrames;       // 撮影前の準備フレーム数.
	float m_ProbeStepSeconds;               // 撮影時の更新間隔(秒).
	bool m_IsProbeRequested;                // 撮影の要求あり.
	bool m_IsProbeEnabled;                  // 撮影中.
	bool m_IsProbeFinished;                 // 撮影終了.
	bool m_IsProbeMatchingInitialized;      // 初回のモーション検索済み.
	bool m_IsProbeOneShot;                  // クリップを繰り返さず再生する.
	bool m_IsProbeRendered;                 // 現在のフレームを描画済み.

	bool m_IsSequenceEnabled;                 // 連続再生を使う.
	bool m_IsSequenceSamplePoses;             // 各クリップの代表姿勢を撮影する.
	bool m_IsSequencePaused;                  // 連続再生を停止中.
	int m_SequenceIndex;                      // 再生中のクリップ番号.
	float m_SequenceSeconds;                  // クリップの再生位置(秒).
	bool m_IsSequenceAtEnd;                   // クリップの終端に到達.
	unsigned int m_SequenceCycles;            // 連続再生の周回数.
	std::vector<std::string> m_SequenceClips; // 連続再生するクリップ.
	std::vector<std::string> m_ReviewClips;   // 調整が必要なクリップ.

	bool m_IsDeadBlendRightEnabled; // 比較先でブレンドを使う.
	bool m_IsDeadBlendProbe;        // ブレンド比較を撮影する.
	bool m_IsDeadBlendBaseline;     // ブレンド無効の比較を撮影する.
	float m_DeadBlendBaseSpeed;     // ブレンド比較の基準速度.
};

#endif
