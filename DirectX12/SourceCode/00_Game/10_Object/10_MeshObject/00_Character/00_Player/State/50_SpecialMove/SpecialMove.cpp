#include "SpecialMove.h"

#include <cmath>

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/10_Object/10_MeshObject/00_Character/00_Player/Player.h"

namespace {
	// 初撃ステートの終了時刻(秒).
	constexpr float ATTACK_TOTAL_TIME = 3.6f;

	// 必殺技の初撃威力. 通常攻撃の設定とは分ける.
	constexpr float FINISHER_CONTACT_AMOUNT = 25.0f;
	// 双剣を開く振りから右剣の振り抜きまで(秒). 構えと戻しには当てない.
	constexpr float CONTACT_START = 0.7f;
	constexpr float CONTACT_END = 1.6f;
}

namespace PlayerState {

	// 初期化.
	SpecialMove::SpecialMove(Player* pOwner) noexcept
		: PlayerStateBase	( pOwner )
		, m_ElapsedTime		{ 0.0f }
		, m_PreviousClipTime	{ 0.0f }
		, m_CurrentClipTime	{ 0.0f }
		, m_TraceFrameDelta	{ 0.0f }
		, m_TraceFrameStart	{}
		, m_ContactWindows	{}
		, m_AnimationClip	{ "dual_sword_ue_special_combo5_fk_v1" }
	{
	}

	// 初撃モーションと判定区間の準備.
	void SpecialMove::Enter()
	{
		m_ElapsedTime = 0.0f;
		m_PreviousClipTime = m_CurrentClipTime = m_TraceFrameDelta = 0.0f;
		m_TraceFrameStart = GetPlayer()->GetTransform();
		m_ContactWindows = { ColliderWindow{CONTACT_START, CONTACT_END - CONTACT_START} };
		ApplyNamedClip(m_AnimationClip.c_str());
		GetPlayer()->SetAnimPlaybackSpeed(1.0f);
		GetPlayer()->SetAnimationLooping(false);
		GetPlayer()->SkipNextAnimationAdvance();

		// 直前の通常攻撃に依存せず初撃が通るよう、威力をここで初期化する.
		GetPlayer()->SetAttackAmount(FINISHER_CONTACT_AMOUNT);
		GetPlayer()->SetAttackColliderActive(false);
	}

	// 初撃の進行時間と終了条件を更新.
	void SpecialMove::Update()
	{
		Player* p_player = GetPlayer();
		m_TraceFrameDelta = GameTime::GetDeltaTime();
		m_TraceFrameStart = p_player->GetTransform();
		p_player->ClearAttackTrace();
		m_PreviousClipTime = p_player->GetCurrentAnimationSeconds();
		m_CurrentClipTime = m_PreviousClipTime + m_TraceFrameDelta * p_player->GetAnimPlaybackSpeed();
		m_ElapsedTime += m_TraceFrameDelta;

		const bool crosses_contact = m_CurrentClipTime > m_PreviousClipTime &&
			m_CurrentClipTime >= CONTACT_START && m_PreviousClipTime < CONTACT_END;
		// 大きいdtでも、通過した振りを衝突処理へ渡す前に消さない.
		if (m_ElapsedTime >= ATTACK_TOTAL_TIME && !crosses_contact)
		{
			p_player->ChangeState(PlayerState::eID::Idle);
		}
	}

	// 移動後の姿勢から両剣の軌跡を登録.
	void SpecialMove::LateUpdate()
	{
		PlayerStateBase::LateUpdate();
		Player* p_player = GetPlayer();
		std::array<SwordTraceTimeSample, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> times{};
		std::array<CapsuleCollider::SegmentSample, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> right{}, left{};
		size_t count = 0;
		if (!std::isfinite(m_TraceFrameDelta) || m_TraceFrameDelta <= 0.0f ||
			!BuildSwordTraceTimeSamples(m_ContactWindows, m_PreviousClipTime, m_CurrentClipTime, 1.0f, times, count) || count == 0)
		{
			p_player->SetAttackColliderActive(false);
			return;
		}
		// 一振りの途中を補間しても、同じ攻撃IDを使う.
		ColliderWindow& window = m_ContactWindows.front();
		if (window.ActivationId == 0) { window.ActivationId = p_player->BeginPlayerSwordTraceWindow(); }
		const Transform end_pose = p_player->GetTransform();
		const float yaw_delta = std::remainder(end_pose.Rotation.y - m_TraceFrameStart.Rotation.y, DirectX::XM_2PI);
		for (size_t index = 0; index < count; ++index)
		{
			const float fraction = times[index].FrameFraction;
			Transform pose = end_pose;
			pose.Position = {m_TraceFrameStart.Position.x + (end_pose.Position.x - m_TraceFrameStart.Position.x) * fraction,
				m_TraceFrameStart.Position.y + (end_pose.Position.y - m_TraceFrameStart.Position.y) * fraction,
				m_TraceFrameStart.Position.z + (end_pose.Position.z - m_TraceFrameStart.Position.z) * fraction};
			pose.Rotation.y = m_TraceFrameStart.Rotation.y + yaw_delta * fraction;
			if (!p_player->TrySamplePlayerSwordTraceSegment(m_AnimationClip, times[index].StateSeconds,
				m_TraceFrameDelta * fraction, pose, fraction, right[index], left[index]))
			{
				p_player->SetAttackColliderActive(false);
				return;
			}
			right[index].SourceActivationId = left[index].SourceActivationId = window.ActivationId;
		}
		p_player->QueuePlayerSwordTrace({right.data(), count}, {left.data(), count});
	}

	// 初撃判定と再生速度を戻す.
	void SpecialMove::Exit()
	{
		GetPlayer()->SetAttackColliderActive(false);
		GetPlayer()->SetAnimPlaybackSpeed(1.0f);
	}

} // namespace PlayerState
