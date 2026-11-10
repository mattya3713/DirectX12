#include "Input.h"
#include "00_Game/50_Input/KeyInput/KeyInput.h"
#include "00_Game/50_Input/Mouse/Mouse.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include "99_Utility/Profiling/Profiler.h"


// 初期化.
Input::Input()
	: m_spControllers	{}
{
	// コントローラーの作成.
	CreateController();
}


// 入力機の更新.
void Input::Update()
{
	// キーボードの更新.
	{
		Profiler::TraceScope scope(Profiler::eTraceStage::InputKeyboard);
		KeyInput::Update();
	}

	// マウスの更新.
	{
		Profiler::TraceScope scope(Profiler::eTraceStage::InputMouse);
		Mouse::Update();
	}

	// コントローラーの更新.
	{
		Profiler::TraceScope scope(Profiler::eTraceStage::InputControllers);
		Input* p_instance = ServiceLocator::Get<Input>();
		if (p_instance) { p_instance->UpdateForAllController(); }
	}
}

// 対象ウィンドウの設定.
void Input::SethWnd(HWND hWnd)
{
	Mouse::SethWnd(hWnd);
}

// キーの入力を判定.
bool Input::IsKeyPress(const int& Key)
{
	return KeyInput::IsKeyPress(Key);
}

// 複数キーの入力を判定.
bool Input::IsKeyPress(const std::vector<int>& KeyList)
{
	return KeyInput::IsKeyPress(KeyList);
}

// キーを押した瞬間を判定.
bool Input::IsKeyDown(const int& Key)
{
	return KeyInput::IsKeyDown(Key);
}

// 複数キーを押した瞬間を判定.
bool Input::IsKeyDown(const std::vector<int>& KeyList)
{
	return KeyInput::IsKeyDown(KeyList);
}

// キーを離した瞬間を判定.
bool Input::IsKeyUp(const int& Key)
{
	return KeyInput::IsKeyUp(Key);
}

// キーの継続入力を判定.
bool Input::IsKeyRepeat(const int& Key)
{
	return KeyInput::IsKeyRepeat(Key);
}

// 複数キーの継続入力を判定.
bool Input::IsKeyRepeat(const std::vector<int>& KeyList)
{
	return KeyInput::IsKeyRepeat(KeyList);
}

// カーソルを中央に固定.
void Input::CenterMouseCursor()
{
	Mouse::CenterMouseCursor();
}

// カーソルを画面内で折り返す.
void Input::WrapCursorInScreen()
{
	Mouse::WrapCursorInScreen();
}

// カーソルがウィンドウ内か判定.
const bool Input::IsCursorInWindow()
{
	return Mouse::IsCursorInWindow();
}

// カーソルが指定領域内か判定.
const bool Input::IsCursorInRegion(const DirectX::XMFLOAT2& Position, const DirectX::XMFLOAT2& Size)
{
	return Mouse::IsCursorInRegion(Position, Size);
}

// 現在のスクリーン座標を取得.
const DirectX::XMFLOAT2 Input::GetCursorPosition()
{
	return Mouse::GetCursorPosition();
}

// 現在のクライアント座標を取得.
const DirectX::XMFLOAT2 Input::GetClientCursorPosition()
{
	return Mouse::GetClientCursorPosition();
}

// 前回のスクリーン座標を取得.
const DirectX::XMFLOAT2 Input::GetPastCursorPosition()
{
	return Mouse::GetPastCursorPosition();
}

// 前回のクライアント座標を取得.
const DirectX::XMFLOAT2 Input::GetPastClientCursorPosition()
{
	return Mouse::GetPastClientCursorPosition();
}

// カーソルの移動量を取得.
const DirectX::XMFLOAT2 Input::GetClientCursorDelta()
{
	return Mouse::GetClientCursorDelta();
}

// ホイールの操作方向を取得.
const int Input::GetWheelDirection()
{
	return Mouse::GetWheelDirection();
}

// ホイールの操作方向を設定.
void Input::SetWheelDirection(const int Direction)
{
	Mouse::SetWheelDirection(Direction);
}

// カーソルの中央固定を判定.
const bool Input::IsCenterMouseCursor()
{
	return Mouse::IsCenterMouseCursor();
}

// カーソルの中央固定を設定.
void Input::SetCenterMouseCursor(const bool IsCenter)
{
	Mouse::SetCenterMouseCursor(IsCenter);
}

// マウスの掴み状態を判定.
const bool Input::IsMouseGrab()
{
	return Mouse::IsMouseGrab();
}

// マウスの掴み状態を設定.
void Input::SetMouseGrab(const bool IsGrab)
{
	Mouse::SetMouseGrab(IsGrab);
}

// カーソルの表示を設定.
void Input::SetShowCursor(const bool& IsShowCursor)
{
	Mouse::SetShowCursor(IsShowCursor);
}

// ボタンを押した瞬間を判定.
const bool Input::IsButtonDown(const XInput::Key Key, const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->IsDown(Key);
}

// ボタンを離した瞬間を判定.
const bool Input::IsButtonUp(const XInput::Key Key, const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->IsUp(Key);
}

// ボタンの継続入力を判定.
const bool Input::IsButtonRepeat(const XInput::Key Key, const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->IsRepeat(Key);
}

// 左スティックの方向入力を判定.
const bool Input::IsLStickDirectionDown(const XInput::StickState Dir, const bool IsFirstPress, const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->IsLStickDirectionDown(Dir, IsFirstPress);
}

// 右スティックの方向入力を判定.
const bool Input::IsRStickDirectionDown(const XInput::StickState Dir, const bool IsFirstPress, const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->IsRStickDirectionDown(Dir, IsFirstPress);
}

// 左スティックの入力終了を判定.
const bool Input::IsLStickDirectionUp(const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->IsLStickDirectionUp();
}

// 右スティックの入力終了を判定.
const bool Input::IsRStickDirectionUp(const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->IsRStickDirectionUp();
}

// 左スティックの継続入力を判定.
const bool Input::IsLStickDirectionRepeat(const XInput::StickState Dir, const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->IsLStickDirectionRepeat(Dir);
}

// 右スティックの継続入力を判定.
const bool Input::IsRStickDirectionRepeat(const XInput::StickState Dir, const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->IsRStickDirectionRepeat(Dir);
}

// 左スティックの入力を判定.
const bool Input::IsLStickActive(const float DeadZone, const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->IsLStickActive(DeadZone);
}

// 右スティックの入力を判定.
const bool Input::IsRStickActive(const float DeadZone, const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->IsRStickActive(DeadZone);
}

// コントローラーを取得.
const std::shared_ptr<XInput> Input::GetController(const int Id)
{
	if (Id < 0 || Id >= CONTROLLER_MAX) { return {}; }
	const Input* p_instance = ServiceLocator::Get<Input>();
	if (!p_instance) { return {}; }
	return p_instance->m_spControllers[Id];
}

// 左スティックの方向を取得.
const DirectX::XMFLOAT2 Input::GetLStickDirection(const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->GetLStickDirection();
}

// 右スティックの方向を取得.
const DirectX::XMFLOAT2 Input::GetRStickDirection(const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->GetRStickDirection();
}

// 左トリガーの生値を取得.
const float Input::GetLTriggerRaw(const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->GetLTriggerRaw();
}

// 右トリガーの生値を取得.
const float Input::GetRTriggerRaw(const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->GetRTriggerRaw();
}

// 左トリガーの入力値を取得.
const float Input::GetLTrigger(const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->GetLeftTrigger();
}

// 右トリガーの入力値を取得.
const float Input::GetRTrigger(const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->GetRightTrigger();
}

// 前回の左トリガー値を取得.
const float Input::GetPastLTrigger(const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->GetPastLeftTrigger();
}

// 前回の右トリガー値を取得.
const float Input::GetPastRTrigger(const int Id)
{
	XInput* p_controller = FindController(Id);
	if (!p_controller) { return {}; }
	return p_controller->GetPastRightTrigger();
}

// コントローラーを取得.
XInput* Input::FindController(int Id) noexcept
{
	if (Id < 0 || Id >= CONTROLLER_MAX) { return nullptr; }
	Input* p_instance = ServiceLocator::Get<Input>();
	return p_instance ? p_instance->m_spControllers[Id].get() : nullptr;
}

// 全コントローラーを更新.
void Input::UpdateForAllController()
{
	for (const auto& controller : m_spControllers)
	{
		controller->Update();
	}
}

// コントローラーを作成.
void Input::CreateController()
{
	for (int i = 0; i < CONTROLLER_MAX; ++i)
	{
		DWORD pad_id = static_cast<DWORD>(i);
		m_spControllers[i] = std::make_shared<XInput>(pad_id);
	}
}
