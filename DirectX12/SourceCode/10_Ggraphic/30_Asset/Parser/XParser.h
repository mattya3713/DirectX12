#pragma once

#include"IModelParser.h"
#include"../RuntimeModel/MMdl/MMdlSkeletonData.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/11.
* @brief     : テキスト形式の.xから共通メッシュと骨格を読み込む.
**********************************************************************************/

class XParser : public IModelParser
{
public:
	// 骨格を出力しない読込口.
	bool Load(const std::string& FilePath, Model::ModelData& OutData) override;

	// ボーン階層・アニメーションクリップも合わせて取得する版.
	bool LoadSkeletal(const std::string& FilePath, Model::ModelData& OutData, XSkeleton::SkeletalData& OutSkeleton);
};
