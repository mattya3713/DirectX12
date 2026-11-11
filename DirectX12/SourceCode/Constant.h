#pragma once

inline constexpr float INPUT_EPSILON_SQ     = 1e-4f;    // 入力の閾値.
// 1更新の回転量はデルタ時間に応じて変わる.
inline constexpr float INSTANT_ROTATE_SPEED = 36000.0f; // 回避方向へ実質1フレームで向き直す.
