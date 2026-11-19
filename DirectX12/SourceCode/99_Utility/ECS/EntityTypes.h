#pragma once

#include <cstdint>

namespace ECS {

	constexpr std::uint32_t INVALID_INDEX      = 0xFFFFFFFF;
	constexpr std::uint32_t FIRST_GENERATION   = 1;

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : IndexとGenerationで識別するEntityの参照.
	**********************************************************************************/
	struct Entity final
	{
		std::uint32_t Index      = INVALID_INDEX; // 登録位置.
		std::uint32_t Generation = 0;             // 再利用時に更新する世代.

		bool IsValid() const noexcept { return Index != INVALID_INDEX && Generation != 0; }
	};

	/**********************************************************
	* @brief     : 2つのEntityが同一かを判定する.
	* @param[in] : A 比較するEntity.
	* @param[in] : B 比較するEntity.
	* @return    : bool IndexとGenerationの両方が一致する場合にtrue.
	**********************************************************/
	inline bool operator==(const Entity& A, const Entity& B) noexcept { return A.Index == B.Index && A.Generation == B.Generation; }

	/**********************************************************
	* @brief     : 2つのEntityが同一でないかを判定する.
	* @param[in] : A 比較するEntity.
	* @param[in] : B 比較するEntity.
	* @return    : bool IndexとGenerationのいずれかが異なる場合にtrue.
	**********************************************************/
	inline bool operator!=(const Entity& A, const Entity& B) noexcept { return !(A == B); }

} // namespace ECS
