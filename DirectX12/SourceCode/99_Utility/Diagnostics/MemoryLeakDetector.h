#pragma once

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/09.
* @brief     : 静的オブジェクトの破棄後にCRTヒープのリークを検査する.
**********************************************************************************/

namespace Diagnostics {

	// Debug版でCRTの終了時リーク検査を有効にする.
	void EnableMemoryLeakCheck() noexcept;

} // namespace Diagnostics
