#include "stdafx.h"
#include "10_Ggraphic/20_Render/Sprite/SpriteRenderer.h"
#include "10_Device/DirectX/DirectX12.h"
#include "00_Game/30_Camera/00_Base/CameraBase.h"
#include "00_Game/30_Camera/99_Manager/CameraManager.h"

// 単体テスト専用のリンク用定義. 描画を呼ぶとテスト失敗にする.
const MyComPtr<ID3D12GraphicsCommandList> DirectX12::GetCommandList() { std::exit(2); }
CameraBase* CameraManager::GetActive() const noexcept { std::exit(2); }
DirectX::XMFLOAT3 CameraBase::GetRight() const noexcept { std::exit(2); }
void SpriteRenderer::DrawEffectQuad(ID3D12Resource*, const DirectX::XMFLOAT3 (&)[4], const DirectX::XMFLOAT4&) { std::exit(2); }
bool SpriteRenderer::DrawEffectQuads(ID3D12Resource*, std::span<const DirectX::XMFLOAT3>,
	std::span<const DirectX::XMFLOAT2>, std::span<const DirectX::XMFLOAT4>, bool) { std::exit(2); }

// ParticleSystem.cpp とリンクし、GPUを初期化せずに発生・更新・解放を検査する.
#include "10_Ggraphic/20_Render/Particle/ParticleSystem.h"
#include <cmath>
#include <cstdint>
#include <iostream>
#include <vector>

namespace {

	constexpr float EPSILON      = 1e-6f;
	constexpr float TEST_DT   = 1.0f / 60.0f;

	// アクティブ粒子のスナップショット(Particleはprivate型のためauto&で受ける).
	struct Snapshot
	{
		float Px = 0.0f; float Py = 0.0f; float Pz = 0.0f;
		float Vx = 0.0f; float Vy = 0.0f; float Vz = 0.0f;
		float LifeTime = 0.0f;
		float Size = 0.0f;
		float GravityScale = 0.0f;
		float R = 0.0f; float G = 0.0f; float B = 0.0f; float A = 0.0f;
	};

	std::vector<Snapshot> Capture(const ParticleSystem& System)
	{
		std::vector<Snapshot> snapshots;
		System.ForEachActiveParticle([&](const auto& Particle) {
			Snapshot s{};
			s.Px = Particle.Position.x; s.Py = Particle.Position.y; s.Pz = Particle.Position.z;
			s.Vx = Particle.Velocity.x; s.Vy = Particle.Velocity.y; s.Vz = Particle.Velocity.z;
			s.LifeTime     = Particle.LifeTime;
			s.Size         = Particle.Size;
			s.GravityScale = Particle.GravityScale;
			s.R = Particle.Color.x; s.G = Particle.Color.y; s.B = Particle.Color.z; s.A = Particle.Color.w;
			snapshots.push_back(s);
		});
		return snapshots;
	}

	bool NearEqual(float A, float B, float Eps = EPSILON)
	{
		return std::fabs(A - B) <= Eps;
	}

} // namespace

int main()
{
	int failures = 0;
	const auto check = [&failures](bool Condition, const char* pLabel) {
		std::cout << (Condition ? "[PASS] " : "[FAIL] ") << pLabel << std::endl;
		if (!Condition) { ++failures; }
	};

	// --- 1: 生成直後はアクティブ0 ---
	{
		ParticleSystem system;
		check(system.GetActiveParticleCount() == 0, "1: 生成直後のアクティブ数は0");
	}

	// --- 2〜6: 発生パラメータの反映(個数/寿命/色・サイズ・重力/初期位置/水平初速) ---
	{
		ParticleSystem system;

		ParticleSystem::EmitterParams params{};
		params.Count       = 5;
		params.SpeedMin    = 1.0f;
		params.SpeedMax    = 4.0f;
		params.LifeTimeMin = 0.4f;
		params.LifeTimeMax = 1.2f;
		params.Size        = 0.25f;
		params.GravityScale = 2.0f;
		params.Color       = { 0.9f, 0.5f, 0.1f, 1.0f };
		system.SetEmitterParams(params);

		const DirectX::XMFLOAT3 origin = { 1.0f, 2.0f, 3.0f };
		system.SpawnHitEffect(origin);

		check(system.GetActiveParticleCount() == 5, "2: 設定したCount(5)どおりに発生する");

		const std::vector<Snapshot> snapshots = Capture(system);
		bool life_ok = true;
		bool prop_ok = true;
		bool pos_ok  = true;
		bool speed_ok = true;
		for (const Snapshot& s : snapshots)
		{
			if (s.LifeTime < params.LifeTimeMin - EPSILON || s.LifeTime > params.LifeTimeMax + EPSILON) { life_ok = false; }
			if (!NearEqual(s.Size, params.Size) || !NearEqual(s.GravityScale, params.GravityScale)) { prop_ok = false; }
			if (!NearEqual(s.R, params.Color.x) || !NearEqual(s.G, params.Color.y) ||
				!NearEqual(s.B, params.Color.z) || !NearEqual(s.A, params.Color.w)) { prop_ok = false; }
			if (!NearEqual(s.Px, origin.x) || !NearEqual(s.Py, origin.y) || !NearEqual(s.Pz, origin.z)) { pos_ok = false; }

			// 放射方向はXZ平面のランダム方位×[SpeedMin, SpeedMax](Y成分は別係数なので水平ノルムで判定).
			const float horizontal_speed = std::sqrt(s.Vx * s.Vx + s.Vz * s.Vz);
			if (horizontal_speed < params.SpeedMin - EPSILON || horizontal_speed > params.SpeedMax + EPSILON) { speed_ok = false; }
		}
		check(life_ok,  "3: 各粒子の寿命が[LifeTimeMin, LifeTimeMax]内");
		check(prop_ok,  "4: 各粒子の色/サイズ/重力係数がパラメータどおり");
		check(pos_ok,   "5: 各粒子の初期位置が発生源座標と一致");
		check(speed_ok, "6: 水平初速のノルムが[SpeedMin, SpeedMax]内");
	}

	// --- 7〜10: 更新積分(寿命減少/重力/位置積分。乱数初期値に依存しない差分検証) ---
	{
		ParticleSystem system;

		ParticleSystem::EmitterParams params{};
		params.Count  = 1;
		params.LifeTimeMin = 1.0f;
		params.LifeTimeMax = 1.0f;
		params.SpeedMin = 3.0f;
		params.SpeedMax = 3.0f;
		params.GravityScale = 2.0f;
		system.SetEmitterParams(params);
		system.SpawnHitEffect({ 0.0f, 0.0f, 0.0f });

		const Snapshot before = Capture(system).front();
		system.Update(TEST_DT);
		const Snapshot after = Capture(system).front();

		check(NearEqual(after.LifeTime, before.LifeTime - TEST_DT), "7: Update(dt)で残り寿命が正確にdt減る");

		// 更新順序は「重力適用→位置積分」(ParticleSystem::Updateの実装順).
		const float expected_vy = before.Vy - 9.8f * before.GravityScale * TEST_DT;
		check(NearEqual(after.Vy, expected_vy), "8: 重力加速度(9.8*GravityScale)が-Y方向へ正確に効く");
		check(NearEqual(after.Vx, before.Vx) && NearEqual(after.Vz, before.Vz), "9: XZ速度は変化しない(空気抵抗なし)");

		check(NearEqual(after.Px, before.Px + before.Vx * TEST_DT) &&
			  NearEqual(after.Pz, before.Pz + before.Vz * TEST_DT) &&
			  NearEqual(after.Py, before.Py + expected_vy * TEST_DT),
			  "10: 位置が速度(重力適用後)×dtで積分される");
	}

	// --- 11〜13: 寿命尽きでの消滅とプール再利用(new/delete無しの証明) ---
	{
		ParticleSystem system;

		ParticleSystem::EmitterParams params{};
		params.Count       = 8;
		params.SpeedMin    = 0.0f;
		params.SpeedMax    = 0.0f;
		params.LifeTimeMin = 0.5f;
		params.LifeTimeMax = 0.5f;
		params.GravityScale = 0.0f;
		system.SetEmitterParams(params);

		system.SpawnHitEffect({ 0.0f, 0.0f, 0.0f });
		std::vector<const void*> first_ptrs;
		system.ForEachActiveParticle([&](const auto& Particle) { first_ptrs.push_back(&Particle); });

		system.Update(0.5f);
		check(system.GetActiveParticleCount() == 0, "11: 寿命尽きた粒子は自動で消滅する");

		system.SpawnHitEffect({ 5.0f, 5.0f, 5.0f });
		bool reused_all = true;
		system.ForEachActiveParticle([&](const auto& Particle) {
			const void* address = &Particle;
			const bool found = std::any_of(first_ptrs.begin(), first_ptrs.end(),
				[address](const void* pFirst) { return pFirst == address; });
			if (!found) { reused_all = false; }
		});
		check(reused_all && system.GetActiveParticleCount() == 8,
			"12: 再発生時は全粒子がプールから再利用される(新規new無し)");

		system.ClearParticles();
		check(system.GetActiveParticleCount() == 0, "13: ClearParticlesですべて消える");

		system.Update(TEST_DT);
		check(system.GetActiveParticleCount() == 0, "14: 空っぽでのUpdateも安全");
	}

	// --- 15: EmitterParams::Resetで既定値へ戻る ---
	{
		ParticleSystem::EmitterParams params{};
		params.Count = 99;
		params.Color = { 0.0f, 0.0f, 0.0f, 0.0f };
		params.Reset();

		const ParticleSystem::EmitterParams defaults{};
		const bool reset_ok = (params.Count == defaults.Count) &&
			(params.SpeedMin == defaults.SpeedMin) && (params.SpeedMax == defaults.SpeedMax) &&
			(params.LifeTimeMin == defaults.LifeTimeMin) && (params.LifeTimeMax == defaults.LifeTimeMax) &&
			(params.Size == defaults.Size) && (params.GravityScale == defaults.GravityScale) &&
			(params.Color.x == defaults.Color.x) && (params.Color.w == defaults.Color.w);
		check(reset_ok, "15: EmitterParams::Reset()で既定値に戻る");
	}

	// --- 16: 描画上限(1024)を超えて発生してもプール管理は破綻しない ---
	// (Draw側で頂点バッファ上限超過分の描画をスキップする設計のため、CPU側では
	//  上限超過の大量発生→一斉消滅が安全に行えることを担保する)
	{
		ParticleSystem system;
		for (int i = 0; i < 100; ++i) // 既定Count=12 × 100回 = 1200 > MAX_BILLBOARD_QUADS(1024).
		{
			system.SpawnHitEffect({ 0.0f, 0.0f, 0.0f });
		}
		const bool spawned = (system.GetActiveParticleCount() == 1200);
		system.Update(10.0f);
		check(spawned && system.GetActiveParticleCount() == 0,
			"16: 同時存在上限(1024)超過の大量発生・全消滅でも破綻しない");
	}

	if (failures == 0)
	{
		std::cout << "ALL TESTS PASSED" << std::endl;
		return 0;
	}

	std::cout << failures << " TEST(S) FAILED" << std::endl;
	return 1;
}
