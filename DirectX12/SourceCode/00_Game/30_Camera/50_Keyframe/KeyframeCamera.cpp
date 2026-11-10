#include "stdafx.h"
#include "KeyframeCamera.h"

#include <cmath>
#include <utility>

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "99_Utility/DirectXMath/DirectXMathExpansion.h"

// 初期化.
KeyframeCamera::KeyframeCamera(std::vector<CameraKeyframe> Keyframes, bool IsRelativeToFirst, std::function<void()> OnFinished)
	: CameraBase{}
	, m_Keyframes		{ std::move(Keyframes) }
	, m_OnFinished		{ std::move(OnFinished) }
	, m_SegmentIndex	{ 1 }
	, m_SegmentElapsed	{ 0.0f }
	, m_IsFinished		{ false }
{
	// 相対座標指定の場合、先頭キーフレーム(基準)を絶対座標のまま残し、
	// 2番目以降のPosition/Lookをそこからのオフセットとして絶対座標へ変換しておく.
	if (IsRelativeToFirst && !m_Keyframes.empty()) {
		const DirectX::XMFLOAT3 base_position = m_Keyframes.front().Position;
		const DirectX::XMFLOAT3 base_look     = m_Keyframes.front().Look;
		for (std::size_t i = 1; i < m_Keyframes.size(); ++i) {
			m_Keyframes[i].Position = base_position + m_Keyframes[i].Position;
			m_Keyframes[i].Look     = base_look     + m_Keyframes[i].Look;
		}
	}
	if (!m_Keyframes.empty()) {
		SetPosition(m_Keyframes.front().Position);
		SetLook(m_Keyframes.front().Look);
		SetFovY(m_Keyframes.front().FovY);
		UpdateViewProjection();
	}
}

// 終了.
KeyframeCamera::~KeyframeCamera() = default;

// キーフレームの再生.
void KeyframeCamera::Update()
{
	if (m_IsFinished || GameTime::IsPaused()) { return; }

	// キーフレームが1つ以下なら遷移する区間が無いため、即座にその姿勢で終了する.
	if (m_Keyframes.size() < 2) {
		if (!m_Keyframes.empty()) {
			SetPosition(m_Keyframes.front().Position);
			SetLook(m_Keyframes.front().Look);
			SetFovY(m_Keyframes.front().FovY);
		}
		UpdateViewProjection();
		Finish();
		return;
	}

	// 不正な経過時間は受け付けない.
	const float delta_time{ GameTime::GetDeltaTime() };
	if (!std::isfinite(delta_time) || delta_time < 0.0f) { return; }
	m_SegmentElapsed += delta_time;

	// 遷移時間が0以下または非有限の区間は、時間を消費せずに進める.
	while (m_SegmentIndex < m_Keyframes.size()) {
		const float duration{ m_Keyframes[m_SegmentIndex].Duration };
		if (!std::isfinite(duration) || duration <= 0.0f) {
			++m_SegmentIndex;
			continue;
		}
		if (m_SegmentElapsed < duration) { break; }
		m_SegmentElapsed -= duration;
		++m_SegmentIndex;
	}

	if (m_SegmentIndex >= m_Keyframes.size()) {
		const CameraKeyframe& last = m_Keyframes.back();
		SetPosition(last.Position);
		SetLook(last.Look);
		SetFovY(last.FovY);
		UpdateViewProjection();
		Finish();
		return;
	}

	const CameraKeyframe& from = m_Keyframes[m_SegmentIndex - 1];
	const CameraKeyframe& to   = m_Keyframes[m_SegmentIndex];

	DirectX::XMFLOAT3 position = {};
	DirectX::XMFLOAT3 look     = {};
	float             fov_y    = 0.0f;
	MyEasing::UpdateEasing(to.Easing, m_SegmentElapsed, to.Duration, from.Position, to.Position, position);
	MyEasing::UpdateEasing(to.Easing, m_SegmentElapsed, to.Duration, from.Look,     to.Look,     look);
	MyEasing::UpdateEasing(to.Easing, m_SegmentElapsed, to.Duration, from.FovY,     to.FovY,     fov_y);

	SetPosition(position);
	SetLook(look);
	SetFovY(fov_y);
	UpdateViewProjection();
}

// 再生の終了.
void KeyframeCamera::Finish()
{
	m_IsFinished = true;
	// コールバック内でカメラが破棄されても呼び出しが完結するよう、ローカルに移してから実行する.
	std::function<void()> on_finished{ std::move(m_OnFinished) };
	if (on_finished) { on_finished(); }
}
