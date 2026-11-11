#pragma once

#include <map>
#include <optional>
#include <vector>
#include <DirectXMath.h>

#include "00_Game/50_Input/Input.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/09.
* @brief     : 仮想パッド入力ラッパークラス
*            : キーボード/マウス/コントローラ等の入力を抽象化して
*            : ゲーム内のアクションへマッピングする機能を提供する。ServiceLocator経由で利用する.
**********************************************************************************/

class VirtualPad final
{
public:
	// ゲーム内アクション列挙.
	enum class eGameAction
	{
		None,
		MoveForward,
		MoveBackward,
		MoveRight,
		MoveLeft,
		Cancel,
		Attack,
		Parry,
		Dodge,
		Pause,
		SpecialAttack,

		// 軸入力用コンポーネント.
		Move_Axis_X,
		Move_Axis_Y,
		Camera_X,
		Camera_Y,
	};

	// 軸入力の種類.
	enum class eGameAxisAction
	{
		None,
		CameraMove,
		Move,
	};

	// アクションのタイプ(ボタンか軸か).
	enum class eActionType
	{
		Button,
		Axis
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/09.
	* @brief     : アクションに割り当てる入力元を保持する.
	**********************************************************************************/
	struct InputSource final
	{
		enum class eSourceType
		{
			KeyBorad,
			MouseButton,
			MouseMove,
			ControllerButton,
			ControllerStickDir,
			ControllerStickAxis,
			ControllerTriggerAxis
		};

		eSourceType Type;								// 入力ソースの種類.
		int KeyCode = 0;								// キーコード(キーボード用).
		XInput::Key ControllerKey = XInput::Key::None;	// コントローラボタン.

		XInput::StickState StickState = XInput::StickState::None; // スティック状態.

		enum class eStickTarget
		{
			None,
			Left,
			Right,
			LeftTrigger,
			RightTrigger
		};

		eStickTarget StickTarget = eStickTarget::None; // スティックの対象.

		float Scale = 1.0f; // 入力スケール(軸系で使用).
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/09.
	* @brief     : アクションに割り当てる入力元をまとめる.
	**********************************************************************************/
	struct ActionBinding final
	{
		eActionType Type = eActionType::Button;	// アクションタイプ.
		std::vector<InputSource> Sources;		// バインドされた入力ソース一覧.
	};

public:
	VirtualPad();
	~VirtualPad() = default;

	// アクションごとの入力割り当て.
	std::map<eGameAction, ActionBinding> m_KeyMap;

public:
	// 指定アクションの押下状態を返す. 通常のキーとボタンは2フレーム目から成立する.
	bool IsActionPress(eGameAction Action) const noexcept;

	/**********************************************************
	* @brief     : 指定アクションが押された瞬間かを判定.
	* @param[in] : Action          判定するアクション.
	* @param[in] : InputBufferTime 入力猶予時間(現在は未使用).
	* @return    : bool            押された瞬間ならtrue.
	**********************************************************/
	bool IsActionDown(eGameAction Action, float InputBufferTime = 0.0f) const noexcept;

	// 指定アクションが離された瞬間かを返す.
	bool IsActionUp(eGameAction Action) const noexcept;

	// 軸入力の取得.
	DirectX::XMFLOAT2 GetAxisInput(eGameAxisAction AxisType) const noexcept;

	// デフォルトの入力バインディングをセットアップする.
	void SetupDefaultBindings();

	/**********************************************************
	* @brief     : OS入力を送らずゲーム内の入力を再生.
	*            : 呼び出しごとに前回の押下状態を更新する.
	*            : 再生中のカメラ軸入力はゼロになる.
	* @param[in] : Held      押下中のアクション.
	* @param[in] : Move      移動軸.
	* @param[in] : ExtraHeld 追加で押下中のアクション.
	**********************************************************/
	void SetReplayInput(eGameAction Held, DirectX::XMFLOAT2 Move, eGameAction ExtraHeld = eGameAction::None) noexcept
	{
		m_ProbePrevious = m_ProbeHeld;
		m_ProbeExtraPrevious = m_ProbeExtraHeld;
		m_ProbeHeld = Held;
		m_ProbeExtraHeld = ExtraHeld;
		m_ProbeMove = Move;
		m_ProbeInputEnabled = true;
	}
	void ClearReplayInput() noexcept
	{
		m_ProbeInputEnabled = false;
		m_ProbeHeld = m_ProbePrevious = eGameAction::None;
		m_ProbeExtraHeld = m_ProbeExtraPrevious = eGameAction::None;
	}

#if _DEBUG
	// AI/自動テスト用の移動軸上書き(実キーボード入力を無視してこの値を返す. nulloptで解除).
	void SetDebugMoveOverride(std::optional<DirectX::XMFLOAT2> Value) noexcept { m_DebugMoveOverride = Value; }
	/**********************************************************
	* @brief     : デバッグ用の入力を再生.
	* @param[in] : Held      押下中のアクション.
	* @param[in] : Move      移動軸.
	* @param[in] : ExtraHeld 追加で押下中のアクション.
	**********************************************************/
	void SetDebugProbeInput(eGameAction Held, DirectX::XMFLOAT2 Move, eGameAction ExtraHeld = eGameAction::None) noexcept
	{
		SetReplayInput(Held, Move, ExtraHeld);
	}
	void ClearDebugProbeInput() noexcept
	{
		ClearReplayInput();
	}
#endif

private:
	// アクションの状態チェック種別.
	enum class eButtonQuery
	{
		Held,
		Down,
		Up
	};

	/**********************************************************
	* @brief     : 再生中のアクションの状態を判定.
	* @param[in] : Action 判定するアクション.
	* @param[in] : Query  押下状態の種類.
	* @return    : bool   指定の状態ならtrue.
	**********************************************************/
	bool CheckReplayAction(eGameAction Action, eButtonQuery Query) const noexcept;

	/**********************************************************
	* @brief     : 割り当てられた入力からアクションの状態を判定.
	* @param[in] : Action      判定するアクション.
	* @param[in] : Query       押下状態の種類.
	* @param[in] : KeyCheck    キー入力の判定関数.
	* @param[in] : ButtonCheck コントローラ入力の判定関数.
	* @return    : 条件を満たす入力があればtrue.
	**********************************************************/
	template <typename KeyCheckFunc, typename ButtonCheckFunc>
	bool CheckActionState(eGameAction Action, eButtonQuery Query, KeyCheckFunc&& KeyCheck, ButtonCheckFunc&& ButtonCheck) const;

	// 単一コンポーネント(例: Move_Axis_X等)の軸値を取得する.
	float GetSingleAxisValue(eGameAction ComponentAction) const noexcept;

private:
	bool m_ProbeInputEnabled;                // 入力再生の有効状態.
	eGameAction m_ProbeHeld;                 // 現在の入力.
	eGameAction m_ProbePrevious;             // 前回の入力.
	eGameAction m_ProbeExtraHeld;            // 現在の追加入力.
	eGameAction m_ProbeExtraPrevious;        // 前回の追加入力.
	DirectX::XMFLOAT2 m_ProbeMove;           // 再生する移動入力.

#if _DEBUG
	std::optional<DirectX::XMFLOAT2> m_DebugMoveOverride; // デバッグ用の移動軸.
#endif
};
