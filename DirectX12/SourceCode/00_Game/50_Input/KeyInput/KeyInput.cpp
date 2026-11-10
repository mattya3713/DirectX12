#include "KeyInput.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

// 初期化.
KeyInput::KeyInput()
	: m_NowKeyState {}
	, m_OldKeyState {}
{
}

// 入力状態を更新.
void KeyInput::Update() noexcept
{
	KeyInput* p_instance = ServiceLocator::Get<KeyInput>();
	if (!p_instance) { return; }

	// 更新前の現在の状態をコピー.
	memcpy_s(p_instance->m_OldKeyState, sizeof(p_instance->m_OldKeyState), p_instance->m_NowKeyState, sizeof(p_instance->m_NowKeyState));

	// 入力されているキーを調べる.
	// 失敗時に現在状態を変えないよう、一時バッファへ読み込む.
	BYTE key_state[KEY_MAX]{};
	if (GetKeyboardState(key_state) == false) { return; }
	memcpy_s(p_instance->m_NowKeyState, sizeof(p_instance->m_NowKeyState), key_state, sizeof(key_state));
}

// キーの押下状態を判定.
bool KeyInput::IsKeyPress(int Key) noexcept
{
	if (Key < 0 || Key >= KEY_MAX) { return false; }
	KeyInput* p_instance = ServiceLocator::Get<KeyInput>();
	if (!p_instance) { return false; }
	return (p_instance->m_NowKeyState[Key] & 0x80) != 0;
}

// 全キーの押下状態を判定.
bool KeyInput::IsKeyPress(const std::vector<int>& KeyList) noexcept
{
	for (const auto& key : KeyList)
	{
		if (IsKeyPress(key) == false)
		{
			return false;
		}
	}
	return true;
}

// キーを押した瞬間を判定.
bool KeyInput::IsKeyDown(int Key) noexcept
{
	if (Key < 0 || Key >= KEY_MAX) { return false; }
	KeyInput* p_instance = ServiceLocator::Get<KeyInput>();
	if (!p_instance) { return false; }

	// 現在入力で前回未入力なら押した瞬間.
	return (p_instance->m_NowKeyState[Key] & 0x80) != 0 &&
		(p_instance->m_OldKeyState[Key] & 0x80) == 0;
}

// 同時押しの末尾キーを押した瞬間を判定.
bool KeyInput::IsKeyDown(const std::vector<int>& KeyList) noexcept
{
	if (KeyList.empty() || IsKeyDown(KeyList.back()) == false) { return false; }
	for (const auto& key : KeyList)
	{
		if (IsKeyPress(key) == false)
		{
			return false;
		}
	}
	return true;
}

// キーを離した瞬間を判定.
bool KeyInput::IsKeyUp(int Key) noexcept
{
	if (Key < 0 || Key >= KEY_MAX) { return false; }
	KeyInput* p_instance = ServiceLocator::Get<KeyInput>();
	if (!p_instance) { return false; }

	// 現在未入力で前回入力なら離した瞬間.
	return (p_instance->m_NowKeyState[Key] & 0x80) == 0 &&
		(p_instance->m_OldKeyState[Key] & 0x80) != 0;
}

// キーを押し続けているか判定.
bool KeyInput::IsKeyRepeat(int Key) noexcept
{
	if (Key < 0 || Key >= KEY_MAX) { return false; }
	KeyInput* p_instance = ServiceLocator::Get<KeyInput>();
	if (!p_instance) { return false; }

	// 現在入力で前回入力なら押し続けている.
	return (p_instance->m_NowKeyState[Key] & 0x80) != 0 &&
		(p_instance->m_OldKeyState[Key] & 0x80) != 0;
}

// 全キーを押し続けているか判定.
bool KeyInput::IsKeyRepeat(const std::vector<int>& KeyList) noexcept
{
	for (const auto& key : KeyList)
	{
		if (IsKeyRepeat(key) == false)
		{
			return false;
		}
	}
	return true;
}
