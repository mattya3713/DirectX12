#pragma once

#include <cstdint>

// Behavior Treeのノード評価結果.
enum class NodeStatus : uint8_t
{
	Success = 0, // 成功.
	Failure = 1, // 失敗.
	Running = 2, // 次のTickで再評価.
	_MAX    = 3, // 評価結果の数.
};
