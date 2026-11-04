#pragma once
#include "VMDStructHeader.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/04.
* @brief     : VMDモーションデータの読み込み.
**********************************************************************************/
class VMDLoader final
{
public:
	// VMDファイルを読み込む.
	static VMD::MotionData Load(const std::string& filepath);

private:
	/**********************************************************
	* @brief      : 固定長の文字列を読み込む.
	* @param[in]  : ifs        読込中のファイル.
	* @param[out] : buffer     読込先. 終端用に1バイト多く確保する.
	* @param[in]  : bufferSize ファイルから読み込むバイト数.
	**********************************************************/
	static void ReadString(std::ifstream& ifs, char* buffer, size_t bufferSize);
};
