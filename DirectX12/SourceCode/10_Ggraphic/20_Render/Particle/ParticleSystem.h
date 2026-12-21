#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
#include <DirectXMath.h>

#include "10_Ggraphic/20_Render/Particle/SlashRibbon.h"
#include "10_Ggraphic/20_Render/Particle/LegacyFinisherEffects.h"
#include "10_Ggraphic/20_Render/Particle/LegacyDodgeWave.h"
#include "10_Ggraphic/20_Render/Particle/LegacyDodgeImpact.h"
#include "99_Utility/ObjectPool/ObjectPool.h"

struct ID3D12Resource;
class SpriteRenderer;

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/08/23.
* @brief     : オリジナルパーティクルシステム(CPU更新+ビルボード描画の最小構成).
*            : パーティクル実体はObjectPoolで再利用し、不足時は追加確保する.
*            : ServiceLocator経由で利用する.
*            : 描画パイプライン(PSO等)はプロセス単位で1つ(cpp内の静的状態).
**********************************************************************************/

class ParticleSystem final
{
public:
	/**********************************************************************************
	* @author    : mattya3713.
	* @date      : 2026/11/02.
	* @brief     : ヒット演出一回分のスプライトと経過時間を保持する.
	**********************************************************************************/
	struct LegacyHitInstance final
	{
		LegacyHitInstance() noexcept;

		/**********************************************************
		* @brief     : ヒット演出の初期姿勢と色を決める.
		* @param[in] : Position 接触点のワールド座標.
		* @param[in] : SpatialScale 演出の拡大率.
		* @param[in] : IsRed 赤系の色を使うか.
		* @param[in,out] : RandomState 乱数の状態.
		* @return    : bool 開始できた場合はtrue.
		**********************************************************/
		bool Start(const DirectX::XMFLOAT3& Position, float SpatialScale, bool IsRed, std::uint32_t& RandomState) noexcept;

		void Update(float Seconds) noexcept;
		bool IsActive() const noexcept { return m_IsActive; }

		/**********************************************************
		* @brief     : 指定したスプライトの頂点と色を作る.
		* @param[in] : SpriteIndex スプライトの番号.
		* @param[in] : CameraRight カメラの右方向.
		* @param[in] : CameraUp カメラの上方向.
		* @param[out]: Corners 四角形の頂点.
		* @param[out]: Color 四角形の色.
		* @return    : bool 描画できる頂点を取得した場合はtrue.
		**********************************************************/
		bool WriteQuad(size_t SpriteIndex, const DirectX::XMFLOAT3& CameraRight, const DirectX::XMFLOAT3& CameraUp,
			DirectX::XMFLOAT3 (&Corners)[4], DirectX::XMFLOAT4& Color) const noexcept;

	private:
		struct Sample final
		{
			Sample() noexcept
				: Birth        { 0.0f }
				, Life         { 20.0f }
				, Acceleration { 0.0f }
				, RollX        { 0.0f }
				, RollY        { 1.0f }
				, StartColor   {}
				, EndColor     {}
			{
			}

			float Birth;
			float Life;
			float Acceleration;
			float RollX;
			float RollY;
			DirectX::XMFLOAT4 StartColor;
			DirectX::XMFLOAT4 EndColor;
		};
		static bool IsFinite(const DirectX::XMFLOAT3& Value) noexcept;
		static std::uint32_t Next(std::uint32_t& State) noexcept;
		/**********************************************************
		* @brief     : 指定範囲の実数を生成する.
		* @param[in,out] : State 乱数の状態.
		* @param[in] : Low 下限.
		* @param[in] : High 上限.
		* @return    : float 生成した値.
		**********************************************************/
		static float Range(std::uint32_t& State, float Low, float High) noexcept;
		/**********************************************************
		* @brief     : 指定範囲から色成分を生成する.
		* @param[in,out] : State 乱数の状態.
		* @param[in] : Low 8ビット色の下限.
		* @param[in] : High 8ビット色の上限.
		* @return    : float 0〜1へ変換した色成分.
		**********************************************************/
		static float Channel(std::uint32_t& State, std::uint32_t Low, std::uint32_t High) noexcept;
		/**********************************************************
		* @brief     : 色の補間率を求める.
		* @param[in] : T 現在の進み具合.
		* @param[in] : StartAngle 開始角(度).
		* @param[in] : EndAngle 終了角(度).
		* @return    : float 0〜1の補間率.
		**********************************************************/
		static float Ease(float T, float StartAngle, float EndAngle) noexcept;
		std::array<Sample, 6> m_Sprites;
		DirectX::XMFLOAT3 m_Position;
		float m_SpatialScale;
		float m_Age;
		bool m_IsActive;
	};

	ParticleSystem();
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

	// テストと統計用に粒子数と読み取り専用の走査を提供する. 走査中の発生・解放は禁止.
	std::size_t GetActiveParticleCount() const noexcept { return m_Pool.GetActiveCount(); }
	template<typename Func>
	void ForEachActiveParticle(Func&& Func_) const { m_Pool.ForEachActive(std::forward<Func>(Func_)); }

private:
	// プール管理されるパーティクル実体.
	struct Particle
	{
		Particle() noexcept
			: Position     { 0.0f, 0.0f, 0.0f }
			, Velocity     { 0.0f, 0.0f, 0.0f }
			, Color        { 1.0f, 1.0f, 1.0f, 1.0f }
			, LifeTime     { 0.0f }
			, MaxLifeTime  { 1.0f }
			, Size         { 0.1f }
			, GravityScale { 0.0f }
		{
		}

		// プールから取得するときに初期値へ戻す.
		void Reset() noexcept { *this = Particle{}; }

		DirectX::XMFLOAT3 Position; // 位置.
		DirectX::XMFLOAT3 Velocity; // 速度.
		DirectX::XMFLOAT4 Color;    // 色.
		float LifeTime;     // 残り寿命(0以下で消滅).
		float MaxLifeTime;  // 初期寿命(フェード計算用).
		float Size;         // 大きさ.
		float GravityScale; // 重力の倍率.
	};

private:
	// 走査後にキュー内のパーティクルを返却する.
	void ReleaseQueuedParticles();
	void Emit(const DirectX::XMFLOAT3& Position, const EmitterParams& Params);

	// スラッシュリボンは寿命管理だけをここで持つ(頂点は既存の動的頂点バッファへ直接書く).
	static constexpr int SLASH_RIBBON_CAPACITY = 16;

	ObjectPool<Particle> m_Pool; // パーティクル実体のプール.
	std::vector<Particle*> m_ParticlesToRelease; // 走査後に返すパーティクル.
	EmitterParams        m_Params; // 現在の発生パラメータ(Editorから変更される).
	std::array<SlashRibbon, SLASH_RIBBON_CAPACITY> m_SlashRibbons;
	std::array<LegacyHitInstance, 24> m_LegacyHits;
	std::uint32_t m_LegacyHitRandomState;
	// DirectX12のテクスチャキャッシュが所有する.
	ID3D12Resource* m_pLegacyHitLine;
	ID3D12Resource* m_pLegacyHitGlow;

	LegacyFinisherEffects m_LegacyFinisherEffects;
	LegacyDodgeWave m_LegacyDodgeWave;
	LegacyDodgeImpact m_LegacyDodgeImpact;
	std::uint32_t m_LegacyDodgeRandomState;
	ID3D12Resource* m_pLegacyDodgeLine;
	// Rendererが即時コピーするため、材質・ビュー間で同じ領域を再利用できる.
	std::array<DirectX::XMFLOAT3, LegacyFinisherEffects::MAX_VERTICES> m_LegacyFinisherPositions;
	std::array<DirectX::XMFLOAT2, LegacyFinisherEffects::MAX_VERTICES> m_LegacyFinisherUvs;
	std::array<DirectX::XMFLOAT4, LegacyFinisherEffects::MAX_VERTICES> m_LegacyFinisherColors;
	// DirectX12のテクスチャキャッシュが所有する.
	ID3D12Resource* m_pLegacyFinisherLaser;
	ID3D12Resource* m_pLegacyFinisherAurora;
	ID3D12Resource* m_pLegacyFinisherParticle;
};
