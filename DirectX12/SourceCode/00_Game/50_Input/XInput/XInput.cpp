#include "XInput.h"
#include <algorithm>
#include <cmath>

namespace {
	static constexpr WORD KEY_TABLE[XInput::Key::Max] =
	{
		XINPUT_GAMEPAD_DPAD_UP,			// 方向パッド:上.
		XINPUT_GAMEPAD_DPAD_DOWN,		// 方向パッド:下.
		XINPUT_GAMEPAD_DPAD_LEFT,		// 方向パッド:左.
		XINPUT_GAMEPAD_DPAD_RIGHT,		// 方向パッド:右.
		XINPUT_GAMEPAD_START,			// ボタン:スタート.
		XINPUT_GAMEPAD_BACK,			// ボタン:バック.
		XINPUT_GAMEPAD_LEFT_THUMB,		// ボタン:左スティック.
		XINPUT_GAMEPAD_RIGHT_THUMB,		// ボタン:右スティック.
		XINPUT_GAMEPAD_LEFT_SHOULDER,	// ボタン:LB.
		XINPUT_GAMEPAD_RIGHT_SHOULDER,	// ボタン:RB.
		XINPUT_GAMEPAD_A,				// ボタン:A.
		XINPUT_GAMEPAD_B,				// ボタン:B.
		XINPUT_GAMEPAD_X,				// ボタン:X.
		XINPUT_GAMEPAD_Y,				// ボタン:Y.
	};

	static constexpr float DEADZONE = 7849.0f;
	static constexpr float MAX_VALUE = 32767.0f;
	static constexpr float INVERSE_RANGE = 1.0f / (MAX_VALUE - DEADZONE);

	// 軸ごとにデッドゾーンを差し引く.
	float NormalizeStickAxis(float Value) noexcept
	{
		if (std::abs(Value) <= DEADZONE) { return 0.0f; }
		return (Value > 0.0f ? Value - DEADZONE : Value + DEADZONE) * INVERSE_RANGE;
	}

	// 円形デッドゾーンを適用して入力の長さを1以下にする.
	DirectX::XMFLOAT2 ClampThumb(SHORT X, SHORT Y) noexcept
	{
		const DirectX::XMVECTOR v_input = DirectX::XMVectorSet(static_cast<float>(X), static_cast<float>(Y), 0.0f, 0.0f);
		const float magnitude = DirectX::XMVectorGetX(DirectX::XMVector2Length(v_input));
		if (magnitude <= DEADZONE) { return { 0.0f, 0.0f }; }

		const float normalized_magnitude = (std::min)(1.0f, (magnitude - DEADZONE) / (XInput::THUMB_MAX - DEADZONE));
		const DirectX::XMVECTOR v_clamped = DirectX::XMVectorScale(DirectX::XMVector2Normalize(v_input), normalized_magnitude);
		DirectX::XMFLOAT2 result{};
		DirectX::XMStoreFloat2(&result, v_clamped);
		return result;
	}
}

// 初期化.
XInput::XInput(DWORD PadId)
	: m_PadID			{ PadId }
	, m_State			{}
	, m_PastState		{}
	, m_Vibration		{}
	, m_LStickState		{ StickState::None }
	, m_RStickState		{ StickState::None }
	, m_PastLStickState	{ StickState::None }
	, m_PastRStickState	{ StickState::None }
	, m_VibrationTime	{}
	, m_IsConnect		{ false }
	, m_IsVibration		{ false }
{
}

// 入力を読み取り、前回の状態を残す.
bool XInput::Update()
{
	m_PastState = m_State;
	m_PastLStickState = m_LStickState;
	m_PastRStickState = m_RStickState;

	EndProc();
	if (!UpdateStatus()) { return false; }

	// 最新の入力からスティックの方向を判定.
	IsStickInput(GetLStickDirection(), m_LStickState);
	IsStickInput(GetRStickDirection(), m_RStickState);
	return true;
}

// 振動の継続時間を更新する.
void XInput::EndProc()
{
	if (m_IsVibration) {
		m_VibrationTime++;
	}

	if (m_VibrationTime >= 30) {
		// 振動を停止.
		SetVibration(0, 0);
		m_IsVibration = false;
		m_VibrationTime = 0;
	}
}

// ボタンの押下開始を判定する.
bool XInput::IsDown(Key TargetKey) const noexcept
{
	const WORD game_pad{ GenerateGamePadValue(TargetKey) };

	// 今回入力で前回未入力の場合、押した瞬間.
	return IsKeyCore(game_pad, m_State) && !IsKeyCore(game_pad, m_PastState);
}

// ボタンの解放を判定する.
bool XInput::IsUp(Key TargetKey) const noexcept
{
	const WORD game_pad{ GenerateGamePadValue(TargetKey) };

	// 今回未入力で前回入力の場合、離した瞬間.
	return !IsKeyCore(game_pad, m_State) && IsKeyCore(game_pad, m_PastState);
}

// ボタンの押下継続を判定する.
bool XInput::IsRepeat(Key TargetKey) const noexcept
{
	const WORD game_pad{ GenerateGamePadValue(TargetKey) };

	// 今回入力で前回入力の場合、押し続けている.
	return IsKeyCore(game_pad, m_State) && IsKeyCore(game_pad, m_PastState);
}

// 左スティックが指定方向に入ったか判定する.
bool XInput::IsLStickDirectionDown(StickState Dir, const bool IsFirstPress)
{
	// 初回入力の判定.
	if (IsFirstPress)
	{
		return (m_LStickState == Dir) && (m_PastLStickState == StickState::None);
	}

	// 今回と前回の入力が違うなら入力した瞬間.
	return (m_LStickState == Dir) && (m_PastLStickState != Dir);
}

// 右スティックが指定方向に入ったか判定する.
bool XInput::IsRStickDirectionDown(StickState Dir, const bool IsFirstPress)
{
	// 初回入力の判定.
	if (IsFirstPress)
	{
		return (m_RStickState == Dir) && (m_PastRStickState == StickState::None);
	}

	// 今回と前回の入力が違うなら入力した瞬間.
	return (m_RStickState == Dir) && (m_PastRStickState != Dir);
}

// 左スティックが未入力に戻ったか判定する.
bool XInput::IsLStickDirectionUp()
{
	// 今回未入力、前回入力なら未入力になった瞬間.
	return (m_LStickState == StickState::None) && (m_PastLStickState != StickState::None);
}

// 右スティックが未入力に戻ったか判定する.
bool XInput::IsRStickDirectionUp()
{
	// 今回未入力、前回入力なら未入力になった瞬間.
	return (m_RStickState == StickState::None) && (m_PastRStickState != StickState::None);
}

// 左スティックの方向入力が続いているか判定する.
bool XInput::IsLStickDirectionRepeat(StickState Dir)
{
	// 今回と前回の入力が同じなら入力し続けている.
	return (m_LStickState == Dir) && (m_PastLStickState == Dir);
}

// 右スティックの方向入力が続いているか判定する.
bool XInput::IsRStickDirectionRepeat(StickState Dir)
{
	// 今回と前回の入力が同じなら入力し続けている.
	return (m_RStickState == Dir) && (m_PastRStickState == Dir);
}

// 左スティックの入力の強さを判定する.
bool XInput::IsLStickActive(const float DeadZone)
{
	return IsOutsideDeadZone(DeadZone, GetLThumb_Clamp());
}

// 右スティックの入力の強さを判定する.
bool XInput::IsRStickActive(const float DeadZone)
{
	return IsOutsideDeadZone(DeadZone, GetRThumb_Clamp());
}

// 左トリガーの生の値を取得する.
const BYTE XInput::GetLTriggerRaw() const noexcept
{
	return m_State.Gamepad.bLeftTrigger;
}

// 右トリガーの生の値を取得する.
const BYTE XInput::GetRTriggerRaw() const noexcept
{
	return m_State.Gamepad.bRightTrigger;
}

// 左トリガーの入力を0～1で取得する.
const float XInput::GetLeftTrigger() const noexcept
{
	return static_cast<float>(m_State.Gamepad.bLeftTrigger) / 255.0f;
}

// 右トリガーの入力を0～1で取得する.
const float XInput::GetRightTrigger() const noexcept
{
	return static_cast<float>(m_State.Gamepad.bRightTrigger) / 255.0f;
}

// 前回の左トリガー入力を0～1で取得する.
const float XInput::GetPastLeftTrigger() const noexcept
{
	return static_cast<float>(m_PastState.Gamepad.bLeftTrigger) / 255.0f;
}

// 前回の右トリガー入力を0～1で取得する.
const float XInput::GetPastRightTrigger() const noexcept
{
	return static_cast<float>(m_PastState.Gamepad.bRightTrigger) / 255.0f;
}

// 左スティックの入力から軸ごとのデッドゾーンを差し引く.
const DirectX::XMFLOAT2 XInput::GetLStickDirection() const noexcept
{
	const DirectX::XMFLOAT2 raw_thumb = GetLThumb();
	return { NormalizeStickAxis(raw_thumb.x), NormalizeStickAxis(raw_thumb.y) };
}

// 右スティックの入力から軸ごとのデッドゾーンを差し引く.
const DirectX::XMFLOAT2 XInput::GetRStickDirection() const noexcept
{
	const DirectX::XMFLOAT2 raw_thumb = GetRThumb();
	return { NormalizeStickAxis(raw_thumb.x), NormalizeStickAxis(raw_thumb.y) };
}

// 左スティックの入力値を取得.
const DirectX::XMFLOAT2 XInput::GetLThumb() const noexcept
{
	return DirectX::XMFLOAT2(GetLThumbX(), GetLThumbY());
}

// 左スティックのX入力を取得.
const float XInput::GetLThumbX() const noexcept
{
	return static_cast<float>(m_State.Gamepad.sThumbLX);
}

// 左スティックのY入力を取得.
const float XInput::GetLThumbY() const noexcept
{
	return static_cast<float>(m_State.Gamepad.sThumbLY);
}

// 左スティックの入力値を正規化.
const DirectX::XMFLOAT2 XInput::GetLThumb_Clamp() const noexcept
{
	return ClampThumb(m_State.Gamepad.sThumbLX, m_State.Gamepad.sThumbLY);
}

// X軸のクランプ値.
const float XInput::GetLThumbX_Clamp() const noexcept
{
	return GetLThumb_Clamp().x;
}

// Y軸のクランプ値.
const float XInput::GetLThumbY_Clamp() const noexcept
{
	return GetLThumb_Clamp().y;
}

// 右スティックの入力値を取得.
const DirectX::XMFLOAT2 XInput::GetRThumb() const noexcept
{
	return DirectX::XMFLOAT2(GetRThumbX(), GetRThumbY());
}

// 右スティックのX入力を取得.
const float XInput::GetRThumbX() const noexcept
{
	return static_cast<float>(m_State.Gamepad.sThumbRX);
}

// 右スティックのY入力を取得.
const float XInput::GetRThumbY() const noexcept
{
	return static_cast<float>(m_State.Gamepad.sThumbRY);
}

// 右スティックの入力値を正規化.
const DirectX::XMFLOAT2 XInput::GetRThumb_Clamp() const noexcept
{
	return ClampThumb(m_State.Gamepad.sThumbRX, m_State.Gamepad.sThumbRY);
}

// X軸のクランプ値.
const float XInput::GetRThumbX_Clamp() const noexcept
{
	return GetRThumb_Clamp().x;
}

// Y軸のクランプ値.
const float XInput::GetRThumbY_Clamp() const noexcept
{
	return GetRThumb_Clamp().y;
}

// パッド番号を取得する.
const DWORD XInput::GetPadID() const noexcept
{
	return m_PadID;
}

// 接続状態を取得する.
const bool XInput::IsConnect() const noexcept
{
	return m_IsConnect;
}

// 左右のモーターに振動の強さを設定する.
bool XInput::SetVibration(WORD LeftMotorSpd, WORD RightMotorSpd)
{
	m_Vibration.wLeftMotorSpeed  = LeftMotorSpd;
	m_Vibration.wRightMotorSpeed = RightMotorSpd;

	// 振動設定があった場合フラグをtrueにする.
	if ((LeftMotorSpd != 0) || (RightMotorSpd != 0))
	{
		m_IsVibration = true;
	}

	return XInputSetState(m_PadID, &m_Vibration) == ERROR_SUCCESS;
}

// コントローラーの入力状態を取得する.
bool XInput::UpdateStatus()
{
	m_IsConnect = false;

	if (XInputGetState(m_PadID, &m_State) == ERROR_SUCCESS)
	{
		m_IsConnect = true;
		return true;
	}

	// 取得失敗時の出力は有効入力ではないため、残留させず未入力へ戻す.
	m_State = {};
	m_LStickState = StickState::None;
	m_RStickState = StickState::None;
	return false;
}

// 入力状態から指定ボタンのビットを確認する.
bool XInput::IsKeyCore(WORD GamePad, const XINPUT_STATE& State) noexcept
{
	return (State.Gamepad.wButtons & GamePad) != 0;
}

// ボタン番号をXInputのビットに変換する.
WORD XInput::GenerateGamePadValue(Key TargetKey) noexcept
{
	if (TargetKey < Key::First || Key::Last < TargetKey) { return 0; }
	return KEY_TABLE[static_cast<int>(TargetKey)];
}

// 入力の長さの2乗を閾値と比較する.
bool XInput::IsOutsideDeadZone(float DeadZone, const DirectX::XMFLOAT2& StickSlope) noexcept
{
	const DirectX::XMVECTOR v_direction = DirectX::XMLoadFloat2(&StickSlope);
	const DirectX::XMVECTOR v_length_sq = DirectX::XMVector2LengthSq(v_direction);
	return DirectX::XMVectorGetX(v_length_sq) > DeadZone;
}

// 入力の強さからスティックの方向を判定する.
bool XInput::IsStickInput(const DirectX::XMFLOAT2& UseStickDir, StickState& OutState)
{
	// 斜め入力で両軸が閾値を超えた場合は左右を優先する.
	constexpr float THRESHOLD = 0.707f;
	if (UseStickDir.x > THRESHOLD) {
		OutState = StickState::Right;
	}
	else if (UseStickDir.x < -THRESHOLD) {
		OutState = StickState::Left;
	}
	else if (UseStickDir.y > THRESHOLD) {
		OutState = StickState::Up;
	}
	else if (UseStickDir.y < -THRESHOLD) {
		OutState = StickState::Down;
	}
	else {
		OutState = StickState::None;
		return false;
	}

	return true;
}
