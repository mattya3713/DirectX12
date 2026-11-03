#pragma once

#include <memory>

#include "00_Game/10_Object/00_Base/GameObject.h"
#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"

class MmdlActor;
class MmdlRenderer;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/11/02.
* @brief     : ボスが投げる雪玉の移動と接触を管理する.
**********************************************************************************/
class LegacySnowball final : public GameObject
{
public:
	enum class Phase { Inactive, Flight, Returning, Falling, Breaking, Fading };

public:
	explicit LegacySnowball(MmdlRenderer& Renderer);
	~LegacySnowball() override;

	/**********************************************************
	* @brief     : 雪玉を発射する.
	* @param[in] : Spawn  発射位置.
	* @param[in] : Target 目標位置.
	* @return    : bool 発射できた場合はtrue.
	**********************************************************/
	bool Launch(const DirectX::XMFLOAT3& Spawn, const DirectX::XMFLOAT3& Target);
	// 飛翔中の雪玉を反射する.
	bool TryReflect() noexcept;
	void Cancel() noexcept;
	void Update() override;
	void Draw() override;

	// 有効状態の設定.
	bool IsActive() const noexcept { return m_Phase != Phase::Inactive; }
	// 破損状態の設定.
	bool IsBroken() const noexcept { return m_IsBroken; }
	// 状態の設定.
	Phase GetPhase() const noexcept { return m_Phase; }
	// 不透明度の設定.
	float GetOpacity() const noexcept { return m_Opacity; }
	// 経過時間の設定.
	float GetElapsed() const noexcept { return m_Elapsed; }
	// 発射位置の設定.
	const DirectX::XMFLOAT3& GetSpawn() const noexcept { return m_Spawn; }
	// 目標位置の設定.
	const DirectX::XMFLOAT3& GetTarget() const noexcept { return m_Target; }
	// 反射位置の設定.
	const DirectX::XMFLOAT3& GetReturnFrom() const noexcept { return m_ReturnFrom; }
	// 攻撃判定の設定.
	const CapsuleCollider& GetAttackCollider() const noexcept { return m_AttackCollider; }

private:
	// 破損状態へ移行する.
	void BeginBreak();
	// 接触を確認する.
	bool ProcessContacts();
	// モデルの表示を更新する.
	void UpdateVisual();

private:
	// 発射や接触の途中でGPU資源を解放しない.
	std::unique_ptr<MmdlActor> m_upNormal; // 通常モデル.
	std::unique_ptr<MmdlActor> m_upBroken; // 破損モデル.
	CapsuleCollider m_AttackCollider; // 攻撃判定.
	Phase m_Phase;                    // 現在の状態.
	DirectX::XMFLOAT3 m_Spawn;      // 発射位置.
	DirectX::XMFLOAT3 m_Target;     // 目標位置.
	DirectX::XMFLOAT3 m_ReturnFrom; // 反射位置.
	float m_Elapsed;       // 状態の経過時間(秒).
	float m_VisualElapsed; // 破損演出の経過時間(秒).
	float m_BreakDuration; // 破損モーションの長さ(秒).
	float m_Opacity;       // 不透明度.
	bool m_IsBroken;       // 破損モデルを使用中.
	bool m_LandingReached; // 着地済み.
};
