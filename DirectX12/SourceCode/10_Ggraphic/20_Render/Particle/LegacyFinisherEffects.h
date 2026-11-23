#pragma once

#include <DirectXMath.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

/**********************************************************************************
* @author    : mattya3713.
* @date      : 2026/10/24.
* @brief     : 必殺技のエフェクト形状を生成する.
**********************************************************************************/
class LegacyFinisherEffects final
{
public:
	enum class Texture { Laser, Aurora, Particle };
	static constexpr std::size_t MAX_QUADS = 19230;
	static constexpr std::size_t MAX_VERTICES = MAX_QUADS * 4;

public:
	LegacyFinisherEffects() noexcept
		: m_Beams          {}
		, m_Rings          {}
		, m_Finals         {}
		, m_Sparks         {}
		, m_Position       {}
		, m_FinalPosition  {}
		, m_FinishPosition {}
		, m_FinalBirth     {}
		, m_Unit           { 0.0f }
		, m_Elapsed        { 0.0f }
		, m_FinishBirth    { 0.0f }
		, m_Random         { 0x6d2b79f5u }
		, m_IsStarted      { false }
		, m_FinalTriggered { false }
		, m_SecondBorn     { false }
		, m_FinishTriggered { false }
	{
	}

	/**********************************************************
	* @brief     : 開始する.
	* @param[in] : Position       発生位置.
	* @param[in] : WorldUnitScale ワールド単位への倍率.
	* @return    : bool           開始できた場合はtrue.
	**********************************************************/
	bool Start(const DirectX::XMFLOAT3& Position, float WorldUnitScale) noexcept
	{
		if (!ValidSpawn(Position, WorldUnitScale)) { return false; }
		// 前回の発生状態を戻す.
		m_Position = Position;
		m_Unit = WorldUnitScale;
		m_Elapsed = 0.0f;
		m_IsStarted = true;
		m_FinalTriggered = false;
		m_SecondBorn = false;
		m_FinalPosition = {};
		m_FinalBirth = {};
		m_FinishTriggered = false;
		m_FinishPosition = {};
		m_FinishBirth = 0.0f;
		m_Random = 0x6d2b79f5u;
		// 開始時の光線とリングを用意する.
		float birth = 0.0f;
		for (Beam& beam : m_Beams) {
			beam.Birth = birth;
			beam.Position = { Random(-5.0f, 5.0f), Random(-5.0f, 5.0f), Random(-5.0f, 5.0f) };
			beam.Rotation = { Radians(Random(-90.0f, 90.0f)), 0.0f, Radians(Random(-90.0f, 90.0f)) };
			birth += Random(0.00001f, 1.7f);
		}
		birth = 0.0f;
		for (Ring& ring : m_Rings) {
			ring.Birth = birth;
			ring.Rotation = { Radians(Random(181.2f, 356.0f)), Radians(Random(-360.0f, 360.0f)), 0.0f };
			birth += Random(0.00001f, 6.10001f);
		}
		// 最終斬撃のリングと粒子を用意する.
		for (FinalSamples& final : m_Finals) {
			for (std::size_t i = 0; i < final.Rings.size(); ++i) {
				const bool red = i >= 10;
				final.Rings[i].Birth = static_cast<float>(i % 10) * 0.00001f;
				final.Rings[i].Rotation = red ? DirectX::XMFLOAT3{ Radians(-65.8f), Radians(-84.6f), Radians(Random(-301.0f, 301.0f)) } :
					DirectX::XMFLOAT3{ Radians(45.7f), Radians(-217.3f), Radians(Random(-305.3f, 305.3f)) };
			}
			for (Glow& glow : final.Particles) {
				glow.Position = { Random(-10.0f, 10.0f), Random(-5.0f, 5.0f), Random(-10.0f, 10.0f) };
				glow.Velocity = { Random(-0.003f, 0.003f), Random(-0.003f, 0.003f), Random(-0.003f, 0.003f) };
				glow.Size = Random(0.3f, 0.32f);
				glow.End = { RandomColor(102,164), RandomColor(23,38), RandomColor(23,38), 0.0f };
			}
		}
		// 既存Special/Special2のサンプル順を変えない.
		for (SparkSample& spark : m_Sparks) {
			spark.Rotation = { Radians(Random(-180.0f,180.0f)), Radians(Random(-180.0f,180.0f)), Radians(Random(-180.0f,180.0f)) };
			spark.Life = static_cast<float>(20u + NextRandom() % 11u);
			spark.StartY = Random(0.25f,1.75f);
			spark.EndY = Random(0.0f,4.0f);
			spark.SmallColor = { 1.0f,RandomColor(64,192),RandomColor(32,96),1.0f };
			spark.LargeColor = { 1.0f,RandomColor(64,192),RandomColor(32,96),50.0f/255.0f };
		}
		return true;
	}

	/**********************************************************
	* @brief     : 最終斬撃のエフェクトを開始する.
	* @param[in] : Position 発生位置.
	* @param[in] : Elapsed  開始からの経過時間(秒).
	* @return    : bool     開始できた場合はtrue.
	**********************************************************/
	bool TriggerFinal(const DirectX::XMFLOAT3& Position, float Elapsed) noexcept
	{
		if (!m_IsStarted || m_FinalTriggered || !std::isfinite(Elapsed) || Elapsed < m_Elapsed ||
			!ValidSpawn(Position, m_Unit)) { return false; }
		m_FinalPosition = Position;
		m_FinalBirth[0] = Elapsed;
		m_Elapsed = Elapsed;
		m_FinalTriggered = true;
		return true;
	}

	/**********************************************************
	* @brief     : 締めのエフェクトを開始する.
	* @param[in] : Position 発生位置.
	* @param[in] : Elapsed  開始からの経過時間(秒).
	* @return    : bool     開始できた場合はtrue.
	**********************************************************/
	bool TriggerFinish(const DirectX::XMFLOAT3& Position, float Elapsed) noexcept
	{
		if (!m_IsStarted || !m_FinalTriggered || m_FinishTriggered || !std::isfinite(Elapsed) ||
			Elapsed < m_Elapsed || !ValidSpawn(Position,m_Unit)) { return false; }
		m_FinishPosition = Position;
		m_FinishBirth = Elapsed;
		m_FinishTriggered = true;
		SetElapsed(Elapsed);
		return true;
	}

	bool IsFinishTriggered() const noexcept { return m_FinishTriggered; }
	bool IsStarted() const noexcept { return m_IsStarted; }
	std::size_t CountFinishQuads() const noexcept
	{
		if (!m_FinishTriggered) { return 0; }
		std::size_t count = 0;
		for (std::size_t i = 0; i < m_Sparks.size(); ++i) {
			const float birth = static_cast<float>(i)*0.01f;
			if (FinishAge(birth,80.0f) >= 0.0f) { ++count; }
			if (FinishAge(birth,30.0f) >= 0.0f) { ++count; }
		}
		return count;
	}

	/**********************************************************
	* @brief     : 経過時間を更新する.
	* @param[in] : Seconds 開始からの経過時間(秒).
	**********************************************************/
	// 時間を戻す指定は受け付けない.
	void SetElapsed(float Seconds) noexcept
	{
		if (!m_IsStarted || !std::isfinite(Seconds) || Seconds < 0.0f || Seconds < m_Elapsed) { return; }
		if (m_FinalTriggered && !m_SecondBorn && Seconds > m_FinalBirth[0]) {
			m_FinalBirth[1] = Seconds;
			m_SecondBorn = true;
		}
		m_Elapsed = Seconds;
	}

	// 描画を止める. 頂点生成用のサンプルは次のStartで上書きする.
	void Clear() noexcept
	{
		m_IsStarted = false;
		m_FinalTriggered = false;
		m_SecondBorn = false;
		m_FinishTriggered = false;
	}
	bool IsActive() const noexcept
	{
		return CountQuads(Texture::Laser) != 0 || CountQuads(Texture::Aurora) != 0 || CountQuads(Texture::Particle) != 0;
	}

	// 素材ごとに描画する四角形の数を求める.
	std::size_t CountQuads(Texture Material) const noexcept
	{
		if (!m_IsStarted) { return 0; }
		std::size_t count = 0;
		if (Material == Texture::Laser) {
			for (const Beam& beam : m_Beams) { if (beam.Birth < 190.0f && Age(0.0f, beam.Birth, 180.0f) >= 0.0f) { ++count; } }
		}
		else if (Material == Texture::Aurora) {
			for (const Ring& ring : m_Rings) { if (ring.Birth < 190.0f && Age(0.0f, ring.Birth, 180.0f) >= 0.0f) { count += 200; } }
			for (std::size_t spawn = 0; spawn < FinalCount(); ++spawn) {
				for (const Ring& ring : m_Finals[spawn].Rings) { if (Age(m_FinalBirth[spawn], ring.Birth, 120.0f) >= 0.0f) { count += 200; } }
			}
		}
		else if (Material == Texture::Particle) {
			for (std::size_t spawn = 0; spawn < FinalCount(); ++spawn) {
				for (std::size_t i = 0; i < m_Finals[spawn].Particles.size(); ++i) { if (Age(m_FinalBirth[spawn], static_cast<float>(i) * 0.00001f, 110.0f) >= 0.0f) { ++count; } }
			}
			count += CountFinishQuads();
		}
		return count;
	}

	/**********************************************************
	* @brief      : 指定素材の頂点を書き出す.
	* @param[in]  : Material    素材の種類.
	* @param[out] : Positions   位置の出力先.
	* @param[out] : Uvs         UVの出力先.
	* @param[out] : Colors      色の出力先.
	* @param[in]  : CameraRight カメラの右方向.
	* @param[in]  : CameraUp    カメラの上方向.
	* @return     : std::size_t  書き出した頂点数.
	**********************************************************/
	// 出力先は同じ長さで、CountQuadsの4倍以上が必要.
	std::size_t WriteQuads(Texture Material, std::span<DirectX::XMFLOAT3> Positions,
		std::span<DirectX::XMFLOAT2> Uvs, std::span<DirectX::XMFLOAT4> Colors,
		const DirectX::XMFLOAT3& CameraRight, const DirectX::XMFLOAT3& CameraUp) const noexcept
	{
		const std::size_t vertices = CountQuads(Material) * 4;
		if (vertices == 0) { return 0; }
		DirectX::XMFLOAT3 right{}, up{}, forward{};
		if (Positions.size() != Uvs.size() || Positions.size() != Colors.size() || Positions.size() < vertices ||
			!Normalize(CameraRight, right) || !Normalize(CameraUp, up) || !Normalize(Cross(right, up), forward)) { return 0; }
		std::size_t written = 0;
		const auto quad = [&](const DirectX::XMFLOAT3 (&points)[4], const DirectX::XMFLOAT4 (&colors)[4],
			float u0, float u1, float v0, float v1) {
			const DirectX::XMFLOAT2 uv[4] = { {u0,v0}, {u1,v0}, {u1,v1}, {u0,v1} };
			for (std::size_t i = 0; i < 4; ++i) { Positions[written] = points[i]; Uvs[written] = uv[i]; Colors[written++] = colors[i]; }
		};
		const auto sprite = [&](const DirectX::XMFLOAT3& center, const DirectX::XMFLOAT3& r,
			const DirectX::XMFLOAT3& u, float width, float height, const DirectX::XMFLOAT4& color) {
			const DirectX::XMFLOAT3 points[4] = {
				Offset(center,r,-width*.5f,u,height*.5f), Offset(center,r,width*.5f,u,height*.5f),
				Offset(center,r,width*.5f,u,-height*.5f), Offset(center,r,-width*.5f,u,-height*.5f) };
			const DirectX::XMFLOAT4 colors[4] = { color,color,color,color };
			quad(points, colors, 0.0f, 1.0f, 0.0f, 1.0f);
		};
		const auto ring_geometry = [&](const Ring& ring, float age, float effect_scale, const DirectX::XMFLOAT3& position, int profile) {
			const bool startup = profile == 0;
			const bool red = profile == 2;
			const float t = age / (startup ? 180.0f : 120.0f);
			const float scale = effect_scale * (startup ? 5.0f * (1.0f-t) : 1.0f + ((red ? 3.0f : 6.0f)-1.0f) * Ease(t));
			const float outer = (startup ? 10.0f : (red ? 14.3f : 11.7f)) * t;
			const float inner = 0.07f * age;
			const float radii[3] = { outer, inner + (outer-inner)*0.9f, inner };
			const DirectX::XMFLOAT4 colors[3] = {
				startup ? Rgba(255,255,255,255) : (red ? Rgba(215,92,92,255) : Rgba(169,204,255,255)),
				startup ? Rgba(45,134,140,248) : (red ? Rgba(8,2,2,218) : Rgba(99,78,78,218)),
				startup ? Rgba(0,21,119,255) : (red ? Rgba(255,0,0,19) : Rgba(0,226,255,117)) };
			const DirectX::XMMATRIX rotation = Rotation(ring.Rotation);
			const DirectX::XMFLOAT3 center{ position.x, position.y + 0.2f*effect_scale, position.z };
			const auto sector_points = [&](std::size_t sector) {
				const float angle = DirectX::XM_PIDIV2 + DirectX::XM_2PI * static_cast<float>(sector % 100) / 100.0f;
				const float cosine = std::cos(angle);
				const float sine = std::sin(angle);
				std::array<DirectX::XMFLOAT3, 3> points{};
				for (std::size_t row = 0; row < points.size(); ++row) {
					DirectX::XMFLOAT3 transformed{};
					DirectX::XMStoreFloat3(&transformed, DirectX::XMVector3TransformNormal(
						DirectX::XMVectorSet(cosine*radii[row]*scale, sine*radii[row]*scale, 0.0f, 0.0f), rotation));
					points[row] = { center.x+transformed.x, center.y+transformed.y, center.z+transformed.z };
				}
				return points;
			};

			// 隣の区画と輪の継ぎ目で頂点座標を使い回す.
			const auto first_points = sector_points(0);
			auto current_points = first_points;
			for (std::size_t sector = 0; sector < 100; ++sector) {
				const auto next_points = sector + 1 == 100 ? first_points : sector_points(sector + 1);
				for (std::size_t row = 0; row < 2; ++row) {
					const DirectX::XMFLOAT3 points[4] = {
						current_points[row], next_points[row], next_points[row+1], current_points[row+1] };
					const DirectX::XMFLOAT4 row_colors[4] = { colors[row],colors[row],colors[row+1],colors[row+1] };
					quad(points,row_colors,static_cast<float>(sector)/100.0f,static_cast<float>(sector+1)/100.0f,
						static_cast<float>(row)*0.5f,static_cast<float>(row+1)*0.5f);
				}
				current_points = next_points;
			}
		};
		if (Material == Texture::Laser) {
			for (const Beam& beam : m_Beams) {
				const float age = Age(0.0f,beam.Birth,180.0f);
				if (beam.Birth >= 190.0f || age < 0.0f) { continue; }
				DirectX::XMFLOAT3 axis{}, side{};
				DirectX::XMStoreFloat3(&axis, Rotation(beam.Rotation).r[1]);
				if (!Normalize(Cross(axis,forward),side)) {
					const DirectX::XMFLOAT3 fallback = std::fabs(axis.x) < 0.9f ? DirectX::XMFLOAT3{1,0,0} : DirectX::XMFLOAT3{0,1,0};
					Normalize(Cross(axis,fallback),side);
				}
				const float scale = 8.0f*m_Unit;
				const DirectX::XMFLOAT3 center{ m_Position.x+beam.Position.x*scale,m_Position.y+beam.Position.y*scale,m_Position.z+beam.Position.z*scale };
				const float remaining = 1.0f-age/180.0f;
				sprite(center,side,axis,0.2f*scale,500.0f*(1.0f-remaining*remaining*remaining)*scale,{1,0,0,1});
			}
		}
		else if (Material == Texture::Aurora) {
			for (const Ring& ring : m_Rings) {
				const float age = Age(0.0f,ring.Birth,180.0f);
				if (ring.Birth < 190.0f && age >= 0.0f) { ring_geometry(ring,age,8.0f*m_Unit,m_Position,0); }
			}
			for (std::size_t spawn = 0; spawn < FinalCount(); ++spawn) {
				for (std::size_t i = 0; i < m_Finals[spawn].Rings.size(); ++i) {
					const Ring& ring = m_Finals[spawn].Rings[i];
					const float age = Age(m_FinalBirth[spawn],ring.Birth,120.0f);
					if (age >= 0.0f) { ring_geometry(ring,age,(spawn == 0 ? 10.0f : 8.0f)*m_Unit,m_FinalPosition,i < 10 ? 1 : 2); }
				}
			}
		}
		else if (Material == Texture::Particle) {
			for (std::size_t spawn = 0; spawn < FinalCount(); ++spawn) {
				const float scale = (spawn == 0 ? 10.0f : 8.0f)*m_Unit;
				for (std::size_t i = 0; i < m_Finals[spawn].Particles.size(); ++i) {
					const float age = Age(m_FinalBirth[spawn],static_cast<float>(i)*0.00001f,110.0f);
					if (age < 0.0f) { continue; }
					const Glow& glow = m_Finals[spawn].Particles[i];
					const DirectX::XMFLOAT3 center{ m_FinalPosition.x+(glow.Position.x+glow.Velocity.x*age)*scale,
						m_FinalPosition.y+(glow.Position.y+glow.Velocity.y*age)*scale,m_FinalPosition.z+(glow.Position.z+glow.Velocity.z*age)*scale };
					const float t = age/110.0f;
					const DirectX::XMFLOAT4 color{ 1.0f+(glow.End.x-1.0f)*t,glow.End.y*t,glow.End.z*t,1.0f-t };
					const float size = std::fabs(glow.Size-0.003f*age)*scale;
					sprite(center,right,up,size,size,color);
				}
			}
			if (m_FinishTriggered) {
				const float scale = 8.0f*m_Unit;
				for (std::size_t i = 0; i < m_Sparks.size(); ++i) {
					const float birth = static_cast<float>(i)*0.01f;
					const float age = FinishAge(birth,80.0f);
					if (age < 0.0f) { continue; }
					const SparkSample& spark = m_Sparks[i];
					const float eased = SparkEase(age/spark.Life);
					const float y = spark.StartY+(spark.EndY-spark.StartY)*eased;
					DirectX::XMFLOAT3 translation{};
					DirectX::XMStoreFloat3(&translation,DirectX::XMVector3TransformNormal(
						DirectX::XMVectorSet(0.0f,y*scale,0.0f,0.0f),Rotation(spark.Rotation)));
					const DirectX::XMFLOAT3 center{ m_FinishPosition.x+translation.x,
						m_FinishPosition.y+translation.y,m_FinishPosition.z+translation.z };
					// 親が死んでも子の寿命は残り、Always継承の最終スケール0を使う.
					const float parent_scale = 0.25f*(1.0f-eased)*scale;
					const float small_size = 2.0f*parent_scale;
					sprite(center,right,up,small_size,small_size,spark.SmallColor);
					const float large_age = FinishAge(birth,30.0f);
					if (large_age >= 0.0f) {
						const float triangle = large_age <= 15.0f ? large_age*(10.0f/15.0f) : (30.0f-large_age)*(10.0f/15.0f);
						const float large_size = triangle*parent_scale;
						sprite(center,right,up,large_size,large_size,spark.LargeColor);
					}
				}
			}
		}
		return written;
	}

private:
	// 光線の発生情報.
	struct Beam
	{
		float Birth{};                            // 発生時刻.
		DirectX::XMFLOAT3 Position{}, Rotation{}; // 位置と回転.
	};

	// リングの発生情報.
	struct Ring
	{
		float Birth{};                // 発生時刻.
		DirectX::XMFLOAT3 Rotation{}; // 回転.
	};

	// 光の粒子情報.
	struct Glow
	{
		DirectX::XMFLOAT3 Position{}, Velocity{}; // 位置と速度.
		float Size{};                            // 大きさ.
		DirectX::XMFLOAT4 End{};                 // 終了時の色.
	};

	// 最終斬撃の発生情報.
	struct FinalSamples
	{
		std::array<Ring,20> Rings{};       // リング.
		std::array<Glow,1000> Particles{}; // 粒子.
	};

	// 火花の発生情報.
	struct SparkSample
	{
		DirectX::XMFLOAT3 Rotation{};                 // 回転.
		float Life{}, StartY{}, EndY{};               // 寿命と移動範囲.
		DirectX::XMFLOAT4 SmallColor{}, LargeColor{}; // 小粒子と大粒子の色.
	};
	static bool Finite(const DirectX::XMFLOAT3& Value) noexcept { return std::isfinite(Value.x) && std::isfinite(Value.y) && std::isfinite(Value.z); }
	/**********************************************************
	* @brief      : 位置と倍率を検証する.
	* @param[in]  : Position 発生位置.
	* @param[in]  : Unit     倍率.
	* @return     : bool 使用可能ならtrue.
	**********************************************************/
	static bool ValidSpawn(const DirectX::XMFLOAT3& Position, float Unit) noexcept
	{
		if (!Finite(Position) || !std::isfinite(Unit) || Unit <= 0.0f) { return false; }
		// 頂点だけでなく幅・高さの中間積もfloat内に収める.
		const double extent = static_cast<double>(Unit)*8.0*(500.0+5.0+0.2);
		constexpr double FLOAT_LIMIT{ (std::numeric_limits<float>::max)() };
		return std::fabs(static_cast<double>(Position.x))+extent < FLOAT_LIMIT &&
			std::fabs(static_cast<double>(Position.y))+extent < FLOAT_LIMIT && std::fabs(static_cast<double>(Position.z))+extent < FLOAT_LIMIT;
	}
	static float Radians(float Degrees) noexcept { return Degrees*(DirectX::XM_PI/180.0f); }
	static DirectX::XMMATRIX Rotation(const DirectX::XMFLOAT3& Value) noexcept { return DirectX::XMMatrixRotationRollPitchYaw(Value.x,Value.y,Value.z); }
	/**********************************************************
	* @brief      : 色成分を正規化する.
	* @param[in]  : R 赤成分.
	* @param[in]  : G 緑成分.
	* @param[in]  : B 青成分.
	* @param[in]  : A 不透明度.
	* @return     : DirectX::XMFLOAT4 正規化した色.
	**********************************************************/
	static DirectX::XMFLOAT4 Rgba(float R,float G,float B,float A) noexcept { return {R/255.0f,G/255.0f,B/255.0f,A/255.0f}; }
	/**********************************************************
	* @brief      : 外積を求める.
	* @param[in]  : A 左辺.
	* @param[in]  : B 右辺.
	* @return     : DirectX::XMFLOAT3 外積.
	**********************************************************/
	static DirectX::XMFLOAT3 Cross(const DirectX::XMFLOAT3& A,const DirectX::XMFLOAT3& B) noexcept
	{
		return { A.y*B.z-A.z*B.y,A.z*B.x-A.x*B.z,A.x*B.y-A.y*B.x };
	}
	/**********************************************************
	* @brief      : ベクトルを正規化する.
	* @param[in]  : Value  対象.
	* @param[out] : Result 正規化した値.
	* @return     : bool 正規化できた場合はtrue.
	**********************************************************/
	static bool Normalize(const DirectX::XMFLOAT3& Value,DirectX::XMFLOAT3& Result) noexcept
	{
		if (!Finite(Value)) { return false; }
		const double length = std::sqrt(static_cast<double>(Value.x)*Value.x+static_cast<double>(Value.y)*Value.y+static_cast<double>(Value.z)*Value.z);
		if (!(length > 0.0)) { return false; }
		Result = {static_cast<float>(Value.x/length),static_cast<float>(Value.y/length),static_cast<float>(Value.z/length)};
		return true;
	}
	/**********************************************************
	* @brief      : 平面上の位置を求める.
	* @param[in]  : Center 中心.
	* @param[in]  : R      右方向.
	* @param[in]  : X      右方向の距離.
	* @param[in]  : U      上方向.
	* @param[in]  : Y      上方向の距離.
	* @return     : DirectX::XMFLOAT3 計算した位置.
	**********************************************************/
	static DirectX::XMFLOAT3 Offset(const DirectX::XMFLOAT3& Center,const DirectX::XMFLOAT3& R,float X,const DirectX::XMFLOAT3& U,float Y) noexcept
	{
		return {Center.x+R.x*X+U.x*Y,Center.y+R.y*X+U.y*Y,Center.z+R.z*X+U.z*Y};
	}
	static float Ease(float T) noexcept
	{
		const float slope = std::tan(75.0f*(DirectX::XM_PI/180.0f));
		return (slope-1.0f)*T*T*T+(2.0f-2.0f*slope)*T*T+slope*T;
	}
	static float SparkEase(float T) noexcept
	{
		const float t = std::clamp(T,0.0f,1.0f);
		if (t == 0.0f || t == 1.0f) { return t; }
		const float s0 = std::tan(Radians(65.0f));
		const float s1 = std::tan(Radians(25.0f));
		return (s0+s1-2.0f)*t*t*t+(3.0f-2.0f*s0-s1)*t*t+s0*t;
	}
	/**********************************************************
	* @brief      : 範囲内の乱数を生成する.
	* @param[in]  : Low  下限.
	* @param[in]  : High 上限.
	* @return     : float 生成した値.
	**********************************************************/
	float Random(float Low,float High) noexcept
	{
		return Low+(High-Low)*(static_cast<float>(NextRandom() >> 8)/16777215.0f);
	}
	/**********************************************************
	* @brief      : 色成分の乱数を生成する.
	* @param[in]  : Low  下限.
	* @param[in]  : High 上限.
	* @return     : float 正規化した色成分.
	**********************************************************/
	float RandomColor(std::uint32_t Low,std::uint32_t High) noexcept
	{
		return static_cast<float>(Low+NextRandom()%(High-Low+1u))/255.0f;
	}
	std::uint32_t NextRandom() noexcept
	{
		m_Random ^= m_Random << 13; m_Random ^= m_Random >> 17; m_Random ^= m_Random << 5;
		return m_Random;
	}
	/**********************************************************
	* @brief      : 発生からの経過フレームを求める.
	* @param[in]  : BirthSeconds 基準時刻(秒).
	* @param[in]  : BirthFrames  発生までのフレーム.
	* @param[in]  : Life         寿命(フレーム).
	* @return     : float 寿命内の経過フレーム、範囲外は-1.
	**********************************************************/
	float Age(float BirthSeconds,float BirthFrames,float Life) const noexcept
	{
		const double age = (static_cast<double>(m_Elapsed)-BirthSeconds)*60.0-BirthFrames;
		return age >= 0.0 && age < Life ? static_cast<float>(age) : -1.0f;
	}
	/**********************************************************
	* @brief      : 締めの発生からの経過フレームを求める.
	* @param[in]  : BirthFrames 発生までのフレーム.
	* @param[in]  : Life        寿命(フレーム).
	* @return     : float 寿命内の経過フレーム、範囲外は-1.
	**********************************************************/
	float FinishAge(float BirthFrames,float Life) const noexcept
	{
		const double age = (static_cast<double>(m_Elapsed)-m_FinishBirth)*60.0-BirthFrames;
		return age >= 0.0 && age <= Life ? static_cast<float>(age) : -1.0f;
	}
	std::size_t FinalCount() const noexcept { return m_FinalTriggered ? (m_SecondBorn ? 2u : 1u) : 0u; }
	std::array<Beam,70> m_Beams; // 開始時の光線.
	std::array<Ring,35> m_Rings; // 開始時のリング.
	std::array<FinalSamples,2> m_Finals; // 最終斬撃のサンプル.
	std::array<SparkSample,1080> m_Sparks; // 締めの火花.
	DirectX::XMFLOAT3 m_Position;       // 開始位置.
	DirectX::XMFLOAT3 m_FinalPosition;  // 最終斬撃の位置.
	DirectX::XMFLOAT3 m_FinishPosition; // 締めの位置.
	std::array<float,2> m_FinalBirth; // 最終斬撃の発生時刻.
	float m_Unit;        // ワールド単位への倍率.
	float m_Elapsed;     // 開始からの経過時間.
	float m_FinishBirth; // 締めの発生時刻.
	std::uint32_t m_Random; // 乱数状態.
	bool m_IsStarted;       // 開始済み.
	bool m_FinalTriggered;  // 最終斬撃の開始済み.
	bool m_SecondBorn;      // 2回目の発生済み.
	bool m_FinishTriggered; // 締めの開始済み.

	// 全素材の頂点を確保できる上限.
	static_assert(MAX_QUADS >= std::tuple_size_v<decltype(m_Beams)>
		+ (std::tuple_size_v<decltype(m_Rings)>
			+ std::tuple_size_v<decltype(m_Finals)> * std::tuple_size_v<decltype(FinalSamples::Rings)>) * 200
		+ std::tuple_size_v<decltype(m_Finals)> * std::tuple_size_v<decltype(FinalSamples::Particles)>
		+ std::tuple_size_v<decltype(m_Sparks)> * 2);
};

static_assert(sizeof(LegacyFinisherEffects) <= 200 * 1024);
