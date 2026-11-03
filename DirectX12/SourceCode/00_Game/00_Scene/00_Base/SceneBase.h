#pragma once

#include <Windows.h>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : シーンの初期化・更新・描画を定義する基底クラス.
* @pattern   : State.
**********************************************************************************/

class SceneBase
{
public:
	SceneBase() noexcept
		: m_hWnd	{ nullptr }
	{
	}
	virtual ~SceneBase() noexcept = default;

	SceneBase(const SceneBase&)            = delete;
	SceneBase& operator=(const SceneBase&) = delete;
	SceneBase(SceneBase&&)                 = delete;
	SceneBase& operator=(SceneBase&&)      = delete;

	// シーン内のオブジェクトを初期化.
	virtual void Initialize() = 0;

	// 描画資源を生成.
	virtual void Create() = 0;

	virtual void Update() = 0;

	virtual void LateUpdate() = 0;

	virtual void Draw() = 0;

protected:
	HWND m_hWnd; // ウィンドウハンドル(非所有).
};
