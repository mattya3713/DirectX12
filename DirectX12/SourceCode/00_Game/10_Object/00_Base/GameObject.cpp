#include "GameObject.h"

#include <cmath>

#include "00_Game/00_GameLoop/Time/GameTime.h"

// 初期化.
GameObject::GameObject() noexcept
	: m_Transform { }
	, m_Entity    { }
{
}

// 終了.
GameObject::~GameObject() = default;

// 更新.
void GameObject::Update()
{
	// 既定では何もしない. 派生クラスでオーバーライドする.
}

// 描画.
void GameObject::Draw()
{
	// 既定では何もしない. 派生クラスでオーバーライドする.
}

// 目標方向へ回転.
void GameObject::RotateToTarget(float TargetAngleDeg, float SpeedDegPerSec) noexcept
{
	const float delta_time = GameTime::GetDeltaTime();
	if (!std::isfinite(TargetAngleDeg) || !std::isfinite(SpeedDegPerSec) || SpeedDegPerSec <= 0.0f ||
		!std::isfinite(delta_time) || delta_time <= 0.0f || !std::isfinite(m_Transform.Rotation.y)) { return; }
	const float target_rad  = DirectX::XMConvertToRadians(TargetAngleDeg);
	const float current_rad = m_Transform.Rotation.y;
	if (!std::isfinite(target_rad - current_rad)) { return; }

	// 角度差を[-π, π]へ正規化し、最短経路で回転する.
	float diff_rad = std::fmodf(target_rad - current_rad + DirectX::XM_PI, DirectX::XM_2PI);
	if (diff_rad < 0.0f) { diff_rad += DirectX::XM_2PI; }
	diff_rad -= DirectX::XM_PI;

	const float max_step_rad = DirectX::XMConvertToRadians(SpeedDegPerSec) * delta_time;

	if (std::fabs(diff_rad) <= max_step_rad) {
		m_Transform.Rotation.y = target_rad;
	}
	else {
		m_Transform.Rotation.y += (diff_rad > 0.0f ? max_step_rad : -max_step_rad);
	}
}
