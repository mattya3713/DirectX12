#include "KeyInput.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

// 初期化.
KeyInput::KeyInput()
	: m_NowKeyState {}
	, m_OldKeyState {}
{
}

// 終了.
KeyInput::~KeyInput()
{
}

// 入力状態を更新.
void KeyInput::Update()
{
	KeyInput* p_instance = ServiceLocator::Get<KeyInput>();
	if (!p_instance) { return; }

	// 更新前の現在の状態をコピー.
	memcpy_s(p_instance->m_OldKeyState, sizeof(p_instance->m_OldKeyState), p_instance->m_NowKeyState, sizeof(p_instance->m_NowKeyState));

	// 入力されているキーを調べる.
	if (GetKeyboardState(p_instance->m_NowKeyState) == false) { return; }
}

// キー状態を判定.
bool KeyInput::IsKeyPress(const int& Key)
{
	if (Key < 0 || Key >= KEY_MAX) { return false; }
	KeyInput* p_instance = ServiceLocator::Get<KeyInput>();
	if (!p_instance) { return false; }
	if ((p_instance->m_NowKeyState[Key] & 0x80) != 0)
	{
		return true;
	}
	return false;
}

// キー状態を判定.
bool KeyInput::IsKeyPress(const std::vector<int>& KeyList)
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

// キー状態を判定.
bool KeyInput::IsKeyDown(const int& Key)
{
	if (Key < 0 || Key >= KEY_MAX) { return false; }
	KeyInput* p_instance = ServiceLocator::Get<KeyInput>();
	if (!p_instance) { return false; }

	// 現在入力で前回未入力なら押した瞬間.
	if ((p_instance->m_NowKeyState[Key] & 0x80) != 0 &&
		(p_instance->m_OldKeyState[Key] & 0x80) == 0)
	{
		return true;
	}
	return false;
}

// キー状態を判定.
bool KeyInput::IsKeyDown(const std::vector<int>& KeyList)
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

// キー状態を判定.
bool KeyInput::IsKeyUp(const int& Key)
{
	if (Key < 0 || Key >= KEY_MAX) { return false; }
	KeyInput* p_instance = ServiceLocator::Get<KeyInput>();
	if (!p_instance) { return false; }

	// 現在未入力で前回入力なら離した瞬間.
	if ((p_instance->m_NowKeyState[Key] & 0x80) == 0 &&
		(p_instance->m_OldKeyState[Key] & 0x80) != 0)
	{
		return true;
	}
	return false;
}

// キー状態を判定.
bool KeyInput::IsKeyRepeat(const int& Key)
{
	if (Key < 0 || Key >= KEY_MAX) { return false; }
	KeyInput* p_instance = ServiceLocator::Get<KeyInput>();
	if (!p_instance) { return false; }

	// 現在入力で前回入力なら押し続けている.
	if ((p_instance->m_NowKeyState[Key] & 0x80) != 0 &&
		(p_instance->m_OldKeyState[Key] & 0x80) != 0)
	{
		return true;
	}
	return false;
}

// キー状態を判定.
bool KeyInput::IsKeyRepeat(const std::vector<int>& KeyList)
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
