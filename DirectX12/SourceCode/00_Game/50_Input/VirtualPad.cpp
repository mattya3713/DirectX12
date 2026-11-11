#include "VirtualPad.h"
#include <algorithm>
#include <cmath>

namespace {
	constexpr float TRIGGER_BUTTON_THRESHOLD = 0.4f; // トリガーをボタン入力とみなす閾値.
}

// 初期化.
VirtualPad::VirtualPad()
	: m_KeyMap             {}
	, m_ProbeInputEnabled  { false }
	, m_ProbeHeld          { eGameAction::None }
	, m_ProbePrevious      { eGameAction::None }
	, m_ProbeExtraHeld     { eGameAction::None }
	, m_ProbeExtraPrevious { eGameAction::None }
	, m_ProbeMove          {}
#if _DEBUG
	, m_DebugMoveOverride  {}
#endif
{
}

// 押され続けているか.
bool VirtualPad::IsActionPress(eGameAction Action) const noexcept
{
	if (m_ProbeInputEnabled) {
		return CheckReplayAction(Action, eButtonQuery::Held);
	}
	auto key_check = [](int code) {
		return Input::IsKeyRepeat(code);
	};

	auto button_check = [](XInput::Key key) {
		return Input::IsButtonRepeat(key);
	};

	return CheckActionState(Action, eButtonQuery::Held, key_check, button_check);
}

// 押された瞬間か.
bool VirtualPad::IsActionDown(eGameAction Action, float /*InputBufferTime*/) const noexcept
{
	if (m_ProbeInputEnabled) {
		return CheckReplayAction(Action, eButtonQuery::Down);
	}
	auto key_check = [](int code) {
		return Input::IsKeyDown(code);
	};

	auto button_check = [](XInput::Key key) {
		return Input::IsButtonDown(key);
	};

	return CheckActionState(Action, eButtonQuery::Down, key_check, button_check);
}

// 離された瞬間か.
bool VirtualPad::IsActionUp(eGameAction Action) const noexcept
{
	if (m_ProbeInputEnabled) {
		return CheckReplayAction(Action, eButtonQuery::Up);
	}
	auto key_check = [](int code) {
		return Input::IsKeyUp(code);
	};

	auto button_check = [](XInput::Key key) {
		return Input::IsButtonUp(key);
	};

	return CheckActionState(Action, eButtonQuery::Up, key_check, button_check);
}

// 複合軸取得.
DirectX::XMFLOAT2 VirtualPad::GetAxisInput(eGameAxisAction AxisType) const noexcept
{
	if (m_ProbeInputEnabled) { return AxisType == eGameAxisAction::Move ? m_ProbeMove : DirectX::XMFLOAT2{}; }
	DirectX::XMFLOAT2 result{ 0.0f, 0.0f };

	// それぞれの軸を取得.
	if (AxisType == eGameAxisAction::Move)
	{
#if _DEBUG
		if (m_DebugMoveOverride.has_value()) { return *m_DebugMoveOverride; }
#endif
		result.x = GetSingleAxisValue(eGameAction::Move_Axis_X);
		result.y = GetSingleAxisValue(eGameAction::Move_Axis_Y);
	}
	else if (AxisType == eGameAxisAction::CameraMove)
	{
		result.x = GetSingleAxisValue(eGameAction::Camera_X);
		result.y = GetSingleAxisValue(eGameAction::Camera_Y);
	}
	else
	{
		return { 0.0f, 0.0f };
	}

	// 正規化.
	const float length_sq{ result.x * result.x + result.y * result.y };

	if (length_sq > 1.0f)
	{
		const float length{ std::sqrt(length_sq) };
		result.x /= length;
		result.y /= length;
	}

	return result;
}

// デフォルトバインディング.
void VirtualPad::SetupDefaultBindings()
{
	using EKey = XInput::Key;
	using EStickState = XInput::StickState;
	using ESource = InputSource::eSourceType;
	using ETarget = InputSource::eStickTarget;
	using Action = eGameAction;

	m_KeyMap[Action::MoveForward] = {
		eActionType::Button,
		{
			{ ESource::KeyBorad, 'W' },
			{ ESource::ControllerStickDir, 0, EKey::None, EStickState::Up, ETarget::Left }
		}
	};

	m_KeyMap[Action::MoveBackward] = {
		eActionType::Button,
		{
			{ ESource::KeyBorad, 'S' },
			{ ESource::ControllerStickDir, 0, EKey::None, EStickState::Down, ETarget::Left }
		}
	};

	m_KeyMap[Action::MoveRight] = {
		eActionType::Button,
		{
			{ ESource::KeyBorad, 'D' },
			{ ESource::KeyBorad, VK_RIGHT },
			{ ESource::ControllerStickDir, 0, EKey::None, EStickState::Right, ETarget::Left }
		}
	};

	m_KeyMap[Action::MoveLeft] = {
		eActionType::Button,
		{
			{ ESource::KeyBorad, 'A' },
			{ ESource::KeyBorad, VK_LEFT },
			{ ESource::ControllerStickDir, 0, EKey::None, EStickState::Left, ETarget::Left }
		}
	};

	m_KeyMap[Action::Cancel] = {
		eActionType::Button,
		{
			{ ESource::KeyBorad, VK_SPACE },
			{ ESource::ControllerButton, 0, EKey::A }
		}
	};

	m_KeyMap[Action::Attack] = {
		eActionType::Button,
		{
			{ ESource::MouseButton, VK_LBUTTON },
			{ ESource::ControllerButton, 0, EKey::X }
		}
	};

	m_KeyMap[Action::Parry] = {
		eActionType::Button,
		{
			{ ESource::MouseButton, VK_RBUTTON },
			{ ESource::ControllerTriggerAxis, 0, EKey::None, EStickState::None, ETarget::RightTrigger, 1.0f },
			{ ESource::ControllerTriggerAxis, 0, EKey::None, EStickState::None, ETarget::LeftTrigger, 1.0f }
		}
	};

	m_KeyMap[Action::Dodge] = {
		eActionType::Button,
		{
			{ ESource::KeyBorad, VK_LSHIFT },
			{ ESource::ControllerButton, 0, EKey::LB },
			{ ESource::ControllerButton, 0, EKey::RB },
			{ ESource::ControllerButton, 0, EKey::A }
		}
	};

	m_KeyMap[Action::SpecialAttack] = {
		eActionType::Button,
		{
			{ ESource::KeyBorad, 'Q' },
			{ ESource::ControllerButton, 0, EKey::Y }
		}
	};

	m_KeyMap[Action::Pause] = {
		eActionType::Button,
		{
			{ ESource::KeyBorad, VK_ESCAPE },
			{ ESource::ControllerButton, 0, EKey::Start }
		}
	};

	// ----- [ Axis Actions: 軸入力の内部コンポーネント ] -----.

	m_KeyMap[Action::Move_Axis_X] = {
		eActionType::Axis,
		{
			{ ESource::ControllerStickAxis, 0, EKey::None, EStickState::Right, ETarget::Left, 1.0f },
			{ ESource::KeyBorad, 'D', EKey::None, EStickState::None, ETarget::None, 1.0f },
			{ ESource::KeyBorad, 'A', EKey::None, EStickState::None, ETarget::None, -1.0f },
		}
	};

	m_KeyMap[Action::Move_Axis_Y] = {
		eActionType::Axis,
		{
			{ ESource::ControllerStickAxis, 0, EKey::None, EStickState::Up, ETarget::Left, 1.0f },
			{ ESource::KeyBorad, 'W', EKey::None, EStickState::None, ETarget::None, 1.0f },
			{ ESource::KeyBorad, 'S', EKey::None, EStickState::None, ETarget::None, -1.0f },
		}
	};

	m_KeyMap[Action::Camera_X] = {
		eActionType::Axis,
		{
			{ ESource::ControllerStickAxis, 0, EKey::None, EStickState::Right, ETarget::Right, 1.0f },
			{ ESource::MouseMove, 0, EKey::None, EStickState::None, ETarget::None, 0.5f }
		}
	};

	// (Y軸は反転).
	m_KeyMap[Action::Camera_Y] = {
		eActionType::Axis,
		{
			{ ESource::ControllerStickAxis, 0, EKey::None, EStickState::Up, ETarget::Right, -1.0f },
			{ ESource::MouseMove, 0, EKey::None, EStickState::None, ETarget::None, -0.5f }
		}
	};
}

// 再生中の2つの入力枠をまとめて判定する.
bool VirtualPad::CheckReplayAction(eGameAction Action, eButtonQuery Query) const noexcept
{
	if (Action == eGameAction::None) { return false; }

	const bool held{ Action == m_ProbeHeld || Action == m_ProbeExtraHeld };
	const bool was_held{ Action == m_ProbePrevious || Action == m_ProbeExtraPrevious };
	switch (Query)
	{
	case eButtonQuery::Held: return held;
	case eButtonQuery::Down: return held && !was_held;
	case eButtonQuery::Up:   return !held && was_held;
	}

	return false;
}

// アクションの状態をチェックする汎用ヘルパー.
template <typename KeyCheckFunc, typename ButtonCheckFunc>
bool VirtualPad::CheckActionState(eGameAction Action, eButtonQuery Query, KeyCheckFunc&& KeyCheck, ButtonCheckFunc&& ButtonCheck) const
{
	// アクションのバインディングを取得.
	const auto it{ m_KeyMap.find(Action) };
	if (it == m_KeyMap.end() || it->second.Type != eActionType::Button)
	{
		return false;
	}

	const ActionBinding& binding = it->second;

	for (const auto& source : binding.Sources)
	{
		switch (source.Type)
		{
			case InputSource::eSourceType::KeyBorad:
			case InputSource::eSourceType::MouseButton:
				if (KeyCheck(source.KeyCode))
				{
					return true;
				}
				break;

			case InputSource::eSourceType::ControllerButton:
				if (ButtonCheck(source.ControllerKey))
				{
					return true;
				}
				break;

			// コントローラートリガー軸をボタンとして扱う場合の特殊なケース.
			case InputSource::eSourceType::ControllerTriggerAxis:
			{
				float trigger_value{ 0.0f };
				float past_trigger_value{ 0.0f };
				if (source.StickTarget == InputSource::eStickTarget::LeftTrigger) {
					trigger_value = Input::GetLTrigger();
					past_trigger_value = Input::GetPastLTrigger();
				}
				else if (source.StickTarget == InputSource::eStickTarget::RightTrigger) {
					trigger_value = Input::GetRTrigger();
					past_trigger_value = Input::GetPastRTrigger();
				}

				// 現在と前回の値から押下・押下開始・解除を判定.
				if (Query == eButtonQuery::Held) {
					if (trigger_value >= TRIGGER_BUTTON_THRESHOLD) return true;
				}
				else if (Query == eButtonQuery::Down) {
					if (trigger_value >= TRIGGER_BUTTON_THRESHOLD && past_trigger_value < TRIGGER_BUTTON_THRESHOLD) return true;
				}
				else {
					if (trigger_value < TRIGGER_BUTTON_THRESHOLD && past_trigger_value >= TRIGGER_BUTTON_THRESHOLD) return true;
				}
				break;
			}

			// スティック方向のボタン判定は未対応. 移動軸は別経路で取得する.
			default:
				break;
		}
	}

	return false;
}

// 軸アクションの合計値を取得.
float VirtualPad::GetSingleAxisValue(eGameAction ComponentAction) const noexcept
{
	const auto it{ m_KeyMap.find(ComponentAction) };
	if (it == m_KeyMap.end() || it->second.Type != eActionType::Axis)
	{
		return 0.0f;
	}

	const ActionBinding& binding = it->second;
	const bool is_horizontal{ ComponentAction == eGameAction::Move_Axis_X || ComponentAction == eGameAction::Camera_X };
	float total_value{ 0.0f };

	for (const auto& source : binding.Sources)
	{
		float value{ 0.0f };

		switch (source.Type)
		{
			case InputSource::eSourceType::KeyBorad:
				if (Input::IsKeyRepeat(source.KeyCode))
				{
					value = 1.0f;
				}
				break;

			case InputSource::eSourceType::ControllerStickAxis:
			case InputSource::eSourceType::ControllerTriggerAxis:
				if (source.StickTarget == InputSource::eStickTarget::Left)
				{
					value = is_horizontal ?
						Input::GetLStickDirection().x : Input::GetLStickDirection().y;
				}
				else if (source.StickTarget == InputSource::eStickTarget::Right)
				{
					value = is_horizontal ?
						Input::GetRStickDirection().x : Input::GetRStickDirection().y;
				}
				else if (source.StickTarget == InputSource::eStickTarget::LeftTrigger)
				{
					value = Input::GetLTrigger();
				}
				else if (source.StickTarget == InputSource::eStickTarget::RightTrigger)
				{
					value = Input::GetRTrigger();
				}
				break;

			case InputSource::eSourceType::MouseMove:
				if (ComponentAction == eGameAction::Camera_X)
				{
					value = Input::GetClientCursorDelta().x;
				}
				else if (ComponentAction == eGameAction::Camera_Y)
				{
					value = Input::GetClientCursorDelta().y;
				}
				break;

			default:
				continue;
		}

		total_value += value * source.Scale;
	}

	// 軸の値を-1.0fから1.0fに制限.
	return (std::min)(1.0f, (std::max)(-1.0f, total_value));
}
