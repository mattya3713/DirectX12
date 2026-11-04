#include "Mouse.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"

Mouse::Mouse()
	: m_hWnd				{}
	, m_NowMousePoint       {}
	, m_PastMousePoint      {}
	, m_NowClientMousePoint	{}
	, m_PastClientMousePoint{}
	, m_ClientCursorDelta	{}
	, m_WheelDirection		{ 0 }
	, m_IsGrab              { false }
	, m_IsCenterMouseCursor { false }
	, m_IsShowCursor		{ true }
{
}

Mouse::~Mouse()
{
}

void Mouse::Update()
{
	Mouse* p_instance = ServiceLocator::Get<Mouse>();
	if (!p_instance) { return; }

	// フォーカスを失っている間はカーソル非表示(ShowCursor()はウィンドウ単位ではなく
	// システム全体のカウンタを操作するAPIのため、ここで強制解除しないとウィンドウが
	// バックグラウンドへ回った瞬間にユーザーの実カーソルがデスクトップ全体で消えたまま
	// 戻らなくなる. カメラ側の各Update()はフォーカス復帰後に自然に再度隠す).
	if (p_instance->m_IsShowCursor == false && GetForegroundWindow() != p_instance->m_hWnd)
	{
		ShowCursor(TRUE);
		p_instance->m_IsShowCursor = true;
	}

	// 座標の取得・変換に失敗したフレームは移動量を出さない.
	POINT screen_point{};
	if (!GetCursorPos(&screen_point)) { p_instance->m_ClientCursorDelta = {}; return; }
	POINT client_point = screen_point;
	if (!ScreenToClient(p_instance->m_hWnd, &client_point)) { p_instance->m_ClientCursorDelta = {}; return; }

	p_instance->m_PastMousePoint       = p_instance->m_NowMousePoint;
	p_instance->m_PastClientMousePoint = p_instance->m_NowClientMousePoint;
	p_instance->m_NowMousePoint        = screen_point;
	p_instance->m_NowClientMousePoint  = client_point;

	// 移動距離を調べる.
	p_instance->m_ClientCursorDelta.x = static_cast<float>(p_instance->m_NowClientMousePoint.x - p_instance->m_PastClientMousePoint.x);
	p_instance->m_ClientCursorDelta.y = static_cast<float>(p_instance->m_NowClientMousePoint.y - p_instance->m_PastClientMousePoint.y);
}

// マウスカーソルをウィンドウの中心に固定する.
void Mouse::CenterMouseCursor()
{
	Mouse* p_instance = ServiceLocator::Get<Mouse>();
	if (!p_instance || !p_instance->m_hWnd || !p_instance->m_IsCenterMouseCursor) { return; }

	// このウィンドウが実際にフォアグラウンド(フォーカス中)でなければ何もしない.
	// (これが無いと、ウィンドウがバックグラウンドにあってもThirdPersonCamera等が
	// アクティブな限り毎フレーム実際のマウスカーソルを強制的に奪い続けてしまい、
	// 他の作業中に操作不能になる).
	if (GetForegroundWindow() != p_instance->m_hWnd) { return; }

	// クライアント領域の位置とサイズを取得.
	RECT rect{};
	if (!GetClientRect(p_instance->m_hWnd, &rect)) { return; }

	// ウィンドウの中心を計算.
	int center_x = (rect.right - rect.left) / 2;
	int center_y = (rect.bottom - rect.top) / 2;

	// クライアント座標をスクリーン座標に変換.
	POINT center_point = { center_x, center_y };
	if (!ClientToScreen(p_instance->m_hWnd, &center_point)) { return; }

	// マウス座標をウィンドウの中心に固定.
	if (!SetCursorPos(center_point.x, center_point.y)) { return; }

	// 中心の位置をNowClientMousePointとして更新.
	p_instance->m_NowClientMousePoint.x = center_x;
	p_instance->m_NowClientMousePoint.y = center_y;
}

// マウスカーソルがスクリーン内に収まるようにする.
void Mouse::WrapCursorInScreen()
{
	Mouse* p_instance = ServiceLocator::Get<Mouse>();
	if (!p_instance) { return; }

	// 画面の解像度を取得.
	int screen_width = GetSystemMetrics(SM_CXSCREEN);
	int screen_height = GetSystemMetrics(SM_CYSCREEN);

	int new_cursor_pos_x = p_instance->m_NowMousePoint.x;
	int new_cursor_pos_y = p_instance->m_NowMousePoint.y;

	if (new_cursor_pos_x <= 0) {
		new_cursor_pos_x = screen_width - 1;
	}
	else if (new_cursor_pos_x >= screen_width - 1) {
		new_cursor_pos_x = 0;
	}

	if (new_cursor_pos_y <= 0) {
		new_cursor_pos_y = screen_height - 1;
	}
	else if (new_cursor_pos_y >= screen_height - 1) {
		new_cursor_pos_y = 0;
	}

	SetCursorPos(new_cursor_pos_x, new_cursor_pos_y);
}

// マウスカーソルがウィンドウ内にあるか判定.
bool Mouse::IsCursorInWindow()
{
	Mouse* p_instance = ServiceLocator::Get<Mouse>();
	if (!p_instance) { return false; }

	// クライアント領域の位置とサイズを取得.
	RECT rect{};
	if (!GetClientRect(p_instance->m_hWnd, &rect)) { return false; }

	bool is_right_of_left = p_instance->m_NowClientMousePoint.x >= rect.left;	// x座標が左端より右にあるか.
	bool is_left_of_right = p_instance->m_NowClientMousePoint.x < rect.right;	// x座標が右端より左にあるか.

	bool is_bottom_of_top = p_instance->m_NowClientMousePoint.y >= rect.top;	// y座標が上端より下にあるか.
	bool is_top_of_bottom = p_instance->m_NowClientMousePoint.y < rect.bottom;	// y座標が下端より上にあるか.

	// X軸とY軸の境界を判定.
	bool is_within_x = is_right_of_left && is_left_of_right;
	bool is_within_y = is_bottom_of_top && is_top_of_bottom;

	// クライアント領域内か判定.
	return is_within_x && is_within_y;
}

// マウスカーソルが指定領域にあるか判定.
bool Mouse::IsCursorInRegion(const DirectX::XMFLOAT2& Position, const DirectX::XMFLOAT2& Size)
{
	Mouse* p_instance = ServiceLocator::Get<Mouse>();
	if (!p_instance) { return false; }

	return p_instance->m_NowClientMousePoint.x >= Position.x && p_instance->m_NowClientMousePoint.x <= Position.x + Size.x &&
		p_instance->m_NowClientMousePoint.y >= Position.y && p_instance->m_NowClientMousePoint.y <= Position.y + Size.y;
}

void Mouse::SethWnd(HWND hWnd)
{
	if (Mouse* p_instance = ServiceLocator::Get<Mouse>()) { p_instance->m_hWnd = hWnd; }
}

DirectX::XMFLOAT2 Mouse::GetCursorPosition()
{
	Mouse* p_instance = ServiceLocator::Get<Mouse>();
	if (!p_instance) { return {}; }
	float x = static_cast<float>(p_instance->m_NowMousePoint.x);
	float y = static_cast<float>(p_instance->m_NowMousePoint.y);

	return DirectX::XMFLOAT2(x, y);
}

DirectX::XMFLOAT2 Mouse::GetClientCursorPosition()
{
	Mouse* p_instance = ServiceLocator::Get<Mouse>();
	if (!p_instance) { return {}; }
	float x = static_cast<float>(p_instance->m_NowClientMousePoint.x);
	float y = static_cast<float>(p_instance->m_NowClientMousePoint.y);

	return DirectX::XMFLOAT2(x, y);
}

DirectX::XMFLOAT2 Mouse::GetPastCursorPosition()
{
	Mouse* p_instance = ServiceLocator::Get<Mouse>();
	if (!p_instance) { return {}; }
	float x = static_cast<float>(p_instance->m_PastMousePoint.x);
	float y = static_cast<float>(p_instance->m_PastMousePoint.y);

	return DirectX::XMFLOAT2(x, y);
}

DirectX::XMFLOAT2 Mouse::GetPastClientCursorPosition()
{
	Mouse* p_instance = ServiceLocator::Get<Mouse>();
	if (!p_instance) { return {}; }
	float x = static_cast<float>(p_instance->m_PastClientMousePoint.x);
	float y = static_cast<float>(p_instance->m_PastClientMousePoint.y);

	return DirectX::XMFLOAT2(x, y);
}

DirectX::XMFLOAT2 Mouse::GetClientCursorDelta()
{
	Mouse* p_instance = ServiceLocator::Get<Mouse>();
	if (!p_instance) { return {}; }
	float x = static_cast<float>(p_instance->m_ClientCursorDelta.x);
	float y = static_cast<float>(p_instance->m_ClientCursorDelta.y);

	return DirectX::XMFLOAT2(x, y);
}

int Mouse::GetWheelDirection()
{
	const Mouse* p_instance = ServiceLocator::Get<Mouse>();
	return p_instance ? p_instance->m_WheelDirection : 0;
}

void Mouse::SetWheelDirection(const int& Direction)
{
	if (Mouse* p_instance = ServiceLocator::Get<Mouse>()) { p_instance->m_WheelDirection = Direction; }
}

bool Mouse::IsCenterMouseCursor()
{
	const Mouse* p_instance = ServiceLocator::Get<Mouse>();
	return p_instance ? p_instance->m_IsCenterMouseCursor : false;
}

void Mouse::SetCenterMouseCursor(const bool& IsCenter)
{
	if (Mouse* p_instance = ServiceLocator::Get<Mouse>()) { p_instance->m_IsCenterMouseCursor = IsCenter; }
}

bool Mouse::IsMouseGrab()
{
	const Mouse* p_instance = ServiceLocator::Get<Mouse>();
	return p_instance ? p_instance->m_IsGrab : false;
}

void Mouse::SetMouseGrab(const bool& IsGrab)
{
	if (Mouse* p_instance = ServiceLocator::Get<Mouse>()) { p_instance->m_IsGrab = IsGrab; }
}

void Mouse::SetShowCursor(const bool& IsShowCursor)
{
	Mouse* p_instance = ServiceLocator::Get<Mouse>();
	if (!p_instance) { return; }

	if (p_instance->m_IsShowCursor == IsShowCursor) { return; }
	p_instance->m_IsShowCursor = IsShowCursor;
	ShowCursor(IsShowCursor);
}
