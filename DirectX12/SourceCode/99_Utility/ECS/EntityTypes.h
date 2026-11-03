#pragma once

#include <cstdint>

namespace ECS {

	constexpr std::uint32_t kInvalidIndex      = 0xFFFFFFFF;
	constexpr std::uint32_t kFirstGeneration   = 1;

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/23.
	* @brief     : IndexとGenerationで識別するEntityの参照.
	**********************************************************************************/
	struct Entity final
	{
		std::uint32_t Index      = kInvalidIndex; // 登録位置.
		std::uint32_t Generation = 0;             // 再利用時に更新する世代.

		bool IsValid() const noexcept { return Index != kInvalidIndex && Generation != 0; }
	};

	inline bool operator==(const Entity& A, const Entity& B) noexcept { return A.Index == B.Index && A.Generation == B.Generation; }
	inline bool operator!=(const Entity& A, const Entity& B) noexcept { return !(A == B); }

} // namespace ECS
