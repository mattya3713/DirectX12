#pragma once

#include <array>
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <DirectXMath.h>

#include "10_Ggraphic/20_Render/Particle/SlashRibbon.h"
#include "10_Ggraphic/20_Render/Particle/LegacyFinisherEffects.h"
#include "10_Ggraphic/20_Render/Particle/LegacyDodgeWave.h"
#include "10_Ggraphic/20_Render/Particle/LegacyDodgeImpact.h"
#include "99_Utility/ObjectPool/ObjectPool.h"

struct ID3D12Resource;
class SpriteRenderer;

/**********************************************************************************
* @author    : Coder 青龍(せいりゅう).
* @date      : 2026/08/23.
* @brief     : オリジナルパーティクルシステム(CPU更新+ビルボード描画の最小構成).
*            : パーティクル実体はObjectPool経由で生成/破棄される
*            : (毎フレームのnew/deleteは発生しない). ServiceLocator経由で利用する.
*            : 描画パイプライン(PSO等)はプロセス単位で1つ(cpp内の静的状態).
**********************************************************************************/

class ParticleSystem final
{
public:
	struct LegacyHitInstance final
	{
		bool Start(const DirectX::XMFLOAT3& Position, float SpatialScale, bool IsRed, std::uint32_t& RandomState) noexcept
		{
			if (!IsFinite(Position) || !std::isfinite(SpatialScale) || SpatialScale <= 0.0f) { return false; }
			// 2ビューで同じ姿勢と色を使うため、乱数は開始時に確定する.
			LegacyHitInstance next;
			std::uint32_t random = RandomState;
			next.m_Position = {
				Position.x + Range(random, -1.2f, 1.2f) * SpatialScale,
				Position.y + (1.5f + Range(random, -1.2f, 1.2f)) * SpatialScale,
				Position.z + Range(random, -1.2f, 1.2f) * SpatialScale
			};
			if (!IsFinite(next.m_Position)) { return false; }
			const DirectX::XMFLOAT3 euler = {
				Range(random, 0.0f, DirectX::XM_2PI), Range(random, 0.0f, DirectX::XM_2PI), Range(random, 0.0f, DirectX::XM_2PI)
			};
			const DirectX::XMMATRIX parent = DirectX::XMMatrixRotationRollPitchYaw(euler.x, euler.y, euler.z);
			for (size_t i = 0; i < next.m_Sprites.size(); ++i) {
				Sample& sprite = next.m_Sprites[i];
				sprite.Birth = i < 2 ? 0.0f : static_cast<float>(i - 2) * 2.0f;
				sprite.Life = i < 2 ? 20.0f : 10.0f;
				sprite.Acceleration = i == 0 ? 0.05f : (i == 1 ? 0.0f : Range(random, 0.056f, 0.064f));
				if (i == 0) {
					sprite.StartColor = IsRed ? DirectX::XMFLOAT4{ 1.0f, Channel(random, 0, 60), Channel(random, 0, 60), 1.0f } :
						DirectX::XMFLOAT4{ 1.0f, 120.0f / 255.0f, 60.0f / 255.0f, 1.0f };
					sprite.EndColor = { 1.0f, 200.0f / 255.0f, 200.0f / 255.0f, 0.0f };
				}
				else if (i == 1) {
					sprite.StartColor = IsRed ? DirectX::XMFLOAT4{ 1.0f, Channel(random, 0, 20), Channel(random, 0, 20), 200.0f / 255.0f } :
						DirectX::XMFLOAT4{ 1.0f, 1.0f, 100.0f / 255.0f, 200.0f / 255.0f };
					sprite.EndColor = IsRed ? DirectX::XMFLOAT4{ Channel(random, 254, 255), Channel(random, 60, 255), Channel(random, 60, 255), 0.0f } :
						DirectX::XMFLOAT4{ 1.0f, 1.0f, 1.0f, 0.0f };
				}
				else {
					sprite.StartColor = { Channel(random, 215, 255), IsRed ? Channel(random, 60, 184) : Channel(random, 120, 200),
						Channel(random, 60, 140), 200.0f / 255.0f };
					sprite.EndColor = { 1.0f, 1.0f, 1.0f, 0.0f };
				}
				if (i != 1) {
					const float node_z = i == 0 ? -DirectX::XM_PIDIV4 : Range(random, -DirectX::XM_PI, DirectX::XM_PI);
					const DirectX::XMMATRIX rotation = DirectX::XMMatrixMultiply(DirectX::XMMatrixRotationZ(node_z), parent);
					DirectX::XMFLOAT3 axis{};
					DirectX::XMStoreFloat3(&axis, rotation.r[1]);
					const float length = std::sqrt(axis.x * axis.x + axis.y * axis.y);
					if (length > 1.0e-6f) { sprite.RollX = axis.x / length; sprite.RollY = axis.y / length; }
				}
			}
			next.m_SpatialScale = SpatialScale;
			next.m_IsActive = true;
			*this = next;
			RandomState = random;
			return true;
		}

		void Update(float Seconds) noexcept
		{
			if (!m_IsActive || !std::isfinite(Seconds) || Seconds <= 0.0f) { return; }
			if (Seconds >= 20.0f / 60.0f - m_Age) { m_IsActive = false; return; }
			m_Age += Seconds;
		}
		bool IsActive() const noexcept { return m_IsActive; }

		bool WriteQuad(size_t SpriteIndex, const DirectX::XMFLOAT3& CameraRight, const DirectX::XMFLOAT3& CameraUp,
			DirectX::XMFLOAT3 (&Corners)[4], DirectX::XMFLOAT4& Color) const noexcept
		{
			if (!m_IsActive || SpriteIndex >= m_Sprites.size() || !IsFinite(CameraRight) || !IsFinite(CameraUp)) { return false; }
			const DirectX::XMVECTOR basis_cross = DirectX::XMVector3Cross(DirectX::XMLoadFloat3(&CameraRight), DirectX::XMLoadFloat3(&CameraUp));
			const float basis_area = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(basis_cross));
			if (!std::isfinite(basis_area) || basis_area <= 0.0f) { return false; }
			const Sample& sprite = m_Sprites[SpriteIndex];
			const float frames = m_Age * 60.0f - sprite.Birth;
			if (frames < 0.0f || frames >= sprite.Life) { return false; }
			const float width = (SpriteIndex == 1 ? 0.25f * frames : (SpriteIndex == 0 ? 0.8f : 0.5f)) * m_SpatialScale;
			const float height = (SpriteIndex == 1 ? 0.25f * frames : 0.5f * sprite.Acceleration * frames * frames) * m_SpatialScale;
			if (!std::isfinite(width) || !std::isfinite(height) || width <= 0.0f || height <= 0.0f) { return false; }
			const float easing = Ease(frames / sprite.Life, SpriteIndex == 0 ? -30.0f : 0.0f,
				SpriteIndex == 0 ? 30.0f : (SpriteIndex == 1 ? 10.0f : 20.0f));
			const DirectX::XMFLOAT4 color = {
				sprite.StartColor.x + (sprite.EndColor.x - sprite.StartColor.x) * easing,
				sprite.StartColor.y + (sprite.EndColor.y - sprite.StartColor.y) * easing,
				sprite.StartColor.z + (sprite.EndColor.z - sprite.StartColor.z) * easing,
				sprite.StartColor.w + (sprite.EndColor.w - sprite.StartColor.w) * easing
			};
			if (color.w <= 0.0f) { return false; }
			const DirectX::XMFLOAT3 right = {
				(CameraRight.x * sprite.RollY - CameraUp.x * sprite.RollX) * width * 0.5f,
				(CameraRight.y * sprite.RollY - CameraUp.y * sprite.RollX) * width * 0.5f,
				(CameraRight.z * sprite.RollY - CameraUp.z * sprite.RollX) * width * 0.5f
			};
			const DirectX::XMFLOAT3 up = {
				(CameraRight.x * sprite.RollX + CameraUp.x * sprite.RollY) * height * 0.5f,
				(CameraRight.y * sprite.RollX + CameraUp.y * sprite.RollY) * height * 0.5f,
				(CameraRight.z * sprite.RollX + CameraUp.z * sprite.RollY) * height * 0.5f
			};
			const DirectX::XMFLOAT3 corners[4] = {
				{ m_Position.x - right.x + up.x, m_Position.y - right.y + up.y, m_Position.z - right.z + up.z },
				{ m_Position.x + right.x + up.x, m_Position.y + right.y + up.y, m_Position.z + right.z + up.z },
				{ m_Position.x + right.x - up.x, m_Position.y + right.y - up.y, m_Position.z + right.z - up.z },
				{ m_Position.x - right.x - up.x, m_Position.y - right.y - up.y, m_Position.z - right.z - up.z }
			};
			for (const DirectX::XMFLOAT3& corner : corners) { if (!IsFinite(corner)) { return false; } }
			for (size_t i = 0; i < 4; ++i) { Corners[i] = corners[i]; }
			Color = color;
			return true;
		}

	private:
		struct Sample
		{
			float Birth = 0.0f, Life = 20.0f, Acceleration = 0.0f;
			float RollX = 0.0f, RollY = 1.0f;
			DirectX::XMFLOAT4 StartColor{}, EndColor{};
		};
		static bool IsFinite(const DirectX::XMFLOAT3& Value) noexcept
		{
			return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z);
		}
		static std::uint32_t Next(std::uint32_t& State) noexcept
		{
			if (State == 0) { State = 0x6D2B79F5u; }
			State ^= State << 13;
			State ^= State >> 17;
			State ^= State << 5;
			return State;
		}
		static float Range(std::uint32_t& State, float Low, float High) noexcept
		{
			return Low + (High - Low) * (static_cast<float>(Next(State) >> 8) / 16777215.0f);
		}
		static float Channel(std::uint32_t& State, std::uint32_t Low, std::uint32_t High) noexcept
		{
			return static_cast<float>(Low + Next(State) % (High - Low + 1u)) / 255.0f;
		}
		static float Ease(float T, float StartAngle, float EndAngle) noexcept
		{
			const float g1 = std::tan((StartAngle + 45.0f) * DirectX::XM_PI / 180.0f);
			const float g2 = std::tan((EndAngle + 45.0f) * DirectX::XM_PI / 180.0f);
			const float cubic = g1 + g2 - 2.0f;
			const float quadratic = 3.0f - 2.0f * g1 - g2;
			return std::clamp((cubic * T + quadratic) * T * T + g1 * T, 0.0f, 1.0f);
		}
		std::array<Sample, 6> m_Sprites{};
		DirectX::XMFLOAT3 m_Position{};
		float m_SpatialScale = 1.0f, m_Age = 0.0f;
		bool m_IsActive = false;
	};

	ParticleSystem() = default;
	~ParticleSystem() = default;

	ParticleSystem(const ParticleSystem&)            = delete;
	ParticleSystem& operator=(const ParticleSystem&) = delete;

	// パイプライン(ルートシグネチャ/PSO/頂点バッファ)を構築する(MainScene::Createで呼ぶ).
	bool Initialize(struct ID3D12Device* pDevice);

	// 全パーティクルの寿命・速度とスラッシュリボンの寿命を更新する(毎フレーム. 一時停止中は呼ばない).
	void Update(float DeltaTime);

	// アクティブカメラ基準でビルボード描画する(MainScene::Drawのキャラ描画後に呼ぶ).
	void Draw();

	// ヒットエフェクト用の既定emit(現在パラメータで白い粒子が放射状に散る).
	void SpawnHitEffect(const DirectX::XMFLOAT3& Position);
	void SpawnLegacyHitEffect(const DirectX::XMFLOAT3& Contact, float SpatialScale, bool IsRed);
	void SetLegacyHitTextures(ID3D12Resource* pLine, ID3D12Resource* pGlow) noexcept;
	void DrawLegacyHitEffects(SpriteRenderer& Renderer, const DirectX::XMFLOAT3& CameraRight, const DirectX::XMFLOAT3& CameraUp) const;
	bool StartLegacyDodgeWave(const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& Target, float EffectScale) noexcept;
	void ClearLegacyDodgeWave() noexcept { m_LegacyDodgeWave.Clear(); m_LegacyDodgeImpact.Clear(); }
	void SetLegacyDodgeTexture(ID3D12Resource* pLine) noexcept { m_pLegacyDodgeLine = pLine; }
	void DrawLegacyDodgeWave(SpriteRenderer& Renderer, const DirectX::XMFLOAT3& CameraRight, const DirectX::XMFLOAT3& CameraUp);
	void DrawBossLaser(SpriteRenderer& Renderer, const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End,
		float Radius, const DirectX::XMFLOAT3& CameraRight) const;
	void DrawBossGroundRing(SpriteRenderer& Renderer, const DirectX::XMFLOAT3& Center, float Radius,
		DirectX::XMFLOAT4 Color = {0.1f,0.8f,1.0f,0.8f}) const;

	bool StartLegacyFinisherEffects(const DirectX::XMFLOAT3& Position, float WorldUnitScale) noexcept;
	bool TriggerLegacyFinisherFinal(const DirectX::XMFLOAT3& Position, float Elapsed) noexcept;
	bool TriggerLegacyFinisherFinish(const DirectX::XMFLOAT3& Position, float Elapsed) noexcept;
	void SetLegacyFinisherElapsed(float Elapsed) noexcept;
	void SetLegacyFinisherTextures(ID3D12Resource* pLaser, ID3D12Resource* pAurora, ID3D12Resource* pParticle) noexcept;
	const LegacyFinisherEffects& GetLegacyFinisherEffects() const noexcept { return m_LegacyFinisherEffects; }
	void DrawLegacyFinisherEffects(SpriteRenderer& Renderer, const DirectX::XMFLOAT3& CameraRight,
		const DirectX::XMFLOAT3& CameraUp, bool RingsEnabled = true);

	// 全パーティクルを消す(EditorのStop/Reset用).
	void ClearParticles();

public: // Editor用のパラメータアクセス.
	// 発生パラメータ(Editorで編集・JSONプリセット保存対象).
	struct EmitterParams
	{
		int               Count        = 12;
		float             SpeedMin     = 2.0f;
		float             SpeedMax     = 5.0f;
		float             LifeTimeMin  = 0.25f;
		float             LifeTimeMax  = 0.5f;
		float             Size         = 0.08f;
		float             GravityScale = 0.5f;
		DirectX::XMFLOAT4 Color        = { 1.0f, 1.0f, 1.0f, 1.0f };
		std::string       TextureName; // 将来のテクスチャ適用用(v1は保存のみ. 描画未対応).

		void Reset()
		{
			*this = EmitterParams{};
		}
	};

	// 発生パラメータの設定.
	const EmitterParams& GetEmitterParams() const noexcept { return m_Params; }
	void SetEmitterParams(const EmitterParams& Params) { m_Params = Params; }

	// 指定パラメータで1回emitする(Editorの現在パラメータは上書きしない).
	void SpawnEffect(const DirectX::XMFLOAT3& Position, const EmitterParams& Params) { Emit(Position, Params); }

	// 撃破演出用のスラッシュリボンを1本出す(空きスロットが無ければ何もしない).
	void SpawnSlash(const DirectX::XMFLOAT3& Center, const DirectX::XMFLOAT3& Normal, float RollRadians,
		float Radius, float Width, const DirectX::XMFLOAT4& Color, float Lifetime);
	bool SpawnMovingSlash(const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& Target,
		float Radius, float Width, const DirectX::XMFLOAT4& Color, float Lifetime);
#if _DEBUG
	bool TryGetMovingSlashDebugSample(size_t Index, DirectX::XMFLOAT3& Center, float& Remaining) const noexcept;
#endif

private:
	// プール管理されるパーティクル実体.
	struct Particle
	{
		DirectX::XMFLOAT3 Position{ 0.0f, 0.0f, 0.0f };
		DirectX::XMFLOAT3 Velocity{ 0.0f, 0.0f, 0.0f };
		DirectX::XMFLOAT4 Color{ 1.0f, 1.0f, 1.0f, 1.0f };
		float             LifeTime     = 0.0f; // 残り寿命(0以下=死んでいる).
		float             MaxLifeTime  = 1.0f; // 初期寿命(フェード計算用).
		float             Size         = 0.1f;
		float             GravityScale = 0.0f;

		// ObjectPoolのAcquire時に自動呼び出しされる初期化(ObjectPool側の規約).
		void Reset()
		{
			Position     = { 0.0f, 0.0f, 0.0f };
			Velocity     = { 0.0f, 0.0f, 0.0f };
			Color        = { 1.0f, 1.0f, 1.0f, 1.0f };
			LifeTime     = 0.0f;
			MaxLifeTime  = 1.0f;
			Size         = 0.1f;
			GravityScale = 0.0f;
		}
	};

private:
	void Emit(const DirectX::XMFLOAT3& Position, const EmitterParams& Params);

	static constexpr size_t kMaxParticles = 1024; // 同時存在上限.

	// スラッシュリボンは寿命管理だけをここで持つ(頂点は既存の動的頂点バッファへ直接書く).
	static constexpr int kSlashRibbonCapacity = 16;

	ObjectPool<Particle> m_Pool;   // パーティクル実体のプール(new/deleteなし).
	EmitterParams        m_Params; // 現在の発生パラメータ(Editorから変更される).
	std::array<SlashRibbon, kSlashRibbonCapacity> m_SlashRibbons{};
	std::array<LegacyHitInstance, 24> m_LegacyHits{};
	std::uint32_t m_LegacyHitRandomState = 0x6D2B79F5u;
	// DirectX12のテクスチャキャッシュが所有する.
	ID3D12Resource* m_pLegacyHitLine = nullptr;
	ID3D12Resource* m_pLegacyHitGlow = nullptr;

	LegacyFinisherEffects m_LegacyFinisherEffects{};
	LegacyDodgeWave m_LegacyDodgeWave{};
	LegacyDodgeImpact m_LegacyDodgeImpact{};
	std::uint32_t m_LegacyDodgeRandomState = 0x78B3D52Fu;
	ID3D12Resource* m_pLegacyDodgeLine = nullptr;
	// Rendererが即時コピーするため、材質・ビュー間で同じ領域を再利用できる.
	std::array<DirectX::XMFLOAT3, LegacyFinisherEffects::kMaxVertices> m_LegacyFinisherPositions{};
	std::array<DirectX::XMFLOAT2, LegacyFinisherEffects::kMaxVertices> m_LegacyFinisherUvs{};
	std::array<DirectX::XMFLOAT4, LegacyFinisherEffects::kMaxVertices> m_LegacyFinisherColors{};
	// DirectX12のテクスチャキャッシュが所有する.
	ID3D12Resource* m_pLegacyFinisherLaser = nullptr;
	ID3D12Resource* m_pLegacyFinisherAurora = nullptr;
	ID3D12Resource* m_pLegacyFinisherParticle = nullptr;
};
