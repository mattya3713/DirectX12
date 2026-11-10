#pragma once

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <set>
#include <utility>
#include <vector>

#include "30_Asset/Parser/ModelData.h"
#include "MMdlSkeletonData.h"

// 頂点の識別にfloatのビット表現を使う.
static_assert(sizeof(float) == sizeof(uint32_t), "vertex signature requires 32-bit float");

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : 停止時の靴底補正に使う頂点を選ぶ.
**********************************************************************************/
class StopSoleSelection final
{
public:
	StopSoleSelection() = delete;

	/**********************************************************
	* @brief     : 左右の足に影響される頂点を選ぶ.
	* @param[in] : Model       選択対象の頂点とインデックス.
	* @param[in] : Skeleton    ボーンとスキンスロット.
	* @param[in] : LeftAnkle   左足首のボーン番号.
	* @param[in] : LeftToe     左つま先のボーン番号.
	* @param[in] : RightAnkle  右足首のボーン番号.
	* @param[in] : RightToe    右つま先のボーン番号.
	* @param[out]: OutVertices 左右それぞれの頂点番号.
	* @return    : bool        両足の頂点を選択できた場合はtrue.
	**********************************************************/
	static bool Build(const Model::ModelData& Model, const XSkeleton::SkeletalData& Skeleton,
		int LeftAnkle, int LeftToe, int RightAnkle, int RightToe, std::vector<int>(&OutVertices)[2])
	{
		OutVertices[0].clear();
		OutVertices[1].clear();
		const size_t bone_count{ Skeleton.Bones.size() };
		const size_t slot_count{ Skeleton.SkinSlots.size() };
		if (bone_count == 0 || slot_count == 0) { return false; }
		const int ankle[2]{ LeftAnkle, RightAnkle };
		const int toe[2]{ LeftToe, RightToe };
		for (int side = 0; side < 2; ++side)
		{
			if (ankle[side] < 0 || toe[side] < 0) { return false; }
			if (static_cast<size_t>(ankle[side]) >= bone_count) { return false; }
			if (static_cast<size_t>(toe[side]) >= bone_count) { return false; }
		}
		if (Model.Vertices.empty() || Model.Indices.empty()) { return false; }
		for (const uint32_t index : Model.Indices)
		{
			if (index >= Model.Vertices.size()) { return false; }
		}
		std::vector<char> seen(Model.Vertices.size(), 0);
		std::vector<int> vertices[2];
		// 位置と影響が完全に同じ頂点は同じ結果になるため、側ごとに最初の1つだけ残す.
		std::set<std::array<uint32_t, 11>> signatures[2];
		for (const uint32_t index : Model.Indices)
		{
			if (seen[index] != 0) { continue; }
			seen[index] = 1;
			const Model::Vertex& vertex = Model.Vertices[index];
			if (!std::isfinite(vertex.Position.x) || !std::isfinite(vertex.Position.y) || !std::isfinite(vertex.Position.z)) { return false; }
			float weight[4]{};
			uint32_t slot[4]{};
			int bone_indices[4]{};
			float positive_sum{ 0.0f };
			for (int k = 0; k < 4; ++k)
			{
				const float influence{ vertex.BoneWeights[k] };
				if (!std::isfinite(influence) || influence < 0.0f) { return false; }
				if (influence <= 0.0f) { continue; }
				// BoneIndicesは骨格ではなくSkinSlotの索引.
				const uint32_t skin_slot{ vertex.BoneIndices[k] };
				if (skin_slot >= slot_count) { return false; }
				const int bone{ Skeleton.SkinSlots[skin_slot].BoneIndex };
				if (bone < 0 || static_cast<size_t>(bone) >= bone_count) { return false; }
				weight[k] = influence;
				slot[k] = skin_slot;
				bone_indices[k] = bone;
				positive_sum += influence;
			}
			if (!std::isfinite(positive_sum) || positive_sum <= 0.0001f) { return false; }
			for (int side = 0; side < 2; ++side)
			{
				float side_weight{ 0.0f };
				for (int k = 0; k < 4; ++k)
				{
					if (weight[k] <= 0.0f) { continue; }
					const int bone{ bone_indices[k] };
					if (bone == toe[side] || bone == ankle[side]) { side_weight += weight[k]; }
				}
				if (side_weight / positive_sum >= 0.5f)
				{
					std::array<uint32_t, 11> signature{};
					std::memcpy(&signature[0], &vertex.Position.x, sizeof(uint32_t));
					std::memcpy(&signature[1], &vertex.Position.y, sizeof(uint32_t));
					std::memcpy(&signature[2], &vertex.Position.z, sizeof(uint32_t));
					// 重み0のスロットは上のループで索引0・+0.0fに揃えてある.
					for (int k = 0; k < 4; ++k)
					{
						signature[3 + k] = slot[k];
						std::memcpy(&signature[7 + k], &weight[k], sizeof(uint32_t));
					}
					if (signatures[side].insert(signature).second) { vertices[side].push_back(static_cast<int>(index)); }
				}
			}
		}
		if (vertices[0].empty() || vertices[1].empty()) { return false; }
		OutVertices[0] = std::move(vertices[0]);
		OutVertices[1] = std::move(vertices[1]);
		return true;
	}
};
