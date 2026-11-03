#pragma once

#include <DirectXMath.h>
#include <cstdint>
#include <string>
#include <vector>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/12.
* @brief     : ボーン階層・スキニング・アニメーションのデータ.
**********************************************************************************/

namespace XSkeleton {

	static constexpr int32_t NoParentIndex = -1;

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/12.
	* @brief     : 階層を構成するボーンの名前とバインド姿勢.
	**********************************************************************************/
	struct Bone
	{
		std::string Name;
		int32_t ParentIndex = NoParentIndex;

		// 親ボーン基準のバインド姿勢.
		DirectX::XMFLOAT4X4 LocalBindMatrix { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
	};

	// オフセット行列はメッシュとボーンの組ごとに異なるため、同じボーンでもスロットを分ける.
	// 頂点のBoneIndicesはBonesではなく、この配列のインデックスを持つ.
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/12.
	* @brief     : メッシュとボーンを結び付けるスキニング情報.
	**********************************************************************************/
	struct SkinSlot
	{
		int32_t BoneIndex = -1; // Bones配列内のIndex(このスロットが従う階層上のボーン).
		DirectX::XMFLOAT4X4 OffsetMatrix { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
		DirectX::XMFLOAT4X4 MeshTransform { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 }; // このスロットを持つMeshの共通空間変換.
	};

	// 時刻付きキー値(回転はクォータニオン(x,y,z,w)、拡縮・移動は(x,y,z)を使う).
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/12.
	* @brief     : 時刻と値を持つアニメーションキー.
	**********************************************************************************/
	template<typename T>
	struct TimedKey
	{
		uint32_t Time = 0;
		T        Value {};
	};

	// 1つのボーンに対する回転/拡縮/移動のキーフレーム列(出現しない種類は空のまま).
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/12.
	* @brief     : 一つのボーンに対するアニメーションキー.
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
	* @brief     : アニメーションのトラックと再生時間.
	**********************************************************************************/
	struct AnimationClip
	{
		std::string Name;
		std::vector<BoneAnimation> BoneAnimations;
		uint32_t MaxTime = 0; // 全キーの中の最大time(クリップの長さの目安. 単位はファイル依存の時間軸).
	};

	// モデル1体ぶんのボーン階層+GPUスキニング用スロット+アニメーションクリップ一式.
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/12.
	* @brief     : モデルの骨格とアニメーション.
	**********************************************************************************/
	struct SkeletalData
	{
		std::vector<Bone> Bones;
		std::vector<SkinSlot> SkinSlots; // GPUのボーン行列バッファはこの数ぶん.
		std::vector<AnimationClip> Clips;
		std::vector<DirectX::XMFLOAT4X4> VertexTransforms; // ModelData.Verticesと同じ順序の共通空間変換.
		uint32_t TicksPerSecond = 4800; // AnimTicksPerSecond(ファイルに無ければ既定値4800を使う).

		// 名前からボーン番号を取得する(見つからない場合は-1).
		int32_t FindBoneIndex(const std::string& Name) const noexcept
		{
			for (size_t i{ 0 }; i < Bones.size(); ++i)
			{
				if (Bones[i].Name == Name) { return static_cast<int32_t>(i); }
			}
			return -1;
		}
	};

} // namespace XSkeleton
