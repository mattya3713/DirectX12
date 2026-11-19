#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "00_Game/80_CutScene/CutSceneData.h"
#include "99_Utility/Transform/Transform.h"

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/10/21.
* @brief     : 登録済みFinisher.jsonが無い時の内蔵撃破演出ビルダー.
*            : スナップショットだけを受け取り、サービス/GPUに触れずに
*            : ワールド座標のカットシーンイベントを組み立てる.
**********************************************************************************/

namespace FinisherChoreography
{
	inline constexpr int   RUSH_STRIKE_COUNT   = 10;
	inline constexpr int   BURST_COUNT        = 11;
	inline constexpr float FINAL_HOLD_SECONDS  = 2.0f;
	inline constexpr float FINAL_CAMERA_DELAY_SECONDS = 0.20f;
	inline constexpr float FIRST_STRIKE_SECONDS = 0.12f;
	inline constexpr float STRIKE_INTERVAL_SECONDS = 0.14f;
	inline constexpr float ARRIVAL_HOLD_SECONDS = 0.025f;
	inline constexpr float FINAL_SLASH_DELAY_SECONDS = 0.30f;
	inline constexpr float FINAL_SLASH_TIME = FIRST_STRIKE_SECONDS + (RUSH_STRIKE_COUNT - 1) * STRIKE_INTERVAL_SECONDS + FINAL_SLASH_DELAY_SECONDS;
	inline constexpr float PI                = 3.14159265358979f;
	inline constexpr float TWO_PI             = 6.28318530717959f;
	inline constexpr float FOV_Y_DEGREES        = 55.0f;
	inline constexpr float FOV_Y_RADIANS       = FOV_Y_DEGREES * PI / 180.0f;

	inline constexpr float STRIKE_ANGLES[RUSH_STRIKE_COUNT] = { 0.0f, 2.1f, -1.4f, 0.9f, -2.6f, 1.5f, -0.6f, 2.8f, -1.9f, 0.35f };
	inline constexpr float STRIKE_HEIGHTS[RUSH_STRIKE_COUNT] = { 0.0f, 1.0f, 0.3f, 1.6f, 0.6f, 0.0f, 1.2f, 0.5f, 1.8f, 0.2f };

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/10/21.
	* @brief     : 演出開始時の位置とタイミング.
	**********************************************************************************/
	struct Snapshot
	{
		Transform Player; // 主人公の開始姿勢.
		DirectX::XMFLOAT4 PlayerSphere{ 0.0f, 0.0f, 0.0f, 0.0f }; // 主人公の判定球の中心と半径.
		Transform Boss; // ボスの開始姿勢.
		DirectX::XMFLOAT4 BossSphere{ 0.0f, 0.0f, 0.0f, 0.0f }; // ボスの判定球の中心と半径.
		float CameraAspect = 16.0f / 9.0f; // カメラの画面比率.
		float FinalSlashTime = FINAL_SLASH_TIME; // 最終斬撃までの時間(秒).
		int   BurstCount = BURST_COUNT; // 斬撃回数.
		float BurstTimes[BURST_COUNT]{}; // 各斬撃の時刻(秒).
	};

	inline int MakeBurstTimes(float (&OutTimes)[BURST_COUNT]) noexcept
	{
		for (int i = 0; i < RUSH_STRIKE_COUNT; ++i) { OutTimes[i] = FIRST_STRIKE_SECONDS + i * STRIKE_INTERVAL_SECONDS; }
		OutTimes[RUSH_STRIKE_COUNT] = FINAL_SLASH_TIME;
		return BURST_COUNT;
	}

	inline bool IsFinite(const DirectX::XMFLOAT3& Value) noexcept
	{
		return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z);
	}

	inline bool IsFinite(const DirectX::XMFLOAT4& Value) noexcept
	{
		return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z) && std::isfinite(Value.w);
	}

	inline bool IsUniformPositiveScale(const DirectX::XMFLOAT3& Scale) noexcept
	{
		if (!(Scale.x > 0.0f) || !(Scale.y > 0.0f) || !(Scale.z > 0.0f)) { return false; }
		const float tolerance = 1.0e-4f * Scale.x;
		return std::fabs(Scale.y - Scale.x) <= tolerance && std::fabs(Scale.z - Scale.x) <= tolerance;
	}

	/**********************************************************
	* @brief     : 座標を加算する.
	* @param[in] : A 加算する座標.
	* @param[in] : B 加算する座標.
	* @return    : 加算した座標.
	**********************************************************/
	inline DirectX::XMFLOAT3 Add(const DirectX::XMFLOAT3& A, const DirectX::XMFLOAT3& B) noexcept
	{
		return { A.x + B.x, A.y + B.y, A.z + B.z };
	}

	/**********************************************************
	* @brief     : 座標を定数倍する.
	* @param[in] : Value 定数倍する座標.
	* @param[in] : Scale 倍率.
	* @return    : 定数倍した座標.
	**********************************************************/
	inline DirectX::XMFLOAT3 Multiply(const DirectX::XMFLOAT3& Value, float Scale) noexcept
	{
		return { Value.x * Scale, Value.y * Scale, Value.z * Scale };
	}

	inline float LengthXZ(const DirectX::XMFLOAT3& Value) noexcept
	{
		return std::sqrt(Value.x * Value.x + Value.z * Value.z);
	}

	inline DirectX::XMFLOAT3 DirectionFromYaw(float YawRadians) noexcept
	{
		return { std::sin(YawRadians), 0.0f, std::cos(YawRadians) };
	}

	inline float YawFromDirection(const DirectX::XMFLOAT3& Direction) noexcept
	{
		return std::atan2(Direction.x, Direction.z);
	}

	/**********************************************************
	* @brief     : Yawを最短の回転量になる連続値に直す.
	* @param[in] : Reference 直前のYaw(ラジアン).
	* @param[in] : Yaw       変換するYaw(ラジアン).
	* @return    : 直前から連続したYaw(ラジアン).
	**********************************************************/
	inline float UnwrapYaw(float Reference, float Yaw) noexcept
	{
		float delta = std::fmod(Yaw - Reference, TWO_PI);
		if (delta > PI) { delta -= TWO_PI; }
		if (delta < -PI) { delta += TWO_PI; }
		return Reference + delta;
	}

	inline float RadiansToDegrees(float Radians) noexcept
	{
		return Radians * (180.0f / PI);
	}

	inline DirectX::XMFLOAT3 LiftAboveGround(const DirectX::XMFLOAT3& Position, float GroundY) noexcept
	{
		DirectX::XMFLOAT3 result = Position;
		if (result.y < GroundY + 0.4f) { result.y = GroundY + 0.4f; }
		return result;
	}

	/**********************************************************
	* @brief     : 注視点を向くカメラの回転を求める.
	* @param[in] : Position カメラ位置.
	* @param[in] : LookAt   注視点.
	* @return    : カメラの回転(度).
	**********************************************************/
	inline DirectX::XMFLOAT3 CameraRotationDegrees(const DirectX::XMFLOAT3& Position, const DirectX::XMFLOAT3& LookAt) noexcept
	{
		const float dx = LookAt.x - Position.x;
		const float dy = LookAt.y - Position.y;
		const float dz = LookAt.z - Position.z;
		const float horizontal = std::sqrt(dx * dx + dz * dz);
		const float yaw = std::atan2(dx, dz);
		const float pitch = std::atan2(dy, horizontal);
		return { RadiansToDegrees(pitch), RadiansToDegrees(yaw), 0.0f };
	}

	/**********************************************************
	* @brief        : カメラのキーを追加する.
	* @param[in,out]: Track    追加先のトラック.
	* @param[in]    : Time     キーの時刻(秒).
	* @param[in]    : Position カメラ位置.
	* @param[in]    : LookAt   注視点.
	* @param[in]    : Easing   補間の種類.
	**********************************************************/
	inline void AddCameraKey(CutSceneTrack& Track, float Time, const DirectX::XMFLOAT3& Position,
		const DirectX::XMFLOAT3& LookAt, MyEasing::Type Easing)
	{
		CutSceneKeyframe key{};
		key.Time = Time;
		key.Position = Position;
		key.LookAt = LookAt;
		key.RotationDeg = CameraRotationDegrees(Position, LookAt);
		key.Easing = Easing;
		Track.Keyframes.push_back(key);
	}

	/**********************************************************
	* @brief        : 主人公のキーを追加する.
	* @param[in,out]: Track       追加先のトラック.
	* @param[in]    : Time        キーの時刻(秒).
	* @param[in]    : Position    主人公の位置.
	* @param[in,out]: PreviousYaw 前後の向きを連続化する基準(ラジアン).
	* @param[in]    : DesiredYaw  設定したい向き(ラジアン).
	* @param[in]    : Player      主人公の開始姿勢.
	* @param[in]    : Easing      補間の種類.
	**********************************************************/
	inline void AddPlayerKey(CutSceneTrack& Track, float Time, const DirectX::XMFLOAT3& Position,
		float& PreviousYaw, float DesiredYaw, const Transform& Player, MyEasing::Type Easing)
	{
		CutSceneKeyframe key{};
		key.Time = Time;
		key.Position = Position;
		const float yaw = UnwrapYaw(PreviousYaw, DesiredYaw);
		PreviousYaw = yaw;
		key.RotationDeg = {
			RadiansToDegrees(Player.Rotation.x),
			RadiansToDegrees(yaw),
			RadiansToDegrees(Player.Rotation.z)
		};
		key.Scale = Player.Scale.x;
		key.Easing = Easing;
		Track.Keyframes.push_back(key);
	}

	/**********************************************************
	* @brief     : 開始時の状態から内蔵撃破演出を組み立てる.
	* @param[in] : In              開始時の位置とタイミング.
	* @param[out]: OutEvent        生成したカットシーン.
	* @param[in] : StrikeYawOffset 斬撃ルートの回転量(ラジアン).
	* @return    : bool            生成できたらtrue.
	**********************************************************/
	// 不正値はクランプせず失敗する. 回転量は開幕・決め位置・タイミングには影響しない.
	inline bool Build(const Snapshot& In, CutSceneEvent& OutEvent, float StrikeYawOffset = 0.0f)
	{
		OutEvent = CutSceneEvent{};

		if (!std::isfinite(StrikeYawOffset)) { return false; }
		if (!std::isfinite(In.FinalSlashTime) || In.FinalSlashTime <= 0.0f) { return false; }
		const float total_duration = In.FinalSlashTime + FINAL_HOLD_SECONDS;
		if (!std::isfinite(total_duration) || total_duration <= In.FinalSlashTime) { return false; }
		if (!IsFinite(In.Player.Position) || !IsFinite(In.Player.Rotation) || !IsFinite(In.Player.Scale)) { return false; }
		if (!IsFinite(In.Boss.Position) || !IsFinite(In.Boss.Rotation) || !IsFinite(In.Boss.Scale)) { return false; }
		if (!IsFinite(In.PlayerSphere) || !IsFinite(In.BossSphere)) { return false; }
		if (!std::isfinite(In.CameraAspect) || !(In.CameraAspect > 0.0f)) { return false; }
		if (In.PlayerSphere.w <= 0.0f || In.BossSphere.w <= 0.0f) { return false; }
		if (!IsUniformPositiveScale(In.Player.Scale)) { return false; }
		if (In.BurstCount != BURST_COUNT) { return false; }

		float previous_burst = 0.0f;
		for (int i = 0; i < In.BurstCount; ++i) {
			const float burst = In.BurstTimes[i];
			if (!std::isfinite(burst) || burst <= previous_burst || burst > In.FinalSlashTime ||
				(i == In.BurstCount - 1 && burst != In.FinalSlashTime)) { return false; }
			previous_burst = burst;
		}

		const DirectX::XMFLOAT3 boss_position = In.Boss.Position;
		const DirectX::XMFLOAT3 player_position = In.Player.Position;
		const DirectX::XMFLOAT3 boss_center = { In.BossSphere.x, In.BossSphere.y, In.BossSphere.z };
		const DirectX::XMFLOAT3 player_center = { In.PlayerSphere.x, In.PlayerSphere.y, In.PlayerSphere.z };
		const float boss_radius = In.BossSphere.w;
		const float player_radius = In.PlayerSphere.w;
		const float start_ground_y = player_position.y;

		const DirectX::XMFLOAT3 boss_to_player = {
			player_position.x - boss_position.x,
			0.0f,
			player_position.z - boss_position.z
		};
		const float start_distance = LengthXZ(boss_to_player);
		const DirectX::XMFLOAT3 base_direction = (start_distance > 1.0e-4f)
			? Multiply(boss_to_player, 1.0f / start_distance)
			: DirectionFromYaw(In.Boss.Rotation.y);
		const float base_yaw = YawFromDirection(base_direction);

		const float radius = std::max(start_distance, boss_radius + player_radius * 3.0f);
		const float inner_radius = boss_radius * 0.6f + player_radius;
		if (!(radius > 1.0e-4f) || !(inner_radius > 1.0e-4f) || inner_radius > radius + 1.0e-4f) { return false; }

		CutSceneTrack player_track{};
		player_track.Type = eCutSceneTrackType::SkinMesh;
		player_track.Name = "BuiltinFinisher_Player";
		player_track.TargetMode = eCutSceneTargetMode::ExistingInstance;
		player_track.TargetKey = "Player";
		player_track.AnimClipName.clear(); // 姿勢はMainSceneが同じタイムラインから駆動する.
		player_track.IsLoopAnim = false;

		float previous_yaw = In.Player.Rotation.y;
		AddPlayerKey(player_track, 0.0f, player_position, previous_yaw, In.Player.Rotation.y,
			In.Player, MyEasing::Type::Liner);

		for (int i = 0; i < RUSH_STRIKE_COUNT; ++i) {
			const float angle = base_yaw + STRIKE_ANGLES[i] + StrikeYawOffset;
			const DirectX::XMFLOAT3 direction = DirectionFromYaw(angle);
			// 瞬間移動先と斬撃位置の高さを揃える.
			const float strike_height{ std::max(start_ground_y, start_ground_y + player_radius * STRIKE_HEIGHTS[i]) };
			const DirectX::XMFLOAT3 outer_position = {
				boss_position.x + direction.x * radius,
				strike_height,
				boss_position.z + direction.z * radius
			};
			const DirectX::XMFLOAT3 inner_position = {
				boss_position.x + direction.x * inner_radius,
				strike_height,
				boss_position.z + direction.z * inner_radius
			};
			const DirectX::XMFLOAT3 inner_to_boss = {
				boss_position.x - inner_position.x,
				0.0f,
				boss_position.z - inner_position.z
			};
			const float strike_yaw = YawFromDirection(inner_to_boss);
			const float previous_key_time = player_track.Keyframes.back().Time;
			if (i > 0) {
				const float teleport_time = previous_key_time + ARRIVAL_HOLD_SECONDS;
				if (!(teleport_time > previous_key_time) || !(teleport_time < In.BurstTimes[i])) { return false; }
				AddPlayerKey(player_track, teleport_time, player_track.Keyframes.back().Position, previous_yaw, previous_yaw,
					In.Player, MyEasing::Type::Liner);
				AddPlayerKey(player_track, teleport_time, outer_position, previous_yaw, strike_yaw,
					In.Player, MyEasing::Type::Liner);
			}
			AddPlayerKey(player_track, In.BurstTimes[i], inner_position, previous_yaw, strike_yaw,
				In.Player, MyEasing::Type::Liner);
		}

		// 最終斬撃時刻で背後へ切り替える.
		const DirectX::XMFLOAT3 boss_forward = DirectionFromYaw(In.Boss.Rotation.y);
		const DirectX::XMFLOAT3 final_position = {
			boss_position.x - boss_forward.x * (boss_radius + player_radius * 2.5f),
			start_ground_y,
			boss_position.z - boss_forward.z * (boss_radius + player_radius * 2.5f)
		};
		const float final_yaw = In.Boss.Rotation.y + PI;
		const float final_arrival = In.FinalSlashTime;
		if (!std::isfinite(final_arrival) || !(final_arrival > player_track.Keyframes.back().Time)) { return false; }

		AddPlayerKey(player_track, final_arrival, player_track.Keyframes.back().Position, previous_yaw, previous_yaw,
			In.Player, MyEasing::Type::Liner);
		AddPlayerKey(player_track, In.FinalSlashTime, final_position, previous_yaw, final_yaw,
			In.Player, MyEasing::Type::Liner);
		AddPlayerKey(player_track, In.FinalSlashTime + FINAL_HOLD_SECONDS, final_position, previous_yaw, final_yaw,
			In.Player, MyEasing::Type::Liner);

		CutSceneTrack camera_track{};
		camera_track.Type = eCutSceneTrackType::Camera;
		camera_track.Name = "BuiltinFinisher_Camera";

		const float ground_y = std::min(player_position.y, boss_position.y);
		const float player_sphere_offset_y = player_center.y - player_position.y;
		const float half_vertical = FOV_Y_RADIANS * 0.5f;
		const float half_horizontal = std::atan(std::tan(half_vertical) * In.CameraAspect);
		const float half_fov_sine = std::sin(std::min(half_vertical, half_horizontal));
		if (!std::isfinite(half_fov_sine) || !(half_fov_sine > 0.0f)) { return false; }

		const DirectX::XMFLOAT3 wide_look = boss_center;
		const DirectX::XMFLOAT3 sphere_offset = {
			player_center.x - player_position.x,
			player_center.y - player_position.y,
			player_center.z - player_position.z
		};
		const float elevation = std::atan(0.08f);
		const DirectX::XMFLOAT3 arc_direction_base = {
			std::cos(elevation), std::sin(elevation), std::cos(elevation)
		};
		const float half_tangent_vertical = std::tan(half_vertical);
		const float half_tangent_horizontal = std::tan(half_horizontal);
		const float radius_sine_vertical = std::sin(half_vertical);
		const float radius_sine_horizontal = std::sin(half_horizontal);
		if (!(half_tangent_vertical > 0.0f) || !(half_tangent_horizontal > 0.0f) ||
			!(radius_sine_vertical > 0.0f) || !(radius_sine_horizontal > 0.0f)) { return false; }

		const auto player_position_at = [&player_track](float time, DirectX::XMFLOAT3& position) {
			const std::vector<CutSceneKeyframe>& keys = player_track.Keyframes;
			if (keys.empty()) { return false; }
			const CutSceneKeyframe* previous = &keys.front();
			for (std::size_t i = 1; i < keys.size(); ++i) {
				const CutSceneKeyframe& next = keys[i];
				if (time < next.Time) {
					if (next.Time == previous->Time) { position = next.Position; return true; }
					const float t = (time - previous->Time) / (next.Time - previous->Time);
					position = {
						previous->Position.x + (next.Position.x - previous->Position.x) * t,
						previous->Position.y + (next.Position.y - previous->Position.y) * t,
						previous->Position.z + (next.Position.z - previous->Position.z) * t
					};
					return IsFinite(position);
				}
				previous = &next;
			}
			position = keys.back().Position;
			return IsFinite(position);
		};
		const auto required_distance = [&](const DirectX::XMFLOAT3& center, float sphere_radius,
			const DirectX::XMFLOAT3& direction, float& distance) {
			const float right_length = std::sqrt(direction.x * direction.x + direction.z * direction.z);
			if (!std::isfinite(right_length) || !(right_length > 0.0f)) { return false; }
			const DirectX::XMFLOAT3 right = { direction.z / right_length, 0.0f, -direction.x / right_length };
			const DirectX::XMFLOAT3 up = {
				direction.y * right.z - direction.z * right.y,
				direction.z * right.x - direction.x * right.z,
				direction.x * right.y - direction.y * right.x
			};
			const DirectX::XMFLOAT3 v = { center.x - wide_look.x, center.y - wide_look.y, center.z - wide_look.z };
			const float along = v.x * direction.x + v.y * direction.y + v.z * direction.z;
			const float vertical = std::fabs(v.x * up.x + v.y * up.y + v.z * up.z) / half_tangent_vertical + sphere_radius / radius_sine_vertical;
			const float horizontal = std::fabs(v.x * right.x + v.y * right.y + v.z * right.z) / half_tangent_horizontal + sphere_radius / radius_sine_horizontal;
			distance = along + std::max({ vertical, horizontal, sphere_radius + 0.1f });
			// 注視点の奥にある球は、距離下限が負でもよい.
			return std::isfinite(distance);
		};

		float arc_distance = 0.0f;
		const float sample_count = std::ceil(In.FinalSlashTime * 60.0f);
		if (!std::isfinite(sample_count) || sample_count > 4096.0f) { return false; }
		for (int sample = 0; sample <= static_cast<int>(sample_count); ++sample) {
			const float time = std::min(In.FinalSlashTime, static_cast<float>(sample) / 60.0f);
			const float yaw = In.Boss.Rotation.y - 0.8f * time;
			const DirectX::XMFLOAT3 direction = { std::sin(yaw) * arc_direction_base.x,
				arc_direction_base.y, std::cos(yaw) * arc_direction_base.x };
			DirectX::XMFLOAT3 player_position_at_time{};
			if (!player_position_at(time, player_position_at_time)) { return false; }
			const DirectX::XMFLOAT3 player_sphere_center = Add(player_position_at_time, sphere_offset);
			float needed = 0.0f;
			if (!required_distance(player_sphere_center, player_radius, direction, needed)) { return false; }
			arc_distance = std::max(arc_distance, needed);
			if (!required_distance(boss_center, boss_radius, direction, needed)) { return false; }
			arc_distance = std::max(arc_distance, needed);
		}
		for (const CutSceneKeyframe& key : player_track.Keyframes) {
			if (key.Time > In.FinalSlashTime) { break; }
			const float yaw = In.Boss.Rotation.y - 0.8f * key.Time;
			const DirectX::XMFLOAT3 direction = { std::sin(yaw) * arc_direction_base.x,
				arc_direction_base.y, std::cos(yaw) * arc_direction_base.x };
			float needed = 0.0f;
			if (!required_distance(Add(key.Position, sphere_offset), player_radius, direction, needed)) { return false; }
			arc_distance = std::max(arc_distance, needed);
		}
		const float jump_yaw = In.Boss.Rotation.y - 0.8f * In.FinalSlashTime;
		const DirectX::XMFLOAT3 jump_direction = { std::sin(jump_yaw) * arc_direction_base.x,
			arc_direction_base.y, std::cos(jump_yaw) * arc_direction_base.x };
		const DirectX::XMFLOAT3 jump_center = { final_position.x, final_position.y + 3.0f * player_radius, final_position.z };
		float jump_needed = 0.0f;
		if (!required_distance(jump_center, 3.0f * player_radius, jump_direction, jump_needed)) { return false; }
		arc_distance = std::max(arc_distance, jump_needed);
		arc_distance *= 1.08f;
		if (!std::isfinite(arc_distance) || !(arc_distance > 0.0f)) { return false; }
		const auto add_arc_key = [&](float time) {
			const float yaw = In.Boss.Rotation.y - 0.8f * std::min(time, In.FinalSlashTime);
			const DirectX::XMFLOAT3 direction = { std::sin(yaw) * arc_direction_base.x,
				arc_direction_base.y, std::cos(yaw) * arc_direction_base.x };
			const DirectX::XMFLOAT3 eye = Add(wide_look, Multiply(direction, arc_distance));
			AddCameraKey(camera_track, time, eye, wide_look, MyEasing::Type::Liner);
		};
		for (int key = 0; static_cast<float>(key) / 30.0f < In.FinalSlashTime; ++key) { add_arc_key(static_cast<float>(key) / 30.0f); }
		add_arc_key(In.FinalSlashTime);
		const float final_camera_time = final_arrival + FINAL_CAMERA_DELAY_SECONDS;
		add_arc_key(final_camera_time);

		// 決めの振り上げで剣先が判定球の外へ出るため、上側に余白を取る.
		constexpr float HERO_VISUAL_HEIGHT_SCALE = 1.65f;
		const float body_radius = std::max(player_radius, 0.35f);
		const DirectX::XMFLOAT3 hero_center = {
			final_position.x,
			final_position.y + player_sphere_offset_y + body_radius * (HERO_VISUAL_HEIGHT_SCALE - 1.0f),
			final_position.z
		};
		const DirectX::XMFLOAT3 hero_facing = DirectionFromYaw(final_yaw);
		const DirectX::XMFLOAT3 hero_right = { hero_facing.z, 0.0f, -hero_facing.x };
		const float hero_radius = body_radius * HERO_VISUAL_HEIGHT_SCALE;
		const float hero_distance = hero_radius / half_fov_sine * 1.18f;
		DirectX::XMFLOAT3 hero_position = Add(hero_center,
			Add(Multiply(hero_facing, hero_distance * 0.92f), Multiply(hero_right, hero_distance * 0.32f)));
		hero_position.y = ground_y + std::max(0.55f, hero_radius * 0.35f);
		hero_position = LiftAboveGround(hero_position, ground_y);
		// 着地前の跳躍と振り上げはワイドで見せてから寄る.
		const float hero_camera_time = final_camera_time;
		// 同時刻のキーはカット. 決め姿への移動でBossの中を通さない.
		AddCameraKey(camera_track, hero_camera_time, hero_position, hero_center, MyEasing::Type::Liner);
		AddCameraKey(camera_track, In.FinalSlashTime + FINAL_HOLD_SECONDS, hero_position, hero_center, MyEasing::Type::Liner);

		OutEvent.Name = "BuiltinFinisher";
		OutEvent.TotalDuration = total_duration;
		OutEvent.Tracks.reserve(2 + static_cast<std::size_t>(In.BurstCount));
		OutEvent.Tracks.push_back(std::move(player_track));
		OutEvent.Tracks.push_back(std::move(camera_track));

		// バーストごとに1本ずつ. 既存のSoundトラック処理に任せ、戦闘イベントは出さない.
		for (int i = 0; i < In.BurstCount; ++i) {
			CutSceneTrack sound_track{};
			sound_track.Type = eCutSceneTrackType::Sound;
			sound_track.Name = "BuiltinFinisher_Sound_" + std::to_string(i + 1);
			sound_track.SoundName = (i < RUSH_STRIKE_COUNT) ? "se_finisher_legacy_hit" : "se_finisher_legacy_final";
			sound_track.IsLoopSound = false;

			CutSceneKeyframe sound_key{};
			sound_key.Time = In.BurstTimes[i];
			sound_key.Easing = MyEasing::Type::Liner;
			sound_track.Keyframes.push_back(sound_key);
			OutEvent.Tracks.push_back(std::move(sound_track));
		}

		for (const CutSceneTrack& track : OutEvent.Tracks) {
			const bool allows_cut = track.Type == eCutSceneTrackType::Camera || track.Type == eCutSceneTrackType::SkinMesh;
			float previous_time = -1.0f;
			for (const CutSceneKeyframe& key : track.Keyframes) {
				const bool invalid_time = allows_cut ? key.Time < previous_time : key.Time <= previous_time;
				if (!std::isfinite(key.Time) || invalid_time || !IsFinite(key.Position) ||
					!IsFinite(key.RotationDeg) || !IsFinite(key.LookAt) || !std::isfinite(key.Scale)) {
					OutEvent = CutSceneEvent{};
					return false;
				}
				previous_time = key.Time;
			}
		}
		return true;
	}

	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : 距離計算用の倍精度ベクトル.
	**********************************************************************************/
	struct Vec3d final
	{
		double X = 0.0; // X成分.
		double Y = 0.0; // Y成分.
		double Z = 0.0; // Z成分.
	};

	inline Vec3d ToVec3d(const DirectX::XMFLOAT3& Value) noexcept
	{
		return { static_cast<double>(Value.x), static_cast<double>(Value.y), static_cast<double>(Value.z) };
	}

	inline Vec3d SubVec3d(const Vec3d& A, const Vec3d& B) noexcept
	{
		return { A.X - B.X, A.Y - B.Y, A.Z - B.Z };
	}

	inline Vec3d OffsetVec3d(const Vec3d& A, const Vec3d& B, double Scale) noexcept
	{
		return { A.X + B.X * Scale, A.Y + B.Y * Scale, A.Z + B.Z * Scale };
	}

	inline double DotVec3d(const Vec3d& A, const Vec3d& B) noexcept
	{
		return A.X * B.X + A.Y * B.Y + A.Z * B.Z;
	}

	inline Vec3d CrossVec3d(const Vec3d& A, const Vec3d& B) noexcept
	{
		return {
			A.Y * B.Z - A.Z * B.Y,
			A.Z * B.X - A.X * B.Z,
			A.X * B.Y - A.Y * B.X
		};
	}

	inline double DistanceSquaredVec3d(const Vec3d& A, const Vec3d& B) noexcept
	{
		const double dx = A.X - B.X;
		const double dy = A.Y - B.Y;
		const double dz = A.Z - B.Z;
		return dx * dx + dy * dy + dz * dz;
	}

	inline double Clamp01(double Value) noexcept
	{
		if (Value < 0.0) { return 0.0; }
		if (Value > 1.0) { return 1.0; }
		return Value;
	}

	/**********************************************************
	* @brief     : 点と線分の距離の2乗を求める.
	* @param[in] : P 対象の点.
	* @param[in] : A 線分の始点.
	* @param[in] : B 線分の終点.
	* @return    : double 距離の2乗.
	**********************************************************/
	inline double DistanceSquaredPointSegment(const Vec3d& P, const Vec3d& A, const Vec3d& B) noexcept
	{
		const Vec3d ab = SubVec3d(B, A);
		const double length_squared = DotVec3d(ab, ab);
		if (!(length_squared > 0.0)) { return DistanceSquaredVec3d(P, A); }
		const double t = Clamp01(DotVec3d(SubVec3d(P, A), ab) / length_squared);
		return DistanceSquaredVec3d(P, OffsetVec3d(A, ab, t));
	}

	/**********************************************************
	* @brief     : 2本の線分の距離の2乗を求める.
	* @param[in] : P1 1本目の始点.
	* @param[in] : Q1 1本目の終点.
	* @param[in] : P2 2本目の始点.
	* @param[in] : Q2 2本目の終点.
	* @return    : double 距離の2乗.
	**********************************************************/
	inline double DistanceSquaredSegmentSegment(const Vec3d& P1, const Vec3d& Q1,
		const Vec3d& P2, const Vec3d& Q2) noexcept
	{
		const Vec3d d1 = SubVec3d(Q1, P1);
		const Vec3d d2 = SubVec3d(Q2, P2);
		const double a = DotVec3d(d1, d1);
		const double e = DotVec3d(d2, d2);
		if (!(a > 0.0)) { return DistanceSquaredPointSegment(P1, P2, Q2); }
		if (!(e > 0.0)) { return DistanceSquaredPointSegment(P2, P1, Q1); }

		const Vec3d r = SubVec3d(P1, P2);
		const double f = DotVec3d(d2, r);
		const double c = DotVec3d(d1, r);
		const double b = DotVec3d(d1, d2);

		double s = 0.0;
		// ほぼ平行な線分で大きな数同士の差が消えないようにする.
		const Vec3d cross = CrossVec3d(d1, d2);
		const double denominator = DotVec3d(cross, cross);
		if (denominator > 0.0) { s = Clamp01(DotVec3d(CrossVec3d(d2, r), cross) / denominator); }

		double t = (b * s + f) / e;
		if (t < 0.0) {
			t = 0.0;
			s = Clamp01(-c / a);
		}
		else if (t > 1.0) {
			t = 1.0;
			s = Clamp01((b - c) / a);
		}
		return DistanceSquaredVec3d(OffsetVec3d(P1, d1, s), OffsetVec3d(P2, d2, t));
	}

	// 面積が辺長に対して潰れている三角形は線分/点の集まりとして扱う.
	inline bool IsDegenerateTriangle(const Vec3d& A, const Vec3d& B, const Vec3d& C) noexcept
	{
		const Vec3d ab = SubVec3d(B, A);
		const Vec3d ac = SubVec3d(C, A);
		const Vec3d bc = SubVec3d(C, B);
		const double edge_scale = std::max({ DotVec3d(ab, ab), DotVec3d(ac, ac), DotVec3d(bc, bc) });
		const Vec3d normal = CrossVec3d(ab, ac);
		return !(DotVec3d(normal, normal) > 1.0e-20 * edge_scale * edge_scale);
	}

	// 点と三角形の二乗距離. 退化している場合は3辺へ落とす.
	inline double DistanceSquaredPointTriangle(const Vec3d& P, const Vec3d& A, const Vec3d& B, const Vec3d& C) noexcept
	{
		if (IsDegenerateTriangle(A, B, C)) {
			double best = DistanceSquaredPointSegment(P, A, B);
			best = std::min(best, DistanceSquaredPointSegment(P, B, C));
			best = std::min(best, DistanceSquaredPointSegment(P, C, A));
			return best;
		}

		const Vec3d ab = SubVec3d(B, A);
		const Vec3d ac = SubVec3d(C, A);
		const Vec3d ap = SubVec3d(P, A);
		const double d1 = DotVec3d(ab, ap);
		const double d2 = DotVec3d(ac, ap);
		if (d1 <= 0.0 && d2 <= 0.0) { return DistanceSquaredVec3d(P, A); }

		const Vec3d bp = SubVec3d(P, B);
		const double d3 = DotVec3d(ab, bp);
		const double d4 = DotVec3d(ac, bp);
		if (d3 >= 0.0 && d4 <= d3) { return DistanceSquaredVec3d(P, B); }

		const double vc = d1 * d4 - d3 * d2;
		if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0) {
			return DistanceSquaredVec3d(P, OffsetVec3d(A, ab, d1 / (d1 - d3)));
		}

		const Vec3d cp = SubVec3d(P, C);
		const double d5 = DotVec3d(ab, cp);
		const double d6 = DotVec3d(ac, cp);
		if (d6 >= 0.0 && d5 <= d6) { return DistanceSquaredVec3d(P, C); }

		const double vb = d5 * d2 - d1 * d6;
		if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) {
			return DistanceSquaredVec3d(P, OffsetVec3d(A, ac, d2 / (d2 - d6)));
		}

		const double va = d3 * d6 - d5 * d4;
		if (va <= 0.0 && (d4 - d3) >= 0.0 && (d5 - d6) >= 0.0) {
			return DistanceSquaredVec3d(P, OffsetVec3d(B, SubVec3d(C, B), (d4 - d3) / ((d4 - d3) + (d5 - d6))));
		}

		const double denominator = va + vb + vc;
		if (!(denominator > 0.0)) {
			// ここへは通常来ないが、数値的に潰れた場合は辺へフォールバックする.
			double best = DistanceSquaredPointSegment(P, A, B);
			best = std::min(best, DistanceSquaredPointSegment(P, B, C));
			best = std::min(best, DistanceSquaredPointSegment(P, C, A));
			return best;
		}
		const double v = vb / denominator;
		const double w = vc / denominator;
		const Vec3d closest = {
			A.X + ab.X * v + ac.X * w,
			A.Y + ab.Y * v + ac.Y * w,
			A.Z + ab.Z * v + ac.Z * w
		};
		return DistanceSquaredVec3d(P, closest);
	}

	// 線分と三角形の交差(両面). 平行・縮退は交差なしとして距離計算側へ任せる.
	inline bool IntersectsSegmentTriangle(const Vec3d& A, const Vec3d& B,
		const Vec3d& V0, const Vec3d& V1, const Vec3d& V2) noexcept
	{
		const Vec3d direction = SubVec3d(B, A);
		const Vec3d edge1 = SubVec3d(V1, V0);
		const Vec3d edge2 = SubVec3d(V2, V0);
		const Vec3d direction_cross_edge2 = CrossVec3d(direction, edge2);
		const double determinant = DotVec3d(edge1, direction_cross_edge2);
		if (!(determinant != 0.0)) { return false; }

		const double inverse_determinant = 1.0 / determinant;
		const Vec3d origin_to_vertex = SubVec3d(A, V0);
		const double u = DotVec3d(origin_to_vertex, direction_cross_edge2) * inverse_determinant;
		if (u < 0.0 || u > 1.0) { return false; }

		const Vec3d q = CrossVec3d(origin_to_vertex, edge1);
		const double v = DotVec3d(direction, q) * inverse_determinant;
		if (v < 0.0 || u + v > 1.0) { return false; }

		const double t = DotVec3d(edge2, q) * inverse_determinant;
		return t >= 0.0 && t <= 1.0;
	}

	// 線分と三角形の二乗距離(端点・内部交差・辺との距離をすべて含む).
	inline double DistanceSquaredSegmentTriangle(const Vec3d& A, const Vec3d& B,
		const Vec3d& V0, const Vec3d& V1, const Vec3d& V2) noexcept
	{
		if (IntersectsSegmentTriangle(A, B, V0, V1, V2)) { return 0.0; }

		double best = DistanceSquaredPointTriangle(A, V0, V1, V2);
		best = std::min(best, DistanceSquaredPointTriangle(B, V0, V1, V2));
		best = std::min(best, DistanceSquaredSegmentSegment(A, B, V0, V1));
		best = std::min(best, DistanceSquaredSegmentSegment(A, B, V1, V2));
		best = std::min(best, DistanceSquaredSegmentSegment(A, B, V2, V0));
		return best;
	}

	inline double DistanceSquaredSegmentTriangle(const DirectX::XMFLOAT3& A, const DirectX::XMFLOAT3& B,
		const DirectX::XMFLOAT3& V0, const DirectX::XMFLOAT3& V1, const DirectX::XMFLOAT3& V2) noexcept
	{
		return DistanceSquaredSegmentTriangle(ToVec3d(A), ToVec3d(B),
			ToVec3d(V0), ToVec3d(V1), ToVec3d(V2));
	}

	/**********************************************************
	* @brief     : 静的メッシュを避ける必殺演出の経路を探す.
	* @param[in] : In         開始時の位置とタイミング.
	* @param[in] : Triangles  静的メッシュの三角形.
	* @param[in,out]: InOutEvent 検証し、必要なら置き換える演出.
	* @return    : bool       通過できる経路があればtrue.
	**********************************************************/
	// 実体を包む球で検証する. 武器や衣装は含まない.
	// 元の経路が塞がっている場合だけ固定候補を順に試す.
	inline bool FitStaticClearance(const Snapshot& In,
		const std::vector<std::array<DirectX::XMFLOAT3, 3>>& Triangles,
		CutSceneEvent& InOutEvent)
	{
		if (Triangles.empty()) { return true; } // 地形が無ければ何もしない.

		if (!IsFinite(In.Player.Position) || !IsFinite(In.PlayerSphere)) { return false; }
		if (!(In.PlayerSphere.w > 0.0f)) { return false; }
		for (const std::array<DirectX::XMFLOAT3, 3>& triangle : Triangles) {
			if (!IsFinite(triangle[0]) || !IsFinite(triangle[1]) || !IsFinite(triangle[2])) { return false; }
		}

		const DirectX::XMFLOAT3 sphere_offset = {
			In.PlayerSphere.x - In.Player.Position.x,
			In.PlayerSphere.y - In.Player.Position.y,
			In.PlayerSphere.z - In.Player.Position.z
		};
		const double radius = static_cast<double>(In.PlayerSphere.w);
		const double radius_squared = radius * radius;
		// 接触だけは許し、誤差が小さい球を覆わないようにする.
		const double tolerance = std::max(std::min(1.0e-9, radius_squared * 1.0e-3), radius_squared * 1.0e-6);
		const double clearance_squared = radius_squared - tolerance;

		const auto find_player_track = [](const CutSceneEvent& Event) -> const CutSceneTrack* {
			for (const CutSceneTrack& track : Event.Tracks) {
				if (track.Type == eCutSceneTrackType::SkinMesh && track.TargetKey == "Player") { return &track; }
			}
			return nullptr;
		};

		// キー間は直線なので、その線分を球の中心が通るものとして全三角形と比較する.
		const auto is_path_clear = [&Triangles, &sphere_offset, clearance_squared](const CutSceneTrack& Track) {
			const std::size_t key_count = Track.Keyframes.size();
			if (key_count == 0) { return false; }

			const std::size_t segment_count = (key_count > 1) ? (key_count - 1) : 1;
			for (std::size_t i = 0; i < segment_count; ++i) {
				const std::size_t next = (key_count > 1) ? (i + 1) : i;
				const DirectX::XMFLOAT3 segment_start = Add(Track.Keyframes[i].Position, sphere_offset);
				const DirectX::XMFLOAT3 segment_end = Add(Track.Keyframes[next].Position, sphere_offset);
				if (!IsFinite(segment_start) || !IsFinite(segment_end)) { return false; }

				const Vec3d start = ToVec3d(segment_start);
				const Vec3d end = ToVec3d(segment_end);
				const bool teleport = next != i && Track.Keyframes[i].Time == Track.Keyframes[next].Time;
				for (const std::array<DirectX::XMFLOAT3, 3>& triangle : Triangles) {
					const Vec3d v0 = ToVec3d(triangle[0]);
					const Vec3d v1 = ToVec3d(triangle[1]);
					const Vec3d v2 = ToVec3d(triangle[2]);
					if (teleport) {
						// 瞬間移動は出発点と到着点だけを調べる.
						const double start_distance = DistanceSquaredPointTriangle(start, v0, v1, v2);
						const double end_distance = DistanceSquaredPointTriangle(end, v0, v1, v2);
						if (!std::isfinite(start_distance) || !std::isfinite(end_distance) ||
							start_distance < clearance_squared || end_distance < clearance_squared) { return false; }
					}
					else {
						const double distance_squared = DistanceSquaredSegmentTriangle(start, end, v0, v1, v2);
						if (!std::isfinite(distance_squared) || distance_squared < clearance_squared) { return false; }
					}
				}
			}
			return true;
		};

		const CutSceneTrack* baseline_track = find_player_track(InOutEvent);
		if (!baseline_track) { return false; } // 経路を検証できないなら安全とは言わない.
		if (baseline_track->Keyframes.empty()) { return false; }
		for (const CutSceneKeyframe& key : baseline_track->Keyframes) {
			if (!IsFinite(key.Position)) { return false; }
		}
		if (is_path_clear(*baseline_track)) { return true; }

		// 候補は固定順. 全周を回り切れないため、これ以上は探索しない.
		constexpr float CANDIDATE_OFFSETS_DEGREES[] = {
			30.0f, -30.0f, 60.0f, -60.0f, 90.0f, -90.0f,
			120.0f, -120.0f, 150.0f, -150.0f, 180.0f
		};
		constexpr float DEGREES_TO_RADIANS = PI / 180.0f;

		CutSceneEvent candidate{};
		for (const float offset_degrees : CANDIDATE_OFFSETS_DEGREES) {
			if (!Build(In, candidate, offset_degrees * DEGREES_TO_RADIANS)) { continue; }

			const CutSceneTrack* candidate_track = find_player_track(candidate);
			if (!candidate_track || !is_path_clear(*candidate_track)) { continue; }

			InOutEvent = std::move(candidate);
			return true;
		}
		return false;
	}
}
