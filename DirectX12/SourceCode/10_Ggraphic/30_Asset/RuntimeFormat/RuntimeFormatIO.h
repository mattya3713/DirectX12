#pragma once

#include "RuntimeFormat.h"

#include <filesystem>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/15.
* @brief     : ランタイムモデルフォーマットのバイナリ入出力.
**********************************************************************************/

namespace RuntimeFormatIO {

	/**********************************************************
	* @brief     : MMAT形式でマテリアルを書き出す.
	* @param[in] : FilePath ファイルのパス.
	* @param[in] : Data     書き出すマテリアル.
	* @return    : 処理に成功したか.
	**********************************************************/
	bool WriteMmat(const std::filesystem::path& FilePath, const RuntimeFormat::MmatData& Data);

	/**********************************************************
	* @brief     : MMAT形式のマテリアルを読み込む.
	* @param[in] : FilePath ファイルのパス.
	* @param[out]: OutData  読み込んだマテリアル.
	* @return    : 処理に成功したか.
	**********************************************************/
	bool ReadMmat(const std::filesystem::path& FilePath, RuntimeFormat::MmatData& OutData);

	/**********************************************************
	* @brief     : MSTC形式で静的メッシュを書き出す.
	* @param[in] : FilePath ファイルのパス.
	* @param[in] : Data     書き出すメッシュ.
	* @return    : 書き出しに成功した場合はtrue.
	**********************************************************/
	bool WriteMstc(const std::filesystem::path& FilePath, const RuntimeFormat::MstcData& Data);

	/**********************************************************
	* @brief     : MSTC形式の静的メッシュを読み込む.
	* @param[in] : FilePath ファイルのパス.
	* @param[out]: OutData  読み込んだメッシュ.
	* @return    : 読み込みに成功した場合はtrue.
	**********************************************************/
	bool ReadMstc(const std::filesystem::path& FilePath, RuntimeFormat::MstcData& OutData);

	/**********************************************************
	* @brief     : MSKN形式でスキニングメッシュを書き出す.
	* @param[in] : FilePath ファイルのパス.
	* @param[in] : Data     書き出すメッシュ.
	* @return    : 書き出しに成功した場合はtrue.
	**********************************************************/
	bool WriteMskn(const std::filesystem::path& FilePath, const RuntimeFormat::MsknData& Data);

	/**********************************************************
	* @brief     : MSKN形式のスキニングメッシュを読み込む.
	* @param[in] : FilePath ファイルのパス.
	* @param[out]: OutData  読み込んだメッシュ.
	* @return    : 読み込みに成功した場合はtrue.
	**********************************************************/
	bool ReadMskn(const std::filesystem::path& FilePath, RuntimeFormat::MsknData& OutData);

	/**********************************************************
	* @brief     : MCLP形式でアニメーションを書き出す.
	* @param[in] : FilePath ファイルのパス.
	* @param[in] : Data     書き出すアニメーション.
	* @return    : 書き出しに成功した場合はtrue.
	**********************************************************/
	bool WriteMclp(const std::filesystem::path& FilePath, const RuntimeFormat::MclpData& Data);

	/**********************************************************
	* @brief     : MCLP形式のアニメーションを読み込む.
	* @param[in] : FilePath ファイルのパス.
	* @param[out]: OutData  読み込んだアニメーション.
	* @return    : 読み込みに成功した場合はtrue.
	**********************************************************/
	bool ReadMclp(const std::filesystem::path& FilePath, RuntimeFormat::MclpData& OutData);

} // namespace RuntimeFormatIO
