#pragma once

#include <cerrno>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

namespace PlaytestRecorderCsv {

/**********************************************************
* @brief     : 重複しない名前で保存先を開く.
* @param[in] : BasePath 拡張子を除いた保存先.
* @param[out]: OutPath  実際に開いた保存先.
* @return    : 開いたファイル. 失敗時はnullptr.
**********************************************************/
inline std::FILE* OpenUnique(const std::string& BasePath, std::string& OutPath)
{
	for (unsigned int index = 0; index < 10000; ++index) {
		std::string path = BasePath;
		if (index != 0) { path += "_" + std::to_string(index); }
		path += ".csv";
		std::FILE* p_file{};
		const errno_t error = fopen_s(&p_file, path.c_str(), "wx");
		if (error == 0) {
			OutPath = std::move(path);
			return p_file;
		}
		if (error != EEXIST) { return nullptr; }
	}
	return nullptr;
}

/**********************************************************
* @brief     : 記録行を書き出す.
* @param[in] : File   書き込み先.
* @param[in] : Lines  記録行.
* @return    : 書き込みに成功したか.
**********************************************************/
inline bool WriteLines(std::FILE* File, const std::vector<std::string>& Lines)
{
	for (const std::string& line : Lines) {
		if (std::fwrite(line.data(), 1, line.size(), File) != line.size()
			|| std::fputc('\n', File) == EOF) { return false; }
	}
	return true;
}

}
