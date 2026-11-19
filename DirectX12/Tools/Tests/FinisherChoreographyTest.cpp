#include "00_Game/80_CutScene/FinisherChoreography.h"

#include <array>
#include <cmath>
#include <limits>
#include <vector>

int main()
{
	FinisherChoreography::Snapshot snapshot{};
	snapshot.Player.Position = { 0.0f, 0.0f, -5.0f };
	snapshot.Boss.Position = { 0.0f, 0.0f, 0.0f };
	snapshot.PlayerSphere = { 0.0f, 1.0f, -5.0f, 0.5f };
	snapshot.BossSphere = { 0.0f, 2.0f, 0.0f, 1.5f };
	snapshot.BurstCount = FinisherChoreography::MakeBurstTimes(snapshot.BurstTimes);
	CutSceneEvent event{};
	if (!FinisherChoreography::Build(snapshot, event)) { return 1; }
	if (event.Tracks.size() != 13 || event.TotalDuration != snapshot.FinalSlashTime + 2.0f) { return 2; }
	const auto& track = event.Tracks.front();
	if (track.Type != eCutSceneTrackType::SkinMesh || track.TargetKey != "Player" || track.Keyframes.empty()) { return 3; }
	const auto& camera_track = event.Tracks[1];
	if (camera_track.Type != eCutSceneTrackType::Camera || camera_track.Keyframes.empty() ||
		camera_track.Keyframes.back().Time != event.TotalDuration) { return 20; }
	for (int i = 0; i < snapshot.BurstCount; ++i) {
		const auto& sound_track = event.Tracks[2 + static_cast<std::size_t>(i)];
		const char* expected_sound = i < FinisherChoreography::RUSH_STRIKE_COUNT ? "se_finisher_legacy_hit" : "se_finisher_legacy_final";
		if (sound_track.Type != eCutSceneTrackType::Sound || sound_track.SoundName != expected_sound || sound_track.IsLoopSound ||
			sound_track.Keyframes.size() != 1 || sound_track.Keyframes.front().Time != snapshot.BurstTimes[i]) { return 21; }
	}
	const DirectX::XMFLOAT3 a{ -1.0f, 0.0f, 0.0f }, b{ 1.0f, 0.0f, 0.0f };
	const DirectX::XMFLOAT3 v0{ 0.0f, -1.0f, -1.0f }, v1{ 0.0f, 1.0f, -1.0f }, v2{ 0.0f, 0.0f, 1.0f };
	if (FinisherChoreography::DistanceSquaredSegmentTriangle(a, b, v0, v1, v2) > 1.0e-10) { return 4; }
	const DirectX::XMFLOAT3 c{ -1.0f, 0.0f, 4.0f }, d{ 1.0f, 0.0f, 4.0f };
	if (!(FinisherChoreography::DistanceSquaredSegmentTriangle(c, d, v0, v1, v2) > 0.0)) { return 5; }
	const FinisherChoreography::Vec3d p1{ 0.0, 0.0, 0.0 }, q1{ 1.0e8, 0.0, 0.0 };
	const FinisherChoreography::Vec3d p2{ 0.0, 0.025, 0.0 }, q2{ 1.0e8, -0.025, 0.0 };
	if (FinisherChoreography::DistanceSquaredSegmentSegment(p1, q1, p2, q2) > 1.0e-12) { return 13; }
	const FinisherChoreography::Vec3d p3{ 1.0e6, 0.025, 0.0 }, q3{ 1.01e8, -0.025, 0.0 };
	if (FinisherChoreography::DistanceSquaredSegmentSegment(p1, q1, p3, q3) > 1.0e-12) { return 14; }
	const FinisherChoreography::Vec3d p4{ 0.0, 0.025, 0.0 }, q4{ 1.0e8, 0.025, 0.0 };
	if (std::fabs(FinisherChoreography::DistanceSquaredSegmentSegment(p1, q1, p4, q4) - 0.000625) > 1.0e-12) { return 15; }
	std::vector<std::array<DirectX::XMFLOAT3, 3>> triangles{};
	if (!FinisherChoreography::FitStaticClearance(snapshot, triangles, event)) { return 6; }
	triangles.push_back({ v0, v1, v2 });
	CutSceneEvent noPlayer{};
	if (FinisherChoreography::FitStaticClearance(snapshot, triangles, noPlayer)) { return 7; }
	FinisherChoreography::Snapshot teleportSnapshot{};
	teleportSnapshot.PlayerSphere = { 0.0f, 0.0f, 0.0f, 0.1f };
	CutSceneEvent teleportEvent{};
	CutSceneTrack teleportTrack{};
	teleportTrack.Type = eCutSceneTrackType::SkinMesh;
	teleportTrack.TargetKey = "Player";
	CutSceneKeyframe first{}, second{};
	first.Position = a;
	second.Position = b;
	teleportTrack.Keyframes = { first, second };
	teleportEvent.Tracks.push_back(teleportTrack);
	if (!FinisherChoreography::FitStaticClearance(teleportSnapshot, triangles, teleportEvent)) { return 9; }
	// 同じ座標でも、時間差のある移動は途中の壁と衝突する.
	auto& end_key = teleportEvent.Tracks.front().Keyframes.back();
	end_key.Time = 1.0f;
	if (FinisherChoreography::FitStaticClearance(teleportSnapshot, triangles, teleportEvent)) { return 22; }
	// 瞬間移動でも、到着点が壁と重なる場合は通れない.
	end_key.Time = 0.0f;
	end_key.Position = { 0.0f, 0.0f, 0.0f };
	if (FinisherChoreography::FitStaticClearance(teleportSnapshot, triangles, teleportEvent)) { return 23; }
	// 元の経路が塞がれた場合、生成した代替経路に切り替わる.
	CutSceneEvent blockedEvent{};
	CutSceneTrack blockedTrack{};
	blockedTrack.Type = eCutSceneTrackType::SkinMesh;
	blockedTrack.TargetKey = "Player";
	CutSceneKeyframe blockedKey{};
	blockedKey.Position = { 100.0f, 0.0f, 0.0f };
	blockedTrack.Keyframes.push_back(blockedKey);
	blockedEvent.Tracks.push_back(blockedTrack);
	const std::vector<std::array<DirectX::XMFLOAT3, 3>> distantWall{
		{ DirectX::XMFLOAT3{ 100.0f, -2.0f, -2.0f }, DirectX::XMFLOAT3{ 100.0f, 4.0f, -2.0f },
		  DirectX::XMFLOAT3{ 100.0f, 1.0f, 2.0f } }
	};
	if (!FinisherChoreography::FitStaticClearance(snapshot, distantWall, blockedEvent)) { return 16; }
	if (blockedEvent.Tracks.size() != 13 || blockedEvent.Tracks.front().Keyframes.size() <= 1) { return 17; }
	if (!FinisherChoreography::FitStaticClearance(snapshot, distantWall, blockedEvent)) { return 18; }
	FinisherChoreography::Snapshot smallSnapshot{};
	smallSnapshot.PlayerSphere = { 0.0f, 0.0f, 0.0f, 1.0e-6f };
	CutSceneEvent smallEvent{};
	CutSceneTrack smallTrack{};
	smallTrack.Type = eCutSceneTrackType::SkinMesh;
	smallTrack.TargetKey = "Player";
	smallTrack.Keyframes.emplace_back();
	smallEvent.Tracks.push_back(smallTrack);
	if (FinisherChoreography::FitStaticClearance(smallSnapshot, triangles, smallEvent)) { return 10; }
	smallEvent.Tracks[0].Keyframes[0].Position.x = 0.5e-6f;
	if (FinisherChoreography::FitStaticClearance(smallSnapshot, triangles, smallEvent)) { return 11; }
	smallEvent.Tracks[0].Keyframes[0].Position.x = smallSnapshot.PlayerSphere.w;
	if (!FinisherChoreography::FitStaticClearance(smallSnapshot, triangles, smallEvent)) { return 12; }
	triangles[0][0].x = std::numeric_limits<float>::quiet_NaN();
	if (FinisherChoreography::FitStaticClearance(snapshot, triangles, event)) { return 8; }
	return 0;
}
