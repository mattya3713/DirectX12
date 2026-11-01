#pragma once

#include<string>
#include"ModelData.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/03.
* @brief     : 共通モデルデータへの読込口.
**********************************************************************************/

class IModelParser
{
public:
	virtual ~IModelParser() = default;

	// エラーの扱いは各Parserの実装に従う.
	virtual bool Load(const std::string& FilePath, Model::ModelData& OutData) = 0;
};
