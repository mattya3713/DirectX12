#pragma once

#include <filesystem>
#include <string>
#include <vector>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/15.
* @brief     : PMX/X/VMDをランタイム形式へ変換するオフラインAPI.
**********************************************************************************/

namespace RuntimeConverter {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/15.
	* @brief     : 変換結果と警告.
	**********************************************************************************/
	struct ConversionResult {
		bool Success = false;              // 変換成功.
		std::string Error;                 // エラー内容.
		std::vector<std::string> Warnings; // 警告一覧.
	};

	/**********************************************************
	* @brief     : PMXと任意のVMDを変換する.
	* @param[in] : PmxPath         PMXのパス.
	* @param[in] : VmdPath         VMDのパス. 空なら省略.
	* @param[in] : OutputDirectory 出力先.
	* @return    : ConversionResult 変換結果と警告.
	**********************************************************/
	ConversionResult ConvertPmx(const std::filesystem::path& PmxPath, const std::filesystem::path& VmdPath, const std::filesystem::path& OutputDirectory);
	/**********************************************************
	* @brief     : Xモデルとアニメーションを変換する.
	* @param[in] : XPath           Xファイルのパス.
	* @param[in] : OutputDirectory 出力先.
	* @return    : ConversionResult 変換結果と警告.
	**********************************************************/
	ConversionResult ConvertX(const std::filesystem::path& XPath, const std::filesystem::path& OutputDirectory);
	/**********************************************************
	* @brief     : Xモデルから静的メッシュを生成する.
	* @param[in] : XPath             Xファイルのパス.
	* @param[in] : OutputDirectory   メッシュの出力先.
	* @param[in] : MaterialDirectory マテリアルの出力先. 空ならメッシュと同じ.
	* @return    : ConversionResult   変換結果と警告.
	**********************************************************/
	// マテリアルパスはファイル名のみ記録し、実行時に解決する.
	ConversionResult ConvertXStatic(const std::filesystem::path& XPath, const std::filesystem::path& OutputDirectory,
		const std::filesystem::path& MaterialDirectory = {});

} // namespace RuntimeConverter
