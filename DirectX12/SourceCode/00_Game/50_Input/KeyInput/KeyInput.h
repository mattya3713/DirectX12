#pragma once

#include <vector>
#include <Windows.h>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/09.
* @brief     : キー入力判定クラス, ServiceLocator経由で利用する.
* @pattern   : Service Locator.
**********************************************************************************/

class KeyInput final
{
public:
	KeyInput();
	~KeyInput() = default;
	KeyInput(const KeyInput&) = delete;
	KeyInput& operator=(const KeyInput&) = delete;

	// 更新.
	static void Update() noexcept;

	// 押下しているか. 範囲外のキーはfalse.
	static bool IsKeyPress(int Key) noexcept;
	static bool IsKeyPress(const std::vector<int>& KeyList) noexcept;

	// 押下した瞬間. 一覧では末尾が押された瞬間を判定.
	static bool IsKeyDown(int Key) noexcept;
	static bool IsKeyDown(const std::vector<int>& KeyList) noexcept;

	// 離した瞬間.
	static bool IsKeyUp(int Key) noexcept;

	// 押下し続けているか.
	static bool IsKeyRepeat(int Key) noexcept;
	static bool IsKeyRepeat(const std::vector<int>& KeyList) noexcept;

private:
	static constexpr int KEY_MAX = 256; // キー状態の要素数.
private:
	BYTE m_NowKeyState[KEY_MAX]; // 現在の入力状態.
	BYTE m_OldKeyState[KEY_MAX]; // 1F前の入力状態.
};
