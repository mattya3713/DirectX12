#pragma once

#if _DEBUG
#include <array>
#include <chrono>
#include <fstream>
#include <DirectXMath.h>
#include <Windows.h>

#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/12/03.
* @brief     : 開発用シーンの操作とMotionBricksの姿勢を受け渡す.
**********************************************************************************/
class MotionBricksTrial final
{
public:
	static constexpr size_t BONE_COUNT = 91;

public:
	MotionBricksTrial();
	~MotionBricksTrial();
	MotionBricksTrial(const MotionBricksTrial&) = delete;
	MotionBricksTrial& operator=(const MotionBricksTrial&) = delete;

	// 操作・移動・最新姿勢を更新する.
	void Update(MmdlActor& Actor);

	// 通常アニメーションの後で受信した姿勢を合成する.
	static void Apply(void* pContext, const XSkeleton::SkeletalData& Skeleton,
		std::vector<DirectX::XMMATRIX>& Locals, std::vector<DirectX::XMMATRIX>& Worlds);

	// 地上の現在位置を取得する.
	const DirectX::XMFLOAT3& GetPosition() const noexcept { return m_Position; }

	// カメラ前方の現在の向き.
	float GetYaw() const noexcept { return m_Yaw; }

private:
	struct Bone final
	{
		DirectX::XMFLOAT3 Translation;
		DirectX::XMFLOAT4 Rotation;
	};

	struct Pose final
	{
		DWORD Request;
		float GeneratedSpeed;
		float InferenceMs;
		DWORD ContactMask;
		std::array<Bone, BONE_COUNT> Bones;
	};

	struct Shared final
	{
		char Magic[4];
		volatile LONG PoseSequence;
		volatile LONG CommandSequence;
		volatile LONG Active;
		float Forward;
		float Right;
		float Speed;
		float Facing;
		DWORD Style;
		Pose Sample;
	};

	static_assert(offsetof(Shared, Sample) == 36 && offsetof(Pose, Bones) == 16 && sizeof(Bone) == 28);

	// ゲーム側の最新の要求を書き込む.
	void Send(float Forward, float Right, float Speed, float Facing) noexcept;

	// 書き込み中でない姿勢を取得する.
	void Read() noexcept;

private:
	HANDLE m_Mapping; // 生成側の共有メモリ.
	Shared* m_pShared; // 共有領域への非所有参照.
	Pose m_Pose; // 採用した姿勢.
	std::chrono::steady_clock::time_point m_PoseAt; // 最新姿勢の受信時刻.
	DirectX::XMFLOAT3 m_Position; // シーン内で実際に移動した位置.
	DirectX::XMFLOAT3 m_PreviousLeft; // 前の計測での左つま先.
	DirectX::XMFLOAT3 m_PreviousRight; // 前の計測での右つま先.
	std::ofstream m_Log; // 検証用CSV.
	LONG m_Sequence; // 最新姿勢の連番.
	DWORD m_Frame; // 更新番号.
	DWORD m_PreviousContacts; // 前の姿勢の接地.
	float m_Yaw; // カメラ基準の向き.
	bool m_IsEnabled; // 生成を使う設定.
	bool m_IsCombat; // 戦闘歩行を指定中か.
	bool m_IsFresh; // 描画で受信姿勢を使うか.
	bool m_IsFixedInput; // 検証用の固定入力を使うか.
	int m_ClipSlot; // フォールバックの方向別クリップ.
};
#endif