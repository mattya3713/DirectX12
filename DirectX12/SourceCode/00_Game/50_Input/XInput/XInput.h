#pragma once

#include <Windows.h>
#include <Xinput.h>
#include <DirectXMath.h>

#pragma comment(lib, "xinput.lib")

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/09.
* @brief     : Xboxコントローラー1台分の入力を扱うクラス.
**********************************************************************************/

class XInput final
{
public: // 定数.

	// トリガー入力範囲.
	static constexpr BYTE TRIGGER_MIN = 0;
	static constexpr BYTE TRIGGER_MAX = 255;

	// スティック入力範囲.
	static constexpr SHORT THUMB_MIN = -32768;
	static constexpr SHORT THUMB_MAX = 32767;

	// 振動範囲.
	static constexpr WORD VIBRATION_MIN = 0;
	static constexpr WORD VIBRATION_MAX = 65535;

public:
	enum Key
	{
		None = -1,
		Up,		// 方向パッド:上.
		Down,	// 方向パッド:下.
		Left,	// 方向パッド:左.
		Right,	// 方向パッド:右.
		Start,	// ボタン:スタート.
		Back,	// ボタン:バック.
		LStick,	// ボタン:左スティック.
		RStick,	// ボタン:右スティック.
		LB,		// ボタン:LB.
		RB,		// ボタン:RB.
		A,		// ボタン:A.
		B,		// ボタン:B.
		X,		// ボタン:X.
		Y,		// ボタン:Y.

		Max,
		First = Up,
		Last = Y,
	};

	enum class StickState
	{
		None = -1,	// 未入力.
		Up = 0,		// 上.
		Down,		// 下.
		Left,		// 左.
		Right,		// 右.

		Max,
	};

public:
	explicit XInput(DWORD PadId);
	~XInput() = default;
	XInput(const XInput&) = delete;
	XInput& operator=(const XInput&) = delete;

	bool Update();
	void EndProc();

	// ボタンを押下した瞬間か判定.
	bool IsDown(Key TargetKey) const noexcept;
	// ボタンを離した瞬間か判定.
	bool IsUp(Key TargetKey) const noexcept;
	// 前回と今回の両方でボタンが押されているか判定(初回押下は含まない).
	bool IsRepeat(Key TargetKey) const noexcept;

	/**********************************************************
	* @brief     : 左スティックの方向入力を判定する.
	* @param[in] : Dir          判定する方向.
	* @param[in] : IsFirstPress 無入力からの初回入力だけ判定するか.
	* @return    : bool         入力された瞬間ならtrue.
	**********************************************************/
	bool IsLStickDirectionDown(StickState Dir, const bool IsFirstPress = false);

	/**********************************************************
	* @brief     : 右スティックの方向入力を判定する.
	* @param[in] : Dir          判定する方向.
	* @param[in] : IsFirstPress 無入力からの初回入力だけ判定するか.
	* @return    : bool         入力された瞬間ならtrue.
	**********************************************************/
	bool IsRStickDirectionDown(StickState Dir, const bool IsFirstPress = false);

	// スティックが未入力になった瞬間か判定.
	bool IsLStickDirectionUp();
	bool IsRStickDirectionUp();

	// 前回と今回の両方で指定方向に入力されているか判定.
	bool IsLStickDirectionRepeat(StickState Dir);
	bool IsRStickDirectionRepeat(StickState Dir);

	// スティック入力の長さの2乗がDeadZoneを超えるか判定.
	bool IsLStickActive(const float DeadZone = 0.0f);
	bool IsRStickActive(const float DeadZone = 0.0f);

public: // Getter、Setter.

	// トリガーの生の値(0～255)を取得.
	const BYTE GetLTriggerRaw() const noexcept;
	const BYTE GetRTriggerRaw() const noexcept;

	// トリガーの正規化された値(0.0f～1.0f)を取得.
	const float GetLeftTrigger() const noexcept;
	const float GetRightTrigger() const noexcept;

	// 前回フレームのトリガー正規化値(0.0f～1.0f)を取得.
	const float GetPastLeftTrigger() const noexcept;
	const float GetPastRightTrigger() const noexcept;

	// 各軸のデッドゾーンを差し引いた入力値を取得.
	const DirectX::XMFLOAT2 GetLStickDirection() const noexcept;
	const DirectX::XMFLOAT2 GetRStickDirection() const noexcept;

	// 左スティックの生入力値を取得.
	const DirectX::XMFLOAT2 GetLThumb() const noexcept;
	const float GetLThumbX() const noexcept;
	const float GetLThumbY() const noexcept;

	// 左スティックの-1～1にクランプされた入力値を取得.
	const DirectX::XMFLOAT2 GetLThumb_Clamp() const noexcept;
	const float GetLThumbX_Clamp() const noexcept;
	const float GetLThumbY_Clamp() const noexcept;

	// 右スティックの生入力値を取得.
	const DirectX::XMFLOAT2 GetRThumb() const noexcept;
	const float GetRThumbX() const noexcept;
	const float GetRThumbY() const noexcept;

	// 右スティックの-1～1にクランプされた入力値を取得.
	const DirectX::XMFLOAT2 GetRThumb_Clamp() const noexcept;
	const float GetRThumbX_Clamp() const noexcept;
	const float GetRThumbY_Clamp() const noexcept;

	// パッド番号を取得.
	const DWORD GetPadID() const noexcept;

	// 接続状態を取得.
	const bool IsConnect() const noexcept;

	/**********************************************************
	* @brief     : コントローラーの振動を設定する.
	* @param[in] : LeftMotorSpd  左モーターの強さ.
	* @param[in] : RightMotorSpd 右モーターの強さ.
	* @return    : bool          設定に成功したか.
	**********************************************************/
	bool SetVibration(WORD LeftMotorSpd, WORD RightMotorSpd);

private:
	// 入力状態の更新.
	bool UpdateStatus();
	/**********************************************************
	* @brief     : 指定ボタンが入力されているか判定.
	* @param[in] : GamePad 判定するボタンのビット.
	* @param[in] : State   判定する入力状態.
	* @return    : bool    入力されていればtrue.
	**********************************************************/
	static bool IsKeyCore(WORD GamePad, const XINPUT_STATE& State) noexcept;
	// ボタン入力をWORD型に変換.
	static WORD GenerateGamePadValue(Key TargetKey) noexcept;
	/**********************************************************
	* @brief     : スティック入力がデッドゾーンを超えているか判定.
	* @param[in] : DeadZone   入力の長さの2乗と比較する閾値.
	* @param[in] : StickSlope スティック入力.
	* @return    : bool       閾値を超えていればtrue.
	**********************************************************/
	static bool IsOutsideDeadZone(float DeadZone, const DirectX::XMFLOAT2& StickSlope) noexcept;
	/**********************************************************
	* @brief     : スティック入力の方向を判定.
	* @param[in] : UseStickDir スティック入力.
	* @param[out]: OutState    判定した方向.
	* @return    : bool        方向を判定できたらtrue.
	**********************************************************/
	bool IsStickInput(const DirectX::XMFLOAT2& UseStickDir, StickState& OutState);

private:
	DWORD				m_PadID;			// パッド番号(0～3).
	XINPUT_STATE        m_State;			// キー入力情報.
	XINPUT_STATE		m_PastState;		// キー入力情報(キーストローク判定用).
	XINPUT_VIBRATION    m_Vibration;		// 振動.
	StickState			m_LStickState;		// 左スティック入力情報.
	StickState			m_RStickState;		// 右スティック入力情報.
	StickState			m_PastLStickState;	// 前回の左スティック入力情報.
	StickState			m_PastRStickState;	// 前回の右スティック入力情報.
	int					m_VibrationTime;	// 振動処理の時間計測用.
	bool				m_IsConnect;		// 接続判定.
	bool				m_IsVibration;		// 振動があったか.
};
