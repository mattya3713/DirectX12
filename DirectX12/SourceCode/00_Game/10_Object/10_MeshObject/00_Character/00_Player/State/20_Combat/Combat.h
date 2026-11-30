#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/ActionTimelineSettings.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateBase.h"
#include "ComboInputBuffer.h"
#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"
#include "99_Utility/Transform/Transform.h"

namespace PlayerState {

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/11.
	* @brief     : 攻撃判定を有効にする時間帯.
	**********************************************************************************/
	struct ColliderWindow
	{
		float Start    = 0.0f; // ステート開始からの経過時間(秒).
		float Duration = 0.1f; // 判定の持続時間(秒).
		bool  IsAct    = false; // 現在有効化中か.
		bool  IsEnd    = false; // 有効→無効を1度終えたか.
		std::uint32_t ActivationId = 0; // 判定窓を識別する番号.
	};

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 攻撃判定の軌跡を取得する時刻.
	**********************************************************************************/
	struct SwordTraceTimeSample
	{
		size_t WindowIndex   = 0;    // 対応する判定窓.
		float  StateSeconds  = 0.0f; // ステート開始からの経過時間(秒).
		float  FrameFraction = 0.0f; // 現在フレーム内の位置(0〜1).
	};

	/**********************************************************
	* @brief     : 判定窓と交差する軌跡の取得時刻を作成.
	* @param[in] : Windows        時間順の判定窓.
	* @param[in] : Previous       前回のステート経過時間(秒).
	* @param[in] : Current        今回のステート経過時間(秒).
	* @param[in] : AnimationSpeed アニメーションの再生倍率.
	* @param[out]: Out            取得時刻の出力先.
	* @param[out]: OutCount       出力した時刻の数.
	* @return    : bool           処理できた場合true.
	**********************************************************/
	inline bool BuildSwordTraceTimeSamples(std::span<const ColliderWindow> Windows, float Previous, float Current,
		float AnimationSpeed, std::span<SwordTraceTimeSample> Out, size_t& OutCount) noexcept
	{
		OutCount = 0;
		if (!std::isfinite(Previous) || !std::isfinite(Current) || Previous < 0.0f || Current < Previous ||
			!std::isfinite(AnimationSpeed) || AnimationSpeed <= 0.0f) { return false; }
		if (Previous == Current) { return true; }
		// 1秒あたりの軌跡サンプル数.
		constexpr float TRACE_SAMPLES_PER_SECOND{ 240.0f };
		// 判定窓と今回フレームの重なり範囲を求める.
		const auto overlap_range = [Previous, Current](const ColliderWindow& Window, float& OutFirst, float& OutLast) noexcept
		{
			OutFirst = (std::max)(Previous, Window.Start);
			OutLast = (std::min)(Current, std::nextafter(Window.Start + Window.Duration, Window.Start));
		};
		// 判定窓ごとの必要数を求め、出力容量を確認.
		const size_t capacity = (std::min)(Out.size(), CapsuleCollider::MAXIMUM_TRACE_SAMPLES);
		size_t window_count{ 0 };    // 出力対象の窓の数.
		size_t needed{ 0 };          // 必要な時刻の数. 容量超過は容量+1で飽和させる.
		float total_span{ 0.0f };    // 出力対象の窓の合計時間(秒、再生倍率適用済み).
		float previous_end{ 0.0f };  // 直前の窓の終了時刻(秒).
		for (const ColliderWindow& window : Windows)
		{
			const float end = window.Start + window.Duration;
			if (!std::isfinite(window.Start) || !std::isfinite(window.Duration) || !std::isfinite(end) ||
				window.Start < previous_end || window.Duration <= 0.0f) { return false; }
			previous_end = end;
			if (Current < window.Start || Previous >= end) { continue; }
			float first{ 0.0f }, last{ 0.0f };
			overlap_range(window, first, last);
			const float span = (last - first) * AnimationSpeed;
			if (!std::isfinite(span) || span < 0.0f) { return false; }
			++window_count;
			total_span += span;
			// 容量を超えた必要数はそれ以上増やしても判別できないため、容量+1で打ち止めにする.
			const float intervals = std::ceil(span * TRACE_SAMPLES_PER_SECOND);
			needed = (std::min)(capacity + 1,
				needed + 1 + (intervals > static_cast<float>(capacity) ? capacity + 1 : static_cast<size_t>(intervals)));
		}
		if (window_count == 0) { return true; }
		// 窓が多すぎると分割の余裕がないため、容量の半分までに制限する.
		if (window_count > capacity / 2 || !std::isfinite(total_span)) { return false; }
		// 容量に応じて窓ごとの時刻を分割.
		for (size_t index = 0; index < Windows.size(); ++index)
		{
			const ColliderWindow& window = Windows[index];
			const float end = window.Start + window.Duration;
			if (Current < window.Start || Previous >= end) { continue; }
			float first{ 0.0f }, last{ 0.0f };
			overlap_range(window, first, last);
			const float span = (last - first) * AnimationSpeed;
			// 容量に収まるときは窓ごとの密度、収まらないときは合計時間への割合で分割数を決める.
			const size_t intervals = needed <= capacity ? static_cast<size_t>(std::ceil(span * TRACE_SAMPLES_PER_SECOND)) :
				1 + static_cast<size_t>(static_cast<float>(capacity - 2 * window_count) * (span / total_span));
			if (OutCount + intervals + 1 > capacity) { OutCount = 0; return false; }
			for (size_t step = 0; step <= intervals; ++step)
			{
				const float u = intervals ? static_cast<float>(step) / static_cast<float>(intervals) : 0.0f;
				const float seconds = std::clamp(first + (last - first) * u, first, last);
				Out[OutCount++] = {index, seconds, std::clamp((seconds - Previous) / (Current - Previous), 0.0f, 1.0f)};
			}
		}
		return true;
	}

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/08/11.
	* @brief     : 通常コンボの入力・判定窓・踏み込みを管理する.
	* @pattern   : State.
	**********************************************************************************/
	class Combat : public PlayerStateBase
	{
	public:
		explicit Combat(Player* pOwner) noexcept;
		~Combat() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;
		void LateUpdate() override;

		// 設定ファイル名の設定. 空文字なら読み込まない.
		virtual std::string GetSettingsFileName() const { return {}; }

#if _DEBUG
		// 前フレームの攻撃時刻の設定.
		float GetDebugPreviousTime() const noexcept { return m_PreviousTime; }

		// 現在の攻撃時刻の設定.
		float GetDebugCurrentTime() const noexcept { return m_CurrentTime; }

		// 攻撃の再生速度の設定.
		float GetDebugAnimationSpeed() const noexcept { return m_AnimationSpeed; }

		// 攻撃クリップ名の設定.
		const std::string& GetDebugAnimationClip() const noexcept { return m_AnimationClip; }

		// 攻撃判定区間の設定.
		std::span<const ColliderWindow> GetDebugColliderWindows() const noexcept { return m_ColliderWindows; }
#endif

	protected:
		// 名前を指定して攻撃モーションを再生.
		void ApplyNamedAttackClip(const char* ClipName) const;

		// 設定ファイルから攻撃時刻と判定区間を読み込む.
		void LoadSettings();

		/**********************************************************
		* @brief     : 攻撃判定の区間を追加.
		* @param[in] : Start    ステート開始からの秒数.
		* @param[in] : Duration 有効時間(秒).
		**********************************************************/
		void AddColliderWindow(float Start, float Duration);

		// 攻撃時刻に合わせて判定区間を更新.
		void ProcessColliderWindows();

		// 両剣の軌跡を判定へ登録.
		void QueueSwordTrace();

		// コンボ入力を受け付け、判定を出したフレーム以外なら遷移を許可.
		bool UpdateComboInput();

		// 入力受付と攻撃終了に応じて遷移.
		void UpdateComboTransition(PlayerState::eID NextState);

		// 防御入力を確認してから遷移を更新.
		void UpdateComboWithDefense(PlayerState::eID NextState);

		// 回避・パリィへ切り替えたらtrueを返す.
		bool TryCancelToDefense();

		// コンボ数に応じた再生速度を適用.
		void ApplyComboSpeedToAnimation();

		// 入力方向への変更を許すか指定して、突進方向を確定.
		void DecideRushDirection(bool AllowInputRedirect);

		// 攻撃の進行に合わせて突進.
		void ProcessRushMovement();

		// 相手との距離に収まる移動量を返す.
		float LimitRushStep(float Step) const;

	protected:
		float m_MinComboTransTime; // 次段へ遷移できる時刻(秒).
		float m_ComboStartTime;    // コンボ入力の受付開始時刻(秒).
		float m_ComboEndTime;      // 攻撃の終了時刻(秒).
		float m_CurrentTime;       // 攻撃時刻(秒、設定なしならクリップ時刻).
		float m_PreviousTime;      // 前フレームの攻撃時刻(秒).
		float m_TraceFrameDelta;   // 軌跡を補間するフレームの経過時間(秒).

		Transform m_TraceFrameStart; // 軌跡を補間する開始姿勢.

		bool m_IsComboAccepted;             // 次段の入力を受付済みか.
		bool m_IsColliderWindowJustStarted; // 今フレームに処理すべき剣の軌跡があるか.

		ComboInputBuffer m_ComboInputBuffer; // 次段の先行入力.
		std::string m_AnimationClip;                     // 設定された攻撃クリップ名.
		float m_AnimationSpeed;                          // 設定された基準再生速度.
		float m_EntryBlend;                              // 全身ブレンドの上書き. 負値なら従来設定.
		ActionTimelineSettings::SwordConfig m_SwordConfig; // 左右の剣判定の位置・半径調整.

		std::vector<ColliderWindow> m_ColliderWindows; // 攻撃判定の区間.

		DirectX::XMFLOAT3 m_RushDirection; // 突進方向.

		bool m_IsRushEnabled; // 突進するか.
		bool m_IsTargetRush;  // 相手との接触位置まで突進するか.

		float m_RushTotalDistance;   // 今回の突進距離.
		float m_RushAppliedDistance; // 処理済みの累積距離. 相手に止められた分も含む.
		float m_RushPhaseRatio;      // 攻撃時間に対する踏み込み区間の割合.
		bool m_HasRushDistanceOverride; // 個別設定した踏み込み距離で上限を付ける.

	private:
		// 設定された攻撃クリップと再生速度が有効か.
		bool HasConfiguredAttack() const noexcept
		{
			return !m_AnimationClip.empty() && std::isfinite(m_AnimationSpeed) && m_AnimationSpeed > 0.0f;
		}
	};

} // namespace PlayerState
