#pragma once

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateBase.h"

namespace DirectX {
	struct XMFLOAT2;
	struct XMFLOAT3;
}

#if _DEBUG
class CameraBase;
#endif

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/10.
	* @brief     : プレイヤーの走りステート.
	* @pattern   : State.
	**********************************************************************************/

	class Run final : public PlayerStateBase
	{
	public:
		explicit Run(Player* pOwner) noexcept;
		~Run() override = default;

		void Enter() override;
		void Update() override;
		void LateUpdate() override;
		void Exit() noexcept override;

		// StateIDの設定.
		PlayerState::eID GetStateID() const noexcept override { return PlayerState::eID::Run; }

	private:
		// カメラ基準の入力から移動量を算出.
		void CalculateMoveVec();

		// 移動量に合わせて再生速度を更新.
		void UpdateAnimSpeed(const DirectX::XMFLOAT3& Move);

		// 再生速度の設定.
		void SetAnimSpeed(float Speed) noexcept;

#if _DEBUG
		// 手動設定が有効なら再生速度を設定.
		bool TryApplyManualAnimSpeed() noexcept;

		/**********************************************************
		* @brief     : 移動方向の診断ログを出力.
		* @param[in] : Camera   移動基準のカメラ.
		* @param[in] : ForwardZ カメラ前方ベクトルのZ成分.
		* @param[in] : Input    移動入力.
		* @param[in] : Move     ワールド移動量.
		**********************************************************/
		void LogMovement(const CameraBase& Camera, float ForwardZ,
			const DirectX::XMFLOAT2& Input, const DirectX::XMFLOAT3& Move);
#endif
	};

} // namespace PlayerState
