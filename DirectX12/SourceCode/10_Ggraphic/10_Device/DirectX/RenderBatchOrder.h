#pragma once

#include <cstdint>
#include <vector>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/24.
* @brief     : 描画コマンドリストの実行順を組み立てる.
**********************************************************************************/

class RenderBatchOrder final
{
public:
	static constexpr uint32_t MainFirst    = 0; // 前半.
	static constexpr uint32_t MainDeferred = 1; // 後半.
	static constexpr uint32_t MainFinal    = 2; // 終端.
	static constexpr uint32_t ParallelBase = 3; // 並列スロットの起点.

public:
	RenderBatchOrder() = delete;

	/**********************************************************
	* @brief     : Close済みのリストを実行順に並べる.
	* @param[in] : pParallelSlotClosed Close済みフラグ. nullptrなら並列リストなし.
	* @param[in] : SlotCount           並列スロット数.
	* @return    : std::vector<uint32_t> 実行順のリストID.
	**********************************************************/
	static std::vector<uint32_t> Build(const bool* pParallelSlotClosed, uint32_t SlotCount)
	{
		std::vector<uint32_t> order{};
		order.reserve(3 + SlotCount);
		order.push_back(MainFirst);

		if (pParallelSlotClosed != nullptr) {
			for (uint32_t slot{}; slot + 1 < SlotCount; ++slot) {
				if (pParallelSlotClosed[slot]) { order.push_back(ParallelBase + slot); }
			}
		}

		order.push_back(MainDeferred);

		// 最後の並列リストは後半の後、PRESENT遷移の前に実行する.
		if (pParallelSlotClosed != nullptr && SlotCount > 0 && pParallelSlotClosed[SlotCount - 1]) {
			order.push_back(ParallelBase + (SlotCount - 1));
		}

		order.push_back(MainFinal);
		return order;
	}
};