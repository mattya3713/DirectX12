#include "BTDemoEnemy.h"

#include <cmath>
#include <cstdio>

#ifdef _WIN32
#include <windows.h>
#endif

#include "99_Utility/BehaviorTree/NodeBase.h"
#include "99_Utility/BehaviorTree/ActionNode.h"
#include "99_Utility/BehaviorTree/RootNode.h"
#include "99_Utility/BehaviorTree/SelectorNode.h"
#include "99_Utility/BehaviorTree/SequenceNode.h"

namespace {
	constexpr float MOVE_SPEED           = 4.0f;   // 追跡速度(単位/秒).
	constexpr float AGGRO_RANGE          = 10.0f;  // 索敵範囲.
	constexpr float ATTACK_RANGE         = 2.5f;   // 攻撃範囲.
	constexpr float LOSE_RANGE           = 20.0f;  // 追跡を諦める範囲.
	constexpr float CHASE_ROTATE_SPEED   = 360.0f; // 追跡時の旋回速度(度/秒).
	constexpr float ATTACK_WINDUP_TIME   = 0.4f;   // 予備動作の秒数.
	constexpr float ATTACK_ACTIVE_TIME   = 0.2f;   // 攻撃有効期間の秒数.
	constexpr float ATTACK_RECOVERY_TIME = 0.5f;   // 硬直の秒数.
	constexpr float ATTACK_TOTAL_TIME    = ATTACK_WINDUP_TIME + ATTACK_ACTIVE_TIME + ATTACK_RECOVERY_TIME; // 攻撃全体の秒数.
	constexpr float ATTACK_ROTATE_SPEED  = 720.0f; // 攻撃時の旋回速度(度/秒).

	// フェーズ切替をログ出力.
	void OutputPhaseLog(const char* From, const char* To) noexcept
	{
		char text[96]{};
		std::snprintf(text, sizeof(text), "[BTDemoEnemy] Phase: %s -> %s\n", From, To);

#ifdef _WIN32
		OutputDebugStringA(text);
#else
		std::printf("%s", text);
#endif
	}

	// フェーズ名の取得(ログ用).
	const char* PhaseName(BTDemoEnemy::ePhase Phase) noexcept
	{
		switch (Phase)
		{
		case BTDemoEnemy::ePhase::Chase:  return "Chase";
		case BTDemoEnemy::ePhase::Attack: return "Attack";
		default: break;
		}

		return "Idle";
	}

}

// 初期化.
BTDemoEnemy::BTDemoEnemy()
	: m_upRoot			{ }
	, m_Position		{ 0.0f, 0.0f, 0.0f }
	, m_TargetPos		{ 0.0f, 0.0f, 0.0f }
	, m_YawRad			{ 0.0f }
	, m_DeltaTime		{ 0.0f }
	, m_AttackElapsed	{ 0.0f }
	, m_Phase			{ ePhase::Idle }
{
	BuildTree();
}

// 終了.
BTDemoEnemy::~BTDemoEnemy() noexcept = default;

// ツリーの更新.
void BTDemoEnemy::Update(float DeltaTime)
{
	m_DeltaTime = DeltaTime;

	m_upRoot->Tick();
}

// 攻撃有効期間か.
bool BTDemoEnemy::IsAttackActiveWindow() const noexcept
{
	return m_AttackElapsed >= ATTACK_WINDUP_TIME && m_AttackElapsed < ATTACK_WINDUP_TIME + ATTACK_ACTIVE_TIME;
}

// ツリーの構築.
void BTDemoEnemy::BuildTree()
{
	m_upRoot = std::make_unique<RootNode>();

	// 攻撃・追跡・待機の順に評価する.
	RootNode& root{ *static_cast<RootNode*>(m_upRoot.get()) };

	SelectorNode& selector{ root.AddChild<SelectorNode>() };

	// 攻撃中はRunningで再開位置を保つため、範囲外でも中断しない.
	SequenceNode& seq_attack{ selector.AddChild<SequenceNode>() };
	seq_attack.AddChild<ActionNode>([this] { return CondInAttackRange(); });
	seq_attack.AddChild<ActionNode>([this] { return TickAttack(); });

	// 追跡は毎回完了させ、次の更新で攻撃範囲を再評価する.
	SequenceNode& seq_chase{ selector.AddChild<SequenceNode>() };
	seq_chase.AddChild<ActionNode>([this] { return CondCanChase(); });
	seq_chase.AddChild<ActionNode>([this] { return TickChase(); });

	// 条件に当てはまらなければ待機.
	selector.AddChild<ActionNode>([this] { return TickIdle(); });
}

// 待機の評価.
NodeStatus BTDemoEnemy::TickIdle() noexcept
{
	ChangePhase(ePhase::Idle);

	return NodeStatus::Success;
}

// 追跡の評価.
NodeStatus BTDemoEnemy::TickChase() noexcept
{
	ChangePhase(ePhase::Chase);

	RotateToTarget(AngleToTargetDeg(), CHASE_ROTATE_SPEED);

	// 向いている方向へ前進.
	const float speed_and_delta{ MOVE_SPEED * m_DeltaTime };
	m_Position.x += std::sinf(m_YawRad) * speed_and_delta;
	m_Position.z += std::cosf(m_YawRad) * speed_and_delta;

	return NodeStatus::Success;
}

// 攻撃の評価.
NodeStatus BTDemoEnemy::TickAttack() noexcept
{
	if (m_Phase != ePhase::Attack)
	{
		ChangePhase(ePhase::Attack);

		m_AttackElapsed = 0.0f;
	}

	m_AttackElapsed += m_DeltaTime;

	RotateToTarget(AngleToTargetDeg(), ATTACK_ROTATE_SPEED);

	// 攻撃終了後、ロスト範囲内なら追跡、範囲外なら待機へ戻る.
	if (m_AttackElapsed >= ATTACK_TOTAL_TIME)
	{
		ChangePhase(DistanceSqToTargetXZ() <= LOSE_RANGE * LOSE_RANGE ? ePhase::Chase : ePhase::Idle);

		return NodeStatus::Success;
	}

	return NodeStatus::Running;
}

// 攻撃範囲の評価.
NodeStatus BTDemoEnemy::CondInAttackRange() noexcept
{
	return DistanceSqToTargetXZ() <= ATTACK_RANGE * ATTACK_RANGE ? NodeStatus::Success : NodeStatus::Failure;
}

// 追跡範囲の評価.
NodeStatus BTDemoEnemy::CondCanChase() noexcept
{
	// 追跡中だけロスト範囲まで追い、それ以外は索敵範囲で判断する.
	const float distance_sq{ DistanceSqToTargetXZ() };

	if (distance_sq <= AGGRO_RANGE * AGGRO_RANGE) { return NodeStatus::Success; }
	if (m_Phase == ePhase::Chase && distance_sq <= LOSE_RANGE * LOSE_RANGE) { return NodeStatus::Success; }

	return NodeStatus::Failure;
}

// XZ距離の2乗を算出.
float BTDemoEnemy::DistanceSqToTargetXZ() const noexcept
{
	const float dx{ m_TargetPos.x - m_Position.x };
	const float dz{ m_TargetPos.z - m_Position.z };

	return dx * dx + dz * dz;
}

// ターゲットへの角度を算出.
float BTDemoEnemy::AngleToTargetDeg() const noexcept
{
	const float dx{ m_TargetPos.x - m_Position.x };
	const float dz{ m_TargetPos.z - m_Position.z };

	// +Zを0度として角度を求める.
	return std::atan2f(dx, dz) * (180.0f / DirectX::XM_PI);
}

// 最短方向への旋回.
void BTDemoEnemy::RotateToTarget(float TargetAngleDeg, float SpeedDegPerSec) noexcept
{
	const float target_rad{ DirectX::XMConvertToRadians(TargetAngleDeg) };

	// 角度差を[-π, π]へ収める.
	float diff_rad{ std::fmodf(target_rad - m_YawRad + DirectX::XM_PI, DirectX::XM_2PI) };
	if (diff_rad < 0.0f) { diff_rad += DirectX::XM_2PI; }
	diff_rad -= DirectX::XM_PI;

	const float max_step_rad{ DirectX::XMConvertToRadians(SpeedDegPerSec) * m_DeltaTime };

	if (std::fabs(diff_rad) <= max_step_rad) {
		m_YawRad = target_rad;
	}
	else {
		m_YawRad += (diff_rad > 0.0f ? max_step_rad : -max_step_rad);
	}
}

// フェーズの切替.
void BTDemoEnemy::ChangePhase(ePhase NextPhase) noexcept
{
	if (m_Phase == NextPhase) { return; }

	OutputPhaseLog(PhaseName(m_Phase), PhaseName(NextPhase));

	m_Phase = NextPhase;
}
