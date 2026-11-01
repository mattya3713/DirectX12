#pragma once

#include "json/json.hpp"

/**********************************************************************************
* @date      : 2026-08-23.
* @brief     : JSON保存・復元のインターフェース.
**********************************************************************************/

class ISerializable
{
public:
	virtual ~ISerializable() = default;

	virtual nlohmann::json Serialize() const = 0;

	// 欠落キーの扱いは実装側で決める.
	virtual void Deserialize(const nlohmann::json& Data) = 0;
};
