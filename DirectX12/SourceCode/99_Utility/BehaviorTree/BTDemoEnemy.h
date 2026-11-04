#pragma once

#include <cstdint>
#include <memory>

#include <DirectXMath.h>

#include "99_Utility/BehaviorTree/NodeStatus.h"

class NodeBase;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : Behavior Treeで索敵・追跡・攻撃を試すデモAI.
* @pattern   : Behavior Tree.
**********************************************************************************/
class BTDemoEnemy final
{
public:
	enum class ePhase : uint8_t
	{
		Idle   = 0, // 待機.
		Chase  = 1, // 追跡.
		Attack = 2, // 攻撃.
		_MAX   = 3, // 行動フェーズの数.
	};

public:
	BTDemoEnemy();
	~BTDemoEnemy() noexcept;

	BTDemoEnemy(const BTDemoEnemy&) = delete;
	BTDemoEnemy& operator=(const BTDemoEnemy&) = delete;
	BTDemoEnemy(BTDemoEnemy&&) = delete;
	BTDemoEnemy& operator=(BTDemoEnemy&&) = delete;

	// 指定秒数だけツリーを進める.
	void Update(float DeltaTime);

	// ターゲット位置の設定.
	void SetTargetPos(const DirectX::XMFLOAT3& TargetPos) noexcept { m_TargetPos = TargetPos; }

	// 自身の位置の設定.
	const DirectX::XMFLOAT3& GetPosition() const noexcept { return m_Position; }

	// 現在フェーズの設定.
	ePhase GetPhase() const noexcept { return m_Phase; }

	// 攻撃有効期間の設定.
	bool IsAttackActiveWindow() const noexcept;

private:
	// 攻撃・追跡・待機の順にツリーを構築.
	void BuildTree();

	// 待機して再評価へ進む.
	NodeStatus TickIdle() noexcept;

	// 旋回・前進して再評価へ進む.
	NodeStatus TickChase() noexcept;

	// 攻撃終了までRunningを返す.
	NodeStatus TickAttack() noexcept;

	// ターゲットが攻撃範囲内かを評価.
	NodeStatus CondInAttackRange() noexcept;

	// 索敵範囲・ロスト範囲から追跡を評価.
	NodeStatus CondCanChase() noexcept;

	// ターゲットまでのXZ距離の2乗を算出.
	float DistanceSqToTargetXZ() const noexcept;

	// ターゲットへの角度を算出(度、0度は+Z).
	float AngleToTargetDeg() const noexcept;

	/**********************************************************
	* @brief     : 最短方向へ旋回する.
	* @param[in] : TargetAngleDeg 目標角度(度).
	* @param[in] : SpeedDegPerSec 旋回速度(度/秒).
	**********************************************************/
	void RotateToTarget(float TargetAngleDeg, float SpeedDegPerSec) noexcept;

	// フェーズを切り替えてログ出力.
	void ChangePhase(ePhase NextPhase) noexcept;

private:
	std::unique_ptr<NodeBase> m_upRoot; // 所有するBTルート.

	DirectX::XMFLOAT3 m_Position;  // 自身の位置.
	DirectX::XMFLOAT3 m_TargetPos; // ターゲットの位置.

	float  m_YawRad;        // 向き(ラジアン).
	float  m_DeltaTime;     // 更新の経過秒数.
	float  m_AttackElapsed; // 攻撃の経過秒数.
	ePhase m_Phase;         // 現在フェーズ.
};
