#pragma once

#include "IModelParser.h"
#include "../RuntimeModel/MMdl/MMdlSkeletonData.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/11.
* @brief     : テキスト形式の.xから共通メッシュと骨格を読み込む.
**********************************************************************************/

class XParser final : public IModelParser
{
public:
	/**********************************************************
	* @brief      : Xファイルからメッシュを読み込む.
	* @param[in]  : FilePath 読み込むファイル.
	* @param[out] : OutData  読み込んだモデルデータ.
	* @return     : 読込に成功した場合はtrue.
	* @throw      : std::runtime_error 開けない・ヘッダー不正・Meshなし・文字列未終端の場合.
	**********************************************************/
	bool Load(const std::string& FilePath, Model::ModelData& OutData) override;

	/**********************************************************
	* @brief      : Xファイルからメッシュと骨格を読み込む.
	* @param[in]  : FilePath    読み込むファイル.
	* @param[out] : OutData     読み込んだモデルデータ.
	* @param[out] : OutSkeleton 読み込んだ骨格とアニメーション.
	* @return     : 読込に成功した場合はtrue.
	* @throw      : std::runtime_error 開けない・ヘッダー不正・Meshなし・文字列未終端の場合.
	**********************************************************/
	bool LoadSkeletal(const std::string& FilePath, Model::ModelData& OutData, XSkeleton::SkeletalData& OutSkeleton);
};
