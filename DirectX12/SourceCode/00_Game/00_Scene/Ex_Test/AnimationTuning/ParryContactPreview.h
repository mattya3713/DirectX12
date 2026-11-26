#pragma once

#if _DEBUG
#include <array>
#include <filesystem>
#include <memory>
#include <iosfwd>
#include <vector>

#include <DirectXMath.h>

class DirectX12;
class MmdlActor;
class MmdlRenderer;
namespace XSkeleton { struct SkeletalData; }

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/27.
* @brief     : 二体のクリップを同期し、右手の刀で受けて弾く姿勢を検証する.
**********************************************************************************/
class ParryContactPreview final
{
public:
	explicit ParryContactPreview(MmdlRenderer& Renderer);
	~ParryContactPreview();
	ParryContactPreview(const ParryContactPreview&) = delete;
	ParryContactPreview& operator=(const ParryContactPreview&) = delete;

	void Update(DirectX12& Device);
	void Draw(DirectX12& Device);

private:
	struct Blade final
	{
		DirectX::XMFLOAT3 Start;
		DirectX::XMFLOAT3 End;
	};
	struct Frame final
	{
		Blade Boss;
		Blade BossOriginal;
		Blade PlayerOriginal;
		Blade PlayerSolved;
		DirectX::XMFLOAT3 Plan;
		DirectX::XMFLOAT4X4 PlayerHand;
		DirectX::XMFLOAT4X4 BossHand;
		DirectX::XMFLOAT3 Actual;
		DirectX::XMFLOAT3 TargetWrist;
		DirectX::XMFLOAT3 ActualWrist;
		DirectX::XMFLOAT3 TargetElbow;
		DirectX::XMFLOAT3 ActualElbow;
		DirectX::XMFLOAT3 BossSeparation;
		DirectX::XMFLOAT3 BossSurface;
		DirectX::XMFLOAT3 OriginalSurface;
		DirectX::XMFLOAT3 SolvedSurface;
		std::array<float, 3> JointDegrees;
		float BossClipTime;
		float OriginalGap;
		float SolvedGap;
		float WristError;
		float ArmLengthError;
		float OriginalAxisGap;
		float SolvedAxisGap;
		float OtherSwordMotion;
		bool Reachable;
		bool Contact;
	};
	struct Settings final
	{
		Settings() noexcept;
		float Start;
		float Contact;
		float Release;
		float PlayerBladePoint;
		float BossBladePoint;
		float WristPitch;
		float WristYaw;
		float BladeRoll;
		float MaxWristTravel;
		float DeflectAngle;
		float DeflectTime;
		int DeflectDirection;
	};

private:
	void DrawControls();
	void DrawReadout() const;
	void Evaluate(float Time);
	void RefreshContact();
	void CapturePrevious(DirectX12& Device);
	void CaptureNextPose();
	void WriteHeader() const;
	void WriteFrame(std::ostream& Output) const;

	static void CorrectPlayer(void* pContext, const XSkeleton::SkeletalData& Skeleton,
		std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds);
	static void CorrectBoss(void* pContext, const XSkeleton::SkeletalData& Skeleton,
		std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds) noexcept;

private:
	std::unique_ptr<MmdlActor> m_upPlayer; // プレイヤーのプレビュー.
	std::unique_ptr<MmdlActor> m_upBoss;   // ボスのプレビュー.
	Settings m_Settings;                 // 時刻と補正の調整値.
	Frame m_Frame;                       // 現在のフレームの実測.
	Frame m_Contact;                     // 接触予定時刻の実測.
	DirectX::XMMATRIX m_PlayerWorld;      // プレイヤーのモデルとワールドを結ぶ行列.
	DirectX::XMMATRIX m_BossWorld;        // ボスのモデルとワールドを結ぶ行列.
	DirectX::XMMATRIX m_BossHandOriginal; // 逸らす前のボス右手.
	using HandTriangles = std::vector<std::array<DirectX::XMFLOAT3, 3>>;
	HandTriangles m_PlayerHandSurface;   // 右手に付いたモデル表面.
	HandTriangles m_BossHandSurface;     // 右手に付いたモデル表面.
	DirectX::XMFLOAT3 m_PlayerSurfacePoint; // プレイヤーの刀身表面の受け点(右手座標).
	DirectX::XMFLOAT3 m_BossSurfacePoint;   // ボスの刀身表面の接点(右手座標).
	DirectX::XMFLOAT3 m_ContactNormal;     // 接触面からプレイヤー側を向く法線.
	bool m_IsContactSurfaceValid;          // 刀身の分離位置を求められたか.
	std::filesystem::path m_CapturePath; // 一括撮影の出力先.
	float m_Time;                        // 停止・再生する共通時刻.
	float m_Weight;                      // 現在フレームの腕補正の重み.
	int m_Case;                          // 間合いのプリセット番号.
	int m_CaptureIndex;                  // 一括撮影のフレーム番号.
	int m_WarmupFrames;                  // 表示サイズが揃うまでの待機.
	bool m_IsCorrectionEnabled;         // 補正表示の切替.
	bool m_IsPlaying;                   // 自動再生中か.
	bool m_IsContactDirty;              // 接触予定時刻を再評価するか.
	bool m_IsEvaluatingAnchor;          // 接触予定姿勢を測定中か.
	bool m_IsRendered;                  // 現在の姿勢を描画済みか.
	bool m_IsFinished;                  // 一括撮影を終えたか.
};
#endif
