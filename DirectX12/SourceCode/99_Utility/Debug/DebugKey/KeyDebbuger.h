#pragma once

#include "99_Utility/Singleton/SingletonTemplate.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : キー入力のデバッグ用クラス.
* @pattern   : Singleton.
**********************************************************************************/

class KeyDebbuger final : public Singleton<KeyDebbuger>
{
	friend class Singleton<KeyDebbuger>;

private:
	KeyDebbuger() = default;
};
