#pragma once

#include <DirectXMath.h>

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateBase.h"

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/11.
	* @brief     : 回避方向の決定と被弾判定の無効化を行う基底ステート.
	**********************************************************************************/

	class Dodge : public PlayerStateBase
	{
	public:
		explicit Dodge(Player* pOwner) noexcept;
		~Dodge() override = default;

		void Enter() override;
		void Exit() override;

	protected:
		DirectX::XMFLOAT2 m_InputVec    { 0.0f, 0.0f }; // 回避方向(XZ平面、正規化済み).
		float              m_Distance    = 25.0f; // 回避距離. 派生ステートで設定する.
		float              m_MaxTime     = 1.7f;  // 回避時間(秒). 派生ステートで設定する.
		float              m_CurrentTime = 0.0f;  // 回避開始からの経過時間(秒).
	};

} // namespace PlayerState
