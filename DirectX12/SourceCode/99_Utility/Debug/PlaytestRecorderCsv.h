#pragma once

#include <ostream>
#include <string>
#include <vector>

namespace PlaytestRecorderCsv {

/**********************************************************
* @brief     : 記録行を書き出す.
* @param[in] : Stream 書き込み先.
* @param[in] : Lines  記録行.
* @return    : 書き込みに成功したか.
**********************************************************/
inline bool WriteLines(std::ostream& Stream, const std::vector<std::string>& Lines)
{
	for (const std::string& line : Lines) {
		Stream << line << '\n';
	}
	return static_cast<bool>(Stream);
}

}
