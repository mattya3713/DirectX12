#pragma once

#include <string>
#include <vector>
#include <algorithm>
#include <array>
#include <cmath>
#include <span>

#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/State/PlayerStateBase.h"
#include "ComboInputBuffer.h"
#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"
#include "99_Utility/Transform/Transform.h"

namespace PlayerState {

	// 攻撃判定を有効にする時間帯(Enterからの経過時間(秒)基準).
	struct ColliderWindow
	{
		float Start    = 0.0f;
		float Duration = 0.1f;
		bool  IsAct    = false; // 現在有効化中か.
		bool  IsEnd    = false; // 有効→無効を1度終えたか.
		std::uint32_t ActivationId = 0;
	};

	struct SwordTraceTimeSample
	{
		size_t WindowIndex = 0;
		float StateSeconds = 0.0f;
		float FrameFraction = 0.0f;
	};

	inline bool BuildSwordTraceTimeSamples(std::span<const ColliderWindow> Windows, float Previous, float Current,
		float AnimationSpeed, std::span<SwordTraceTimeSample> Out, size_t& OutCount) noexcept
	{
		OutCount = 0;
		if (!std::isfinite(Previous) || !std::isfinite(Current) || Previous < 0.0f || Current < Previous ||
			!std::isfinite(AnimationSpeed) || AnimationSpeed <= 0.0f) { return false; }
		if (Previous == Current) { return true; }
		const size_t capacity = (std::min)(Out.size(), CapsuleCollider::MaximumTraceSamples);
		size_t window_count = 0, needed = 0;
		float total_span = 0.0f, previous_end = 0.0f;
		for (const ColliderWindow& window : Windows)
		{
			const float end = window.Start + window.Duration;
			if (!std::isfinite(window.Start) || !std::isfinite(window.Duration) || !std::isfinite(end) ||
				window.Start < previous_end || window.Duration <= 0.0f) { return false; }
			previous_end = end;
			if (Current < window.Start || Previous >= end) { continue; }
			const float first = (std::max)(Previous, window.Start);
			const float last = (std::min)(Current, std::nextafter(end, window.Start));
			const float span = (last - first) * AnimationSpeed;
			if (!std::isfinite(span) || span < 0.0f) { return false; }
			++window_count; total_span += span;
			const float intervals = std::ceil(span * 240.0f);
			needed = (std::min)(capacity + 1, needed + 1 + (intervals > static_cast<float>(capacity) ? capacity + 1 : static_cast<size_t>(intervals)));
		}
		if (window_count == 0) { return true; }
		if (window_count > capacity / 2 || !std::isfinite(total_span)) { return false; }
		for (size_t index = 0; index < Windows.size(); ++index)
		{
			const ColliderWindow& window = Windows[index];
			const float end = window.Start + window.Duration;
			if (Current < window.Start || Previous >= end) { continue; }
			const float first = (std::max)(Previous, window.Start);
			const float last = (std::min)(Current, std::nextafter(end, window.Start));
			const float span = (last - first) * AnimationSpeed;
			const size_t intervals = needed <= capacity ? static_cast<size_t>(std::ceil(span * 240.0f)) :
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
	**********************************************************************************/

	class Combat : public PlayerStateBase
	{
	public:
		explicit Combat(Player* pOwner) noexcept;
		~Combat() override = default;

		void Enter() override;
		void Update() override;
		void Exit() override;

		// 突進移動(攻撃中に方向へ距離を詰める. コンボフロー用).
		void LateUpdate() override;

		// 次のステートを使うJSON設定ファイルのパス(派生クラスで上書き. 空文字なら読み込まない).
		virtual std::string GetSettingsFileName() const { return {}; }

#if _DEBUG
		float GetDebugPreviousTime() const noexcept { return m_PreviousTime; }
		float GetDebugCurrentTime() const noexcept { return m_CurrentTime; }
		float GetDebugAnimationSpeed() const noexcept { return m_AnimationSpeed; }
		const std::string& GetDebugAnimationClip() const noexcept { return m_AnimationClip; }
		std::span<const ColliderWindow> GetDebugColliderWindows() const noexcept { return m_ColliderWindows; }
#endif

	protected:
		void ApplyNamedAttackClip(const char* ClipName) const;
		// JSON設定ファイルから攻撃パラメータ・ColliderWindowsを読み込む.
		void LoadSettings();

		// 攻撃ウィンドウを追加する.
		void AddColliderWindow(float Start, float Duration);

		// 経過時間に応じて攻撃判定をON/OFFを切り替える.
		void ProcessColliderWindows();
		void QueueSwordTrace();

		// 判定を出したフレームを残すため、入力受付と遷移を分ける.
		bool UpdateComboInput();
		void UpdateComboTransition(PlayerState::eID NextState);

		// 攻撃中の防御入力(回避/パリィ)を受け付けて遷移する. 切り替えたらtrue.
		bool TryCancelToDefense();

		// コンボ数に応じたアニメーション再生速度を適用する(勢い制. 上限付き).
		void ApplyComboSpeedToAnimation();

		// 突進方向を確定する(AllowInputRedirect=trueなら移動入力を優先、無ければターゲット方向).
		void DecideRushDirection(bool AllowInputRedirect);

		// 突進移動(LateUpdateから呼ぶ. 攻撃時間全体でRushDistance分だけ詰める).
		void ProcessRushMovement();
		float LimitRushStep(float Step) const;

	protected:
		float m_MinComboTransTime = 0.0f; // 以降でないとコンボ入力を受け付けない.
		float m_ComboStartTime    = 0.0f; // コンボ入力の受付開始時刻.
		float m_ComboEndTime      = 1.0f; // このステートの終了時刻(コンボ入力が間に合わなければIdleへ).
		float m_CurrentTime       = 0.0f; // 設定クリップは経過時間、それ以外はクリップ秒.
		float m_PreviousTime = 0.0f;
		float m_TraceFrameDelta = 0.0f;
		Transform m_TraceFrameStart{};
		bool  m_IsComboAccepted   = false; // コンボ入力(次の攻撃ボタン)を受け付け済みか.
		bool  m_IsColliderWindowJustStarted = false;
		ComboInputBuffer m_ComboInputBuffer;
		std::string m_AnimationClip;
		float m_AnimationSpeed = 0.0f;

		std::vector<ColliderWindow> m_ColliderWindows;

		DirectX::XMFLOAT3 m_RushDirection{ 0.0f, 0.0f, 1.0f }; // 突進方向(Enter時に確定).
		bool              m_IsRushEnabled = false;             // 突進有効フラグ(攻撃系のみtrue).
		bool              m_IsTargetRush = false;
		float             m_RushTotalDistance = 0.0f;          // Enter時の突進距離.
		float             m_RushAppliedDistance = 0.0f;        // 前寄せ用の適用済み累積.
		float             m_RushPhaseRatio = 1.0f;             // Enter時の前寄せ割合.
	};

} // namespace PlayerState
