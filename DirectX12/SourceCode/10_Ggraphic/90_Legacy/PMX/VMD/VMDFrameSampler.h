#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>
#include <vector>
#include "VMDStructHeader.h"

namespace VMD {
	/**********************************************************
	* @brief      : 再生時刻を挟むキーフレームの番号を求める.
	* @param[in]  : Frames フレーム番号順のキー.
	* @param[in]  : Time   再生時刻 (フレーム単位).
	* @return     : 前後の番号. キーが空なら値なし.
	**********************************************************/
	inline std::optional<std::pair<std::size_t, std::size_t>> FindFrameInterval(
		const std::vector<BoneFrame>& Frames, float Time)
	{
		if (Frames.empty()) { return std::nullopt; }
		const auto next = std::lower_bound(Frames.begin(), Frames.end(), Time,
			[](const BoneFrame& frame, float time) { return static_cast<float>(frame.FrameNo) < time; });
		if (next == Frames.begin()) { return std::pair<std::size_t, std::size_t>{ 0, 0 }; }
		if (next == Frames.end()) { return std::pair<std::size_t, std::size_t>{ Frames.size() - 1, Frames.size() - 1 }; }
		const auto index = static_cast<std::size_t>(next - Frames.begin());
		return std::pair<std::size_t, std::size_t>{ index - 1, index };
	}
}
