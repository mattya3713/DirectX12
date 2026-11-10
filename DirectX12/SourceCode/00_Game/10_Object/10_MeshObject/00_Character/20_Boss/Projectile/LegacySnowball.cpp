#include "LegacySnowball.h"
#include "LegacySnowballMotion.h"

#include "00_Game/00_GameLoop/Time/GameTime.h"
#include "00_Game/40_Collision/CollisionDetector.h"
#include "10_Ggraphic/30_Asset/RuntimeModel/MMdl/MMdlActor.h"
#include "99_Utility/ServiceLocator/ServiceLocator.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>

// 初期化.
LegacySnowball::LegacySnowball(MmdlRenderer& Renderer)
	: m_upNormal		{ std::make_unique<MmdlActor>("Data/Model/mmdl/mskin/snowball_nomal.mskn", Renderer) }
	, m_upBroken		{ std::make_unique<MmdlActor>("Data/Model/mmdl/mskin/snowball.mskn", Renderer) }
	, m_AttackCollider	{ &GetTransform() }
	, m_Phase			{ Phase::Inactive }
	, m_Spawn			{ }
	, m_Target			{ }
	, m_ReturnFrom		{ }
	, m_Elapsed			{ 0.0f }
	, m_VisualElapsed	{ 0.0f }
	, m_BreakDuration	{ 0.0f }
	, m_Opacity			{ 0.0f }
	, m_IsBroken		{ false }
	, m_LandingReached	{ false }
{
	m_upNormal->PlayAnimation("nomal");
	m_upBroken->PlayAnimation("crash");
	m_upNormal->SetAnimationLooping(false);
	m_upBroken->SetAnimationLooping(false);
	m_upNormal->SetFootIKEnabled(false);
	m_upBroken->SetFootIKEnabled(false);
	m_BreakDuration = m_upBroken->GetCurrentAnimationDurationSeconds();
	if (!std::isfinite(m_BreakDuration) || m_BreakDuration <= 0.0f) { throw std::runtime_error("Snowball break clip unavailable"); }
	m_AttackCollider.SetMyMask(eCollisionGroup::EnemyAttack);
	m_AttackCollider.SetTargetMask(eCollisionGroup::PlayerDamage | eCollisionGroup::PlayerParry);
	m_AttackCollider.SetRadius(LegacySnowballMotion::Radius);
	m_AttackCollider.SetHeight(LegacySnowballMotion::Height);
	m_AttackCollider.SetPositionOffset({0.0f, LegacySnowballMotion::ColliderOffset, 0.0f});
	m_AttackCollider.SetAttackAmount(LegacySnowballMotion::Amount);
	m_AttackCollider.SetActive(false);
	if (CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>()) { p_detector->RegisterCollider(m_AttackCollider); }
}

// 終了.
LegacySnowball::~LegacySnowball()
{
	if (CollisionDetector* p_detector = ServiceLocator::Get<CollisionDetector>()) { p_detector->UnregisterCollider(&m_AttackCollider); }
}

// 発射.
bool LegacySnowball::Launch(const DirectX::XMFLOAT3& Spawn, const DirectX::XMFLOAT3& Target)
{
	if (IsActive() || !LegacySnowballMotion::IsFinite(Spawn) || !LegacySnowballMotion::IsFinite(Target)) { return false; }
	Transform transform{};
	transform.Position = Spawn;
	transform.Scale = {LegacySnowballMotion::MeshScale, LegacySnowballMotion::MeshScale, LegacySnowballMotion::MeshScale};
	SetTransform(transform);
	m_Spawn = Spawn;
	m_Target = Target;
	m_Elapsed = 0.0f;
	m_VisualElapsed = 0.0f;
	m_Opacity = 1.0f;
	m_IsBroken = false;
	m_LandingReached = false;
	m_Phase = Phase::Flight;
	m_upNormal->PlayAnimation("nomal");
	m_upBroken->PlayAnimation("crash");
	m_AttackCollider.ClearCollisionEvents();
	m_AttackCollider.SetActive(true);
	UpdateVisual();
	return true;
}

// 反射.
bool LegacySnowball::TryReflect() noexcept
{
	if (m_Phase != Phase::Flight) { return false; }
	m_ReturnFrom = GetPosition();
	m_Elapsed = 0.0f;
	m_Phase = Phase::Returning;
	m_AttackCollider.SetActive(false);
	return true;
}

// 消去.
void LegacySnowball::Cancel() noexcept
{
	m_Phase = Phase::Inactive;
	m_Opacity = 0.0f;
	m_AttackCollider.SetActive(false);
	m_AttackCollider.ClearCollisionEvents();
}

// 更新.
void LegacySnowball::Update()
{
	if (!IsActive()) { return; }
	const float delta = GameTime::GetDeltaTime();
	if (!std::isfinite(delta) || delta < 0.0f) { return; }
	if (m_Phase == Phase::Flight) {
		if (ProcessContacts()) { UpdateVisual(); return; }
		if (m_LandingReached) { BeginBreak(); UpdateVisual(); return; }
	}
	if (m_IsBroken) { m_VisualElapsed += delta; }
	const float previous_elapsed = m_Elapsed;
	m_Elapsed += delta;
	DirectX::XMFLOAT3 position = GetPosition();
	switch (m_Phase) {
	case Phase::Flight:
	{
		position = LegacySnowballMotion::Flight(m_Spawn, m_Target, m_Elapsed);
		if (position.y <= LegacySnowballMotion::GroundHeight || m_Elapsed >= LegacySnowballMotion::FlightSeconds) {
			position.y = (std::max)(position.y, LegacySnowballMotion::GroundHeight);
			// 着地フレームの接触を受けてから、次の更新で割れ表示にする.
			m_LandingReached = true;
		}

		const float begin = (std::min)(previous_elapsed, LegacySnowballMotion::FlightSeconds);
		const float end   = (std::min)(m_Elapsed, LegacySnowballMotion::FlightSeconds);
		// 全飛翔を48分割すると、放物線と弦の高さ差は0.001未満になる.
		const int intervals = (std::max)(1,
			static_cast<int>(std::ceil((end - begin) / LegacySnowballMotion::FlightSeconds * 48.0f)));

		// 採取時刻を等間隔に並べ、放物線を折れ線で近似する.
		std::array<float, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> times{};
		static_assert(CapsuleCollider::MAXIMUM_TRACE_SAMPLES >= 51);
		std::size_t count = 0;
		for (int index = 0; index <= intervals; ++index)
		{
			times[count++] = begin + (end - begin) * static_cast<float>(index) / static_cast<float>(intervals);
		}

		// 地面で高さを止める境界は、弦が地面を横切らないよう別に切る.
		const double arc = 20.0 * LegacySnowballMotion::Space;
		const double slope = static_cast<double>(m_Target.y) - m_Spawn.y + arc;
		const double discriminant = slope * slope + 4.0 * arc * (static_cast<double>(m_Spawn.y) - LegacySnowballMotion::GroundHeight);
		if (discriminant >= 0.0)
		{
			for (double sign : {-1.0, 1.0})
			{
				const float crossing = static_cast<float>((slope + sign * std::sqrt(discriminant)) / (2.0 * arc) * LegacySnowballMotion::FlightSeconds);
				if (crossing > begin && crossing < end) { times[count++] = crossing; }
			}
		}

		// 採取時刻を並べ、重複を取り除く.
		std::sort(times.begin(), times.begin() + count);
		count = static_cast<std::size_t>(std::unique(times.begin(), times.begin() + count) - times.begin());

		// 各時刻の中心位置とフレーム内進行度から線分を作る.
		std::array<CapsuleCollider::SegmentSample, CapsuleCollider::MAXIMUM_TRACE_SAMPLES> samples{};
		for (std::size_t index = 0; index < count; ++index)
		{
			const float elapsed = times[index];
			DirectX::XMFLOAT3 center = LegacySnowballMotion::Flight(m_Spawn, m_Target, elapsed);
			center.y = (std::max)(center.y, LegacySnowballMotion::GroundHeight) + LegacySnowballMotion::ColliderOffset;
			const float fraction = delta > 0.0f ? std::clamp((elapsed - previous_elapsed) / delta, 0.0f, 1.0f) : 1.0f;
			samples[index] = {center, center, LegacySnowballMotion::Radius, fraction, m_AttackCollider.GetActivationId(), index > 0 && end > begin};
		}
		m_AttackCollider.SetSampledTrace({samples.data(), count});
		break;
	}
	case Phase::Returning:
		position = LegacySnowballMotion::Return(m_ReturnFrom, m_Spawn, m_Elapsed);
		if (m_Elapsed >= LegacySnowballMotion::ReturnSeconds) { BeginBreak(); }
		break;
	case Phase::Falling:
		position.y = (std::max)(LegacySnowballMotion::GroundHeight, position.y-LegacySnowballMotion::FallSpeed*delta);
		if (position.y <= LegacySnowballMotion::GroundHeight) { m_Phase = Phase::Breaking; }
		break;
	case Phase::Breaking:
		if (m_VisualElapsed >= m_BreakDuration) {
			m_Phase = Phase::Fading;
			m_Elapsed = delta;
			m_Opacity = LegacySnowballMotion::Opacity(m_Elapsed);
		}
		break;
	case Phase::Fading:
		m_Opacity = LegacySnowballMotion::Opacity(m_Elapsed);
		if (m_Elapsed >= LegacySnowballMotion::FadeSeconds) { Cancel(); }
		break;
	default: break;
	}
	SetPosition(position);
	if (IsActive()) { UpdateVisual(); }
}

// 描画.
void LegacySnowball::Draw()
{
	if (!IsActive()) { return; }
	(m_IsBroken ? m_upBroken : m_upNormal)->Draw();
}

// 破損開始.
void LegacySnowball::BeginBreak()
{
	m_Phase = Phase::Falling;
	m_IsBroken = true;
	m_Elapsed = 0.0f;
	m_VisualElapsed = 0.0f;
	m_AttackCollider.SetActive(false);
	m_upBroken->PlayAnimation("crash");
}

// 接触判定.
bool LegacySnowball::ProcessContacts()
{
	// 防御を先に調べ、同時接触では反射を優先する. 解除済みの判定は無視する.
	const auto& contacts = m_AttackCollider.GetCollisionEvents();
	for (const CollisionInfo& info : contacts) {
		if (!info.IsHit || !info.OtherCollider || !info.OtherCollider->IsActive()) { continue; }
		if ((info.OtherCollider->GetMyMask() & eCollisionGroup::PlayerParry) != eCollisionGroup::None) {
			return TryReflect();
		}
	}
	// 反射しなかった場合は被弾側への接触を調べる.
	for (const CollisionInfo& info : contacts) {
		if (!info.IsHit || !info.OtherCollider || !info.OtherCollider->IsActive()) { continue; }
		if ((info.OtherCollider->GetMyMask() & eCollisionGroup::PlayerDamage) != eCollisionGroup::None) {
			BeginBreak();
			return true;
		}
	}
	return false;
}

// モデルの更新.
void LegacySnowball::UpdateVisual()
{
	MmdlActor* p_actor = m_IsBroken ? m_upBroken.get() : m_upNormal.get();
	p_actor->SetWorldMatrix(GetTransform().GetMatrix());
	p_actor->SetOpacity(m_Opacity);
	p_actor->SetCurrentFrame(m_IsBroken ? (std::min)(m_VisualElapsed, m_BreakDuration)*30.0f : 0.0f);
	p_actor->Update();
}
