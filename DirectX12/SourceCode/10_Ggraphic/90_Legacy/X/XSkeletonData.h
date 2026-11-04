#pragma once

#include<DirectXMath.h>
#include<cstdint>
#include<string>
#include<vector>

namespace XSkeleton {

	static constexpr int32_t NoParentIndex = -1;

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/12.
	* @brief     : Xファイルのボーン階層を表す.
	**********************************************************************************/
	struct Bone
	{
		std::string Name;
		int32_t ParentIndex = NoParentIndex;

		// 親ボーンからの相対変換(そのFrameのFrameTransformMatrix. バインドポーズ).
		DirectX::XMFLOAT4X4 LocalBindMatrix { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/12.
	* @brief     : メッシュとボーンの組に対応するスキニング行列の情報.
	**********************************************************************************/
	// オフセット行列は同じボーンでもメッシュごとに異なりうる.
	struct SkinSlot
	{
		int32_t BoneIndex = -1; // Bones配列内のIndex(このスロットが従う階層上のボーン).
		DirectX::XMFLOAT4X4 OffsetMatrix { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/12.
	* @brief     : アニメーションの時刻と値.
	**********************************************************************************/
	template<typename T>
	struct TimedKey
	{
		uint32_t Time = 0;
		T        Value {};
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/12.
	* @brief     : ボーン1つ分の回転・拡縮・移動のキー列.
	**********************************************************************************/
	struct BoneAnimation
	{
		int32_t BoneIndex = -1;
		std::vector<TimedKey<DirectX::XMFLOAT4>> RotationKeys; // クォータニオン(x,y,z,w).
		std::vector<TimedKey<DirectX::XMFLOAT3>> ScaleKeys;
		std::vector<TimedKey<DirectX::XMFLOAT3>> PositionKeys;
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/12.
	* @brief     : 名前付きアニメーションのキー列.
	**********************************************************************************/
	struct AnimationClip
	{
		std::string Name;
		std::vector<BoneAnimation> BoneAnimations;
		uint32_t MaxTime = 0; // 全キーの中の最大time(クリップの長さの目安. 単位はファイル依存の時間軸).
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/12.
	* @brief     : モデルのボーン階層とアニメーションを保持する.
	**********************************************************************************/
	struct SkeletalData
	{
		std::vector<Bone> Bones;
		std::vector<SkinSlot> SkinSlots; // 頂点のBoneIndicesが参照するスキニング行列.
		std::vector<AnimationClip> Clips;
		uint32_t TicksPerSecond = 4800; // AnimTicksPerSecond(ファイルに無ければ既定値4800を使う).

		// 名前からボーンの番号を探す.
		int32_t FindBoneIndex(const std::string& Name) const noexcept
		{
			for (size_t i = 0; i < Bones.size(); ++i)
			{
				if (Bones[i].Name == Name) { return static_cast<int32_t>(i); }
			}
			return -1;
		}
	};

} // namespace XSkeleton
