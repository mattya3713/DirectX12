#pragma once

#include <array>
#include <memory>
#include <vector>
#include <Windows.h>
#include <DirectXMath.h>

#include "00_Game/50_Input/XInput/XInput.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/09.
* @brief     : 入力機のラッパークラス, ServiceLocator経由で利用する.
*            : キーボード/マウスはKeyInput/Mouse(いずれも別途ServiceLocator登録)へ委譲し、
*            : コントローラー(最大4台)はこのクラスが直接所有する.
**********************************************************************************/

class Input final
{
public:
	static constexpr int CONTROLLER_MAX = 4; // コントローラーの最大数.

public:
	Input();
	~Input() = default;
	Input(const Input&) = delete;
	Input& operator=(const Input&) = delete;

	static void Update();

	// ウィンドウハンドルを設定.
	static void SethWnd(HWND hWnd);

public: // キーボード.
	static bool IsKeyPress(const int& Key);
	static bool IsKeyPress(const std::vector<int>& KeyList);
	static bool IsKeyDown(const int& Key);
	static bool IsKeyDown(const std::vector<int>& KeyList);
	static bool IsKeyUp(const int& Key);
	static bool IsKeyRepeat(const int& Key);
	static bool IsKeyRepeat(const std::vector<int>& KeyList);

public: // マウス.
	static void CenterMouseCursor();
	static void WrapCursorInScreen();
	static const bool IsCursorInWindow();
	/**********************************************************
	* @brief     : カーソルが範囲内にあるか判定.
	* @param[in] : Position 範囲の左上座標.
	* @param[in] : Size     範囲の幅と高さ.
	* @return    : bool     範囲内ならtrue.
	**********************************************************/
	static const bool IsCursorInRegion(const DirectX::XMFLOAT2& Position, const DirectX::XMFLOAT2& Size);

	// GetCursorPosition       : ディスプレイ基準.
	// GetClientCursorPosition : ウィンドウ基準.
	static const DirectX::XMFLOAT2 GetCursorPosition();
	static const DirectX::XMFLOAT2 GetClientCursorPosition();
	static const DirectX::XMFLOAT2 GetPastCursorPosition();
	static const DirectX::XMFLOAT2 GetPastClientCursorPosition();
	static const DirectX::XMFLOAT2 GetClientCursorDelta();

	static const int GetWheelDirection();
	static void SetWheelDirection(const int Direction);

	static const bool IsCenterMouseCursor();
	static void SetCenterMouseCursor(const bool IsCenter);

	static const bool IsMouseGrab();
	static void SetMouseGrab(const bool IsGrab);

	static void SetShowCursor(const bool& IsShowCursor);

public: // コントローラー.

	/**********************************************************
	* @brief     : ボタンを押した瞬間か判定.
	* @param[in] : Key 判定するボタン.
	* @param[in] : Id  コントローラー番号(0～3).
	* @return    : bool 押した瞬間ならtrue.
	**********************************************************/
	static const bool IsButtonDown(const XInput::Key Key, const int Id = 0);
	/**********************************************************
	* @brief     : ボタンを離した瞬間か判定.
	* @param[in] : Key 判定するボタン.
	* @param[in] : Id  コントローラー番号(0～3).
	* @return    : bool 離した瞬間ならtrue.
	**********************************************************/
	static const bool IsButtonUp(const XInput::Key Key, const int Id = 0);
	/**********************************************************
	* @brief     : ボタンを押し続けているか判定.
	* @param[in] : Key 判定するボタン.
	* @param[in] : Id  コントローラー番号(0～3).
	* @return    : bool 押し続けていればtrue.
	**********************************************************/
	static const bool IsButtonRepeat(const XInput::Key Key, const int Id = 0);

	/**********************************************************
	* @brief     : 左スティックの方向入力を判定.
	* @param[in] : Dir          判定する方向.
	* @param[in] : IsFirstPress 無入力からの入力だけ判定するか.
	* @param[in] : Id           コントローラー番号(0～3).
	* @return    : bool         入力された瞬間ならtrue.
	**********************************************************/
	static const bool IsLStickDirectionDown(const XInput::StickState Dir, const bool IsFirstPress = false, const int Id = 0);
	/**********************************************************
	* @brief     : 右スティックの方向入力を判定.
	* @param[in] : Dir          判定する方向.
	* @param[in] : IsFirstPress 無入力からの入力だけ判定するか.
	* @param[in] : Id           コントローラー番号(0～3).
	* @return    : bool         入力された瞬間ならtrue.
	**********************************************************/
	static const bool IsRStickDirectionDown(const XInput::StickState Dir, const bool IsFirstPress = false, const int Id = 0);

	// スティックが未入力になった瞬間か判定.
	static const bool IsLStickDirectionUp(const int Id = 0);
	static const bool IsRStickDirectionUp(const int Id = 0);

	/**********************************************************
	* @brief     : 左スティックの継続入力を判定.
	* @param[in] : Dir 判定する方向.
	* @param[in] : Id  コントローラー番号(0～3).
	* @return    : bool 同じ方向を入力し続けていればtrue.
	**********************************************************/
	static const bool IsLStickDirectionRepeat(const XInput::StickState Dir, const int Id = 0);
	/**********************************************************
	* @brief     : 右スティックの継続入力を判定.
	* @param[in] : Dir 判定する方向.
	* @param[in] : Id  コントローラー番号(0～3).
	* @return    : bool 同じ方向を入力し続けていればtrue.
	**********************************************************/
	static const bool IsRStickDirectionRepeat(const XInput::StickState Dir, const int Id = 0);

	/**********************************************************
	* @brief     : 左スティックの入力を判定.
	* @param[in] : DeadZone 入力の長さの2乗と比較する閾値.
	* @param[in] : Id       コントローラー番号(0～3).
	* @return    : bool     閾値を超えていればtrue.
	**********************************************************/
	static const bool IsLStickActive(const float DeadZone = 0.0f, const int Id = 0);
	/**********************************************************
	* @brief     : 右スティックの入力を判定.
	* @param[in] : DeadZone 入力の長さの2乗と比較する閾値.
	* @param[in] : Id       コントローラー番号(0～3).
	* @return    : bool     閾値を超えていればtrue.
	**********************************************************/
	static const bool IsRStickActive(const float DeadZone = 0.0f, const int Id = 0);

	// コントローラーを取得. 番号が範囲外、または未登録なら空.
	static const std::shared_ptr<XInput> GetController(const int Id = 0);

	// スティックの入力方向を取得.
	static const DirectX::XMFLOAT2 GetLStickDirection(const int Id = 0);
	static const DirectX::XMFLOAT2 GetRStickDirection(const int Id = 0);

	// トリガーの入力値を取得.
	static const float GetLTriggerRaw(const int Id = 0);
	static const float GetRTriggerRaw(const int Id = 0);
	static const float GetLTrigger(const int Id = 0);
	static const float GetRTrigger(const int Id = 0);
	static const float GetPastLTrigger(const int Id = 0);
	static const float GetPastRTrigger(const int Id = 0);

private:
	// 指定番号のコントローラーを取得(非所有).
	static XInput* FindController(int Id) noexcept;
	// 全てのコントローラーの更新.
	void UpdateForAllController();
	// コントローラーの作成.
	void CreateController();

private:
	std::array<std::shared_ptr<XInput>, CONTROLLER_MAX> m_spControllers; // 各コントローラー.
};
