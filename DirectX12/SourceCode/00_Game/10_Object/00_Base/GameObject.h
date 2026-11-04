#pragma once

#include <DirectXMath.h>

#include "99_Utility/ECS/EntityTypes.h"
#include "99_Utility/Transform/Transform.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/10.
* @brief     : ゲーム内オブジェクトの具象基底クラス.
*            : ECS WorldのEntityへの非所有参照(Handle)を持てる.
*            : Entityの実体・寿命はWorldが所有するため二重管理しないこと.
**********************************************************************************/

class GameObject
{
public:
	GameObject() noexcept;
	virtual ~GameObject();

	GameObject(const GameObject&)            = delete;
	GameObject& operator=(const GameObject&) = delete;
	GameObject(GameObject&&)                 = delete;
	GameObject& operator=(GameObject&&)      = delete;

	virtual void Update();
	virtual void Draw();

	// 位置に移動量を加算.
	void AddPosition(const DirectX::XMFLOAT3& Delta) noexcept
	{
		m_Transform.Position.x += Delta.x;
		m_Transform.Position.y += Delta.y;
		m_Transform.Position.z += Delta.z;
	}

	/**********************************************************
	* @brief     : 目標方向へ最短経路で回転する.
	* @param[in] : TargetAngleDeg 目標Yaw角(度).
	* @param[in] : SpeedDegPerSec 回転速度(度/秒).
	*            : 非有限値や0以下の速度・経過時間では回転しない.
	**********************************************************/
	void RotateToTarget(float TargetAngleDeg, float SpeedDegPerSec) noexcept;

	// Transformの設定.
	const Transform& GetTransform() const noexcept { return m_Transform; }
	void SetTransform(const Transform& InTransform) noexcept { m_Transform = InTransform; }

	// 位置の設定.
	const DirectX::XMFLOAT3& GetPosition() const noexcept { return m_Transform.Position; }
	void SetPosition(const DirectX::XMFLOAT3& Position) noexcept { m_Transform.Position = Position; }

	// ECS Entityハンドルの設定.
	const ECS::Entity& GetEntityHandle() const noexcept { return m_Entity; }
	void SetEntityHandle(const ECS::Entity& Entity) noexcept { m_Entity = Entity; }

protected:
	Transform    m_Transform;              // 位置・回転・スケール.
	ECS::Entity  m_Entity;                 // ECS Entityハンドル(非所有、初期状態は無効).
};
