#pragma once

#include <string>
#include "ModelData.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/03.
* @brief     : 共通モデルデータへの読込口.
**********************************************************************************/

class IModelParser
{
public:
	virtual ~IModelParser() = default;

	/**********************************************************
	* @brief      : モデルファイルを読み込む. エラーの扱いは各実装に従う.
	* @param[in]  : FilePath 読み込むファイルのパス.
	* @param[out] : OutData  モデルデータの出力先.
	* @return     : 読み込みに成功した場合はtrue.
	**********************************************************/
	virtual bool Load(const std::string& FilePath, Model::ModelData& OutData) = 0;
};
