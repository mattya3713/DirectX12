#include "CollisionMath.h"
#include "00_Game/60_Combat/SwordParrySweep.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

#include "00_Game/40_Collision/00_Box/BoxCollider.h"
#include "00_Game/40_Collision/00_Capsule/CapsuleCollider.h"
#include "00_Game/40_Collision/10_Sphere/SphereCollider.h"
#include "99_Utility/Transform/Transform.h"

namespace {
// Yawで回転した箱の水平面に、ワールド座標の点を収める.
DirectX::XMVECTOR ClosestPointOnBoxXZ(const BoxCollider& Box,
	const DirectX::XMVECTOR& BoxCenter, const DirectX::XMVECTOR& Point)
{
	DirectX::XMVECTOR v_axis_x{}, v_axis_z{};
	Box.GetLocalAxes(v_axis_x, v_axis_z);
	const DirectX::XMFLOAT3& size = Box.GetSize();
	const DirectX::XMVECTOR v_offset = DirectX::XMVectorSubtract(Point, BoxCenter);
	const float local_x = std::clamp(DirectX::XMVectorGetX(DirectX::XMVector3Dot(v_offset, v_axis_x)), -size.x * 0.5f, size.x * 0.5f);
	const float local_z = std::clamp(DirectX::XMVectorGetX(DirectX::XMVector3Dot(v_offset, v_axis_z)), -size.z * 0.5f, size.z * 0.5f);
	const DirectX::XMVECTOR v_on_x = DirectX::XMVectorAdd(BoxCenter, DirectX::XMVectorScale(v_axis_x, local_x));
	return DirectX::XMVectorAdd(v_on_x, DirectX::XMVectorScale(v_axis_z, local_z));
}

// トレース線分から一時カプセルと所有Transformへ反映する.
bool SetTraceSegment(CapsuleCollider& Collider, Transform& Owner,
	const DirectX::XMFLOAT3& Start, const DirectX::XMFLOAT3& End, float Radius)
{
	const DirectX::XMFLOAT3 delta{End.x - Start.x, End.y - Start.y, End.z - Start.z};
	const float length{ std::sqrt(delta.x*delta.x + delta.y*delta.y + delta.z*delta.z) };
	if (!std::isfinite(length) || !std::isfinite(Radius) || Radius < 0.0f) { return false; }
	Owner.Position = {(Start.x + End.x)*0.5f, (Start.y + End.y)*0.5f, (Start.z + End.z)*0.5f};
	// 長さ0の線分は鉛直の1点へ潰す.
	if (!Collider.SetLocalAxis(length > 1e-5f ? delta : DirectX::XMFLOAT3{0, 1, 0})) { return false; }
	Collider.SetRadius(Radius);
	Collider.SetHeight(length + 2.0f*Radius);
	return true;
}

// 判定結果のSelf/Otherと法線を反転する.
CollisionInfo ReverseTraceInfo(const CollisionInfo& Value)
{
	CollisionInfo info{ Value };
	const ColliderBase* p_self{ info.SelfCollider };
	info.SelfCollider = info.OtherCollider;
	info.OtherCollider = p_self;
	const std::uint32_t self_id{ info.SelfActivationId };
	info.SelfActivationId = info.AttackActivationId;
	info.AttackActivationId = self_id;
	DirectX::XMStoreFloat3(&info.Normal, DirectX::XMVectorNegate(DirectX::XMLoadFloat3(&info.Normal)));
	return info;
}

// トレース線分とボックスの接触を、線分-箱の最近点対で調べる.
CollisionInfo TestTraceBox(const CapsuleCollider& Weapon, const BoxCollider& Box)
{
	DirectX::XMVECTOR begin{}, end{}, axis_x{}, axis_z{};
	Weapon.GetSegment(begin, end);
	Box.GetLocalAxes(axis_x, axis_z);
	const DirectX::XMFLOAT3 center = Box.GetPosition(), size = Box.GetSize();
	const DirectX::XMVECTOR local_begin{ DirectX::XMVectorSubtract(begin, DirectX::XMLoadFloat3(&center)) };
	const DirectX::XMVECTOR delta{ DirectX::XMVectorSubtract(end, begin) };
	// 線分を箱のローカル座標へ移す.
	const std::array<float, 3> a{
		DirectX::XMVectorGetX(DirectX::XMVector3Dot(local_begin, axis_x)),
		DirectX::XMVectorGetY(local_begin),
		DirectX::XMVectorGetX(DirectX::XMVector3Dot(local_begin, axis_z))};
	const std::array<float, 3> d{
		DirectX::XMVectorGetX(DirectX::XMVector3Dot(delta, axis_x)),
		DirectX::XMVectorGetY(delta),
		DirectX::XMVectorGetX(DirectX::XMVector3Dot(delta, axis_z))};
	const std::array<float, 3> half{size.x*0.5f, size.y*0.5f, size.z*0.5f};
	// 候補時刻は両端と、各軸の面を跨ぐ時刻.
	std::array<float, 8> cuts{0, 1};
	std::size_t count{ 2 };
	for (std::size_t axis = 0; axis < 3; ++axis)
	{
		if (!std::isfinite(a[axis]) || !std::isfinite(d[axis]) || !std::isfinite(half[axis]) || half[axis] < 0) { return {}; }
		if (d[axis] == 0.0f) { continue; }
		for (float side : {-half[axis], half[axis]})
		{
			const float t = (side - a[axis]) / d[axis];
			if (t > 0 && t < 1) { cuts[count++] = t; }
		}
	}
	std::sort(cuts.begin(), cuts.begin() + count);
	float best_distance{ (std::numeric_limits<float>::max)() };
	DirectX::XMFLOAT3 best_point{}, best_box{};
	// 時刻Tでの線分と箱の最近点対と、その距離二乗を記録する.
	auto evaluate = [&](float T) {
		std::array<float, 3> point{}, closest{};
		float distance = 0;
		for (std::size_t axis = 0; axis < 3; ++axis)
		{
			point[axis] = a[axis] + d[axis]*T;
			closest[axis] = std::clamp(point[axis], -half[axis], half[axis]);
			const float gap = point[axis] - closest[axis];
			distance += gap*gap;
		}
		if (distance < best_distance)
		{
			best_distance = distance;
			best_point = {point[0], point[1], point[2]};
			best_box = {closest[0], closest[1], closest[2]};
		}
	};
	// 面を跨ぐ時刻で分けると、線分と箱の距離二乗は区間ごとの二次式になる.
	for (std::size_t interval = 0; interval + 1 < count; ++interval)
	{
		const float low = cuts[interval], high = cuts[interval + 1], middle = (low + high)*0.5f;
		float slope = 0, quadratic = 0;
		for (std::size_t axis = 0; axis < 3; ++axis)
		{
			const float value = a[axis] + d[axis]*middle;
			if (value >= -half[axis] && value <= half[axis]) { continue; }
			const float side = value < -half[axis] ? -half[axis] : half[axis];
			slope += d[axis]*(a[axis] - side);
			quadratic += d[axis]*d[axis];
		}
		evaluate(low);
		evaluate(high);
		if (quadratic > 0) { evaluate(std::clamp(-slope/quadratic, low, high)); }
	}
	const float radius{ Weapon.GetRadius() };
	if (best_distance > radius*radius) { return {}; }
	const float distance{ std::sqrt(best_distance) };
	DirectX::XMVECTOR normal = DirectX::XMVectorSubtract(DirectX::XMLoadFloat3(&best_box), DirectX::XMLoadFloat3(&best_point));
	// 線分の最近点が箱の内側にあるときは法線を上向きに固定する.
	normal = distance > 1e-6f ? DirectX::XMVectorScale(normal, 1.0f/distance) : DirectX::XMVectorSet(0, 1, 0, 0);
	const DirectX::XMVECTOR world_normal = DirectX::XMVectorAdd(DirectX::XMVectorAdd(
		DirectX::XMVectorScale(axis_x, DirectX::XMVectorGetX(normal)), DirectX::XMVectorSet(0, DirectX::XMVectorGetY(normal), 0, 0)),
		DirectX::XMVectorScale(axis_z, DirectX::XMVectorGetZ(normal)));
	CollisionInfo info{};
	info.IsHit = true;
	info.SelfCollider = &Weapon;
	info.OtherCollider = &Box;
	info.PenetrationDepth = radius - distance;
	DirectX::XMStoreFloat3(&info.Normal, world_normal);
	DirectX::XMStoreFloat3(&info.ContactPoint, DirectX::XMVectorAdd(DirectX::XMLoadFloat3(&center), DirectX::XMVectorAdd(
		DirectX::XMVectorAdd(DirectX::XMVectorScale(axis_x, best_box.x), DirectX::XMVectorSet(0, best_box.y, 0, 0)),
		DirectX::XMVectorScale(axis_z, best_box.z))));
	return info;
}

CollisionInfo TestVerticalSweep(const CapsuleCollider& A, const CapsuleCollider& B);

// 有効化IDで絞って、サンプリングした武器軌道を相手形状へ当てる.
CollisionInfo TestSampledCapsule(const CapsuleCollider& Weapon, const ColliderBase& Receiver, std::uint32_t ActivationId = 0)
{
	if (!Weapon.IsSampledTracePending()) { return {}; }
	const CapsuleCollider* p_receiver = Receiver.GetShapeType() == ColliderBase::eShapeType::Capsule ?
		static_cast<const CapsuleCollider*>(&Receiver) : nullptr;
	if (p_receiver && p_receiver->IsSampledTraceSet()) { return {}; }
	Transform weapon_owner{}, receiver_owner{};
	CapsuleCollider weapon{&weapon_owner}, receiver{&receiver_owner};
	const auto samples = Weapon.GetSampledTrace();
	if (!samples.empty() && samples.front().BossAttack1ClipSeconds >= 0.0f)
	{
		// この斬撃だけは旧構えカプセルとの接触でパリィを成立させない.
		if (Receiver.GetMyMask() == eCollisionGroup::PlayerParry) { return {}; }
		if (p_receiver && p_receiver->IsVertical() && Receiver.GetMyMask() == eCollisionGroup::PlayerDamage)
		{
			return CollisionMath::TestBossAttack1BodyContact(Weapon, *p_receiver);
		}
	}
	for (std::size_t index = 0; index < samples.size(); ++index)
	{
		const CapsuleCollider::SegmentSample& sample = samples[index];
		if (ActivationId != 0 && sample.SourceActivationId != ActivationId) { continue; }
		if (sample.SourceActivationId > Weapon.GetActivationId()) { return {}; }
		// 無敵解除前の攻撃を、再有効化した受け手へ遡って当てない.
		if (p_receiver && !p_receiver->CanReceiveSweep() && sample.FrameFraction < 1.0f) { continue; }
		weapon.ClearVerticalSweep();
		receiver.ClearVerticalSweep();
		if (!SetTraceSegment(weapon, weapon_owner, sample.Start, sample.End, sample.Radius)) { continue; }
		CollisionInfo info{};
		if (sample.SweepSphereFromPrevious && index > 0 && p_receiver && p_receiver->IsVertical() && p_receiver->CanReceiveSweep())
		{
			// 前サンプルから今サンプルへの掃引を、鉛直カプセル同士のスイープで判定する.
			const CapsuleCollider::SegmentSample& previous = samples[index - 1];
			const CapsuleCollider::Pose receiver_end = p_receiver->GetMotionPose(sample.FrameFraction);
			receiver_owner.Position = receiver_end.Center;
			receiver.SetLocalAxis({0, 1, 0});
			receiver.SetRadius(receiver_end.Radius);
			receiver.SetHeight(receiver_end.Height);
			receiver.SetVerticalSweep(p_receiver->GetMotionPose(previous.FrameFraction));
			if (p_receiver->IsMotionBreakSet() && previous.FrameFraction < p_receiver->GetMotionBreakFraction() &&
				sample.FrameFraction >= p_receiver->GetMotionBreakFraction())
			{
				receiver.SetMotionBreak(p_receiver->GetBeforeMotionBreak(), p_receiver->GetAfterMotionBreak(),
					(p_receiver->GetMotionBreakFraction() - previous.FrameFraction)/(sample.FrameFraction - previous.FrameFraction));
			}
			weapon.SetVerticalSweep({previous.Start, previous.Radius, 2.0f*previous.Radius});
			info = TestVerticalSweep(weapon, receiver);
		}
		else if (p_receiver)
		{
			DirectX::XMFLOAT3 start{}, end{};
			float radius = p_receiver->GetRadius();
			if (p_receiver->IsVertical())
			{
				const CapsuleCollider::Pose pose = p_receiver->GetMotionPose(sample.FrameFraction);
				const DirectX::XMFLOAT3 center = pose.Center;
				radius = pose.Radius;
				const float height = pose.Height;
				const float half = (std::max)(0.0f, height*0.5f - radius);
				start = {center.x, center.y - half, center.z};
				end = {center.x, center.y + half, center.z};
			}
			else
			{
				// 前サンプルからの球掃引は、武器側を前サンプルまで伸ばした線分で表す.
				if (sample.SweepSphereFromPrevious && !SetTraceSegment(weapon, weapon_owner, samples[index - 1].Start, sample.Start, sample.Radius)) { continue; }
				DirectX::XMVECTOR a{}, b{};
				p_receiver->GetSegment(a, b);
				DirectX::XMStoreFloat3(&start, a);
				DirectX::XMStoreFloat3(&end, b);
			}
			if (!SetTraceSegment(receiver, receiver_owner, start, end, radius)) { continue; }
			info = CollisionMath::TestCapsuleVsCapsule(weapon, receiver);
		}
		else if (Receiver.GetShapeType() == ColliderBase::eShapeType::Sphere)
		{
			if (sample.SweepSphereFromPrevious && !SetTraceSegment(weapon, weapon_owner, samples[index - 1].Start, sample.Start, sample.Radius)) { continue; }
			info = CollisionMath::TestCapsuleVsSphere(weapon, static_cast<const SphereCollider&>(Receiver));
		}
		else if (Receiver.GetShapeType() == ColliderBase::eShapeType::Box)
		{
			if (sample.SweepSphereFromPrevious && !SetTraceSegment(weapon, weapon_owner, samples[index - 1].Start, sample.Start, sample.Radius)) { continue; }
			info = TestTraceBox(weapon, static_cast<const BoxCollider&>(Receiver));
		}
		if (!info.IsHit) { continue; }
		// 一時カプセルのアドレスをイベントへ残さない.
		info.SelfCollider = &Weapon;
		info.OtherCollider = &Receiver;
		info.SelfActivationId = sample.SourceActivationId;
		return info;
	}
	return {};
}

// 2つの鉛直カプセルの線形補間掃引で、最初に接触する時刻を調べる.
CollisionInfo TestLinearVerticalSweep(const CapsuleCollider& A, const CapsuleCollider& B)
{
	const CapsuleCollider::Pose a0 = A.GetMotionStart(), a1 = A.GetPose();
	const CapsuleCollider::Pose b0 = B.GetMotionStart(), b1 = B.GetPose();
	const auto finite_pose = [](const CapsuleCollider::Pose& Pose) {
		return std::isfinite(Pose.Center.x) && std::isfinite(Pose.Center.y) && std::isfinite(Pose.Center.z) &&
			std::isfinite(Pose.Radius) && std::isfinite(Pose.Height) && Pose.Radius >= 0.0f && Pose.Height >= 0.0f;
	};
	if (!finite_pose(a0) || !finite_pose(a1) || !finite_pose(b0) || !finite_pose(b1)) { return {}; }
	const double x0 = static_cast<double>(b0.Center.x) - a0.Center.x;
	const double z0 = static_cast<double>(b0.Center.z) - a0.Center.z;
	const double y0 = static_cast<double>(b0.Center.y) - a0.Center.y;
	const double dx = static_cast<double>(b1.Center.x) - a1.Center.x - x0;
	const double dz = static_cast<double>(b1.Center.z) - a1.Center.z - z0;
	const double dy = static_cast<double>(b1.Center.y) - a1.Center.y - y0;
	const double r0 = static_cast<double>(a0.Radius) + b0.Radius;
	const double dr = static_cast<double>(a1.Radius) + b1.Radius - r0;
	const double ah0 = static_cast<double>(a0.Height) * .5 - a0.Radius;
	const double bh0 = static_cast<double>(b0.Height) * .5 - b0.Radius;
	const double dah = static_cast<double>(a1.Height) * .5 - a1.Radius - ah0;
	const double dbh = static_cast<double>(b1.Height) * .5 - b1.Radius - bh0;
	// 円柱部の高さが0になる時刻で区間を分ける.
	std::array<double, 4> core_cuts{ 0.0, 1.0 };
	std::size_t core_count = 2;
	for (const std::array<double, 2>& half : { std::array<double, 2>{ah0, dah}, {bh0, dbh} })
	{
		if (half[1] == 0.0) { continue; }
		const double root = -half[0] / half[1];
		if (root > 0.0 && root < 1.0) { core_cuts[core_count++] = root; }
	}
	std::sort(core_cuts.begin(), core_cuts.begin() + core_count);
	for (std::size_t core = 1; core < core_count; ++core)
	{
		const double lo = core_cuts[core - 1], hi = core_cuts[core], mid = (lo + hi) * .5;
		const double h0 = (ah0 + dah * mid > 0.0 ? ah0 : 0.0) + (bh0 + dbh * mid > 0.0 ? bh0 : 0.0);
		const double dh = (ah0 + dah * mid > 0.0 ? dah : 0.0) + (bh0 + dbh * mid > 0.0 ? dbh : 0.0);
		// 円柱部の端の高さが入れ替わる時刻で、さらに区間を分ける.
		std::array<double, 4> cuts{ lo, hi };
		std::size_t count{ 2 };
		for (double sign : {-1.0, 1.0})
		{
			const double slope = dy + sign * dh;
			if (slope == 0.0) { continue; }
			const double root = -(y0 + sign * h0) / slope;
			if (root > lo && root < hi) { cuts[count++] = root; }
		}
		std::sort(cuts.begin(), cuts.begin() + count);
		for (std::size_t part = 1; part < count; ++part)
		{
			const double begin = cuts[part - 1], end = cuts[part], center = (begin + end) * .5;
			double q0 = 0.0, dq = 0.0;
			if (y0 + dy * center > h0 + dh * center) { q0 = y0 - h0; dq = dy - dh; }
			else if (y0 + dy * center < -h0 - dh * center) { q0 = y0 + h0; dq = dy + dh; }
			const double qa = dx * dx + dz * dz + dq * dq - dr * dr;
			const double qb = 2.0 * (x0 * dx + z0 * dz + q0 * dq - r0 * dr);
			const double qc = x0 * x0 + z0 * z0 + q0 * q0 - r0 * r0;
			const auto evaluate = [qa, qb, qc](double T) { return (qa * T + qb) * T + qc; };
			double contact = evaluate(begin) <= evaluate(end) ? begin : end;
			if (qa > 0.0)
			{
				const double vertex = std::clamp(-qb / (2.0 * qa), begin, end);
				if (evaluate(vertex) < evaluate(contact)) { contact = vertex; }
			}
			if (evaluate(contact) > 0.0) { continue; }
			// 各区分の距離二乗が最初に0になる時刻を求める.
			if (evaluate(begin) > 0.0)
			{
				double left = begin, right = contact;
				for (int iteration = 0; iteration < 40; ++iteration)
				{
					const double t = (left + right) * .5;
					if (evaluate(t) > 0.0) { left = t; } else { right = t; }
				}
				contact = right;
			}
			else { contact = begin; }
			const double ax = a0.Center.x + (static_cast<double>(a1.Center.x) - a0.Center.x) * contact;
			const double ay = a0.Center.y + (static_cast<double>(a1.Center.y) - a0.Center.y) * contact;
			const double az = a0.Center.z + (static_cast<double>(a1.Center.z) - a0.Center.z) * contact;
			const double bx = ax + x0 + dx * contact, by = ay + y0 + dy * contact, bz = az + z0 + dz * contact;
			const double ha = (std::max)(0.0, ah0 + dah * contact), hb = (std::max)(0.0, bh0 + dbh * contact);
			double py = 0.0, qy = 0.0;
			if (ay + ha < by - hb) { py = ay + ha; qy = by - hb; }
			else if (ay - ha > by + hb) { py = ay - ha; qy = by + hb; }
			else { py = qy = ((std::max)(ay - ha, by - hb) + (std::min)(ay + ha, by + hb)) * .5; }
			const double nx = bx - ax, ny = qy - py, nz = bz - az;
			const double distance = std::sqrt(nx * nx + ny * ny + nz * nz);
			CollisionInfo info{};
			info.IsHit = true;
			info.SelfCollider = &A;
			info.OtherCollider = &B;
			info.Normal = distance > 0.0 ? DirectX::XMFLOAT3{static_cast<float>(nx/distance), static_cast<float>(ny/distance), static_cast<float>(nz/distance)} : DirectX::XMFLOAT3{1, 0, 0};
			info.ContactPoint = {static_cast<float>((ax + bx)*.5), static_cast<float>((py + qy)*.5), static_cast<float>((az + bz)*.5)};
			info.PenetrationDepth = static_cast<float>((std::max)(0.0, r0 + dr * contact - distance));
			return info;
		}
	}
	return {};
}

// 鉛直カプセル同士の掃引判定. モーションブレイクの有無で区間を分ける.
CollisionInfo TestVerticalSweep(const CapsuleCollider& A, const CapsuleCollider& B)
{
	if (!A.IsMotionBreakSet() && !B.IsMotionBreakSet()) { return TestLinearVerticalSweep(A, B); }
	std::array<float, 4> cuts{0.0f, 1.0f};
	std::size_t count{ 2 };
	for (const CapsuleCollider* p_collider : {&A, &B})
	{
		if (p_collider->IsMotionBreakSet()) { cuts[count++] = p_collider->GetMotionBreakFraction(); }
	}
	std::sort(cuts.begin(), cuts.begin() + count);
	Transform a_owner{}, b_owner{};
	CapsuleCollider a{&a_owner}, b{&b_owner};
	const auto test_interval = [&](float Begin, float End) {
		const CapsuleCollider::Pose a_end = A.GetMotionPose(End), b_end = B.GetMotionPose(End);
		a_owner.Position = a_end.Center;
		b_owner.Position = b_end.Center;
		a.SetRadius(a_end.Radius);
		a.SetHeight(a_end.Height);
		b.SetRadius(b_end.Radius);
		b.SetHeight(b_end.Height);
		a.SetVerticalSweep(A.GetMotionPose(Begin));
		b.SetVerticalSweep(B.GetMotionPose(Begin));
		CollisionInfo info = TestLinearVerticalSweep(a, b);
		info.SelfCollider = &A;
		info.OtherCollider = &B;
		return info;
	};
	for (std::size_t part = 1; part < count; ++part)
	{
		if (cuts[part] <= cuts[part - 1]) { continue; }
		const bool ends_at_break = (A.IsMotionBreakSet() && cuts[part] == A.GetMotionBreakFraction()) ||
			(B.IsMotionBreakSet() && cuts[part] == B.GetMotionBreakFraction());
		// ブレイク直前までの区間は、終点をブレイク時刻の手前に詰める.
		const float end = ends_at_break ? std::nextafter(cuts[part], cuts[part - 1]) : cuts[part];
		const CollisionInfo info = test_interval(cuts[part - 1], end);
		if (info.IsHit) { return info; }
	}
	// 更新終点での再出現も、新しい場所での接触を調べる.
	return test_interval(1.0f, 1.0f);
}
}

namespace CollisionMath {

// 有効化IDで絞ったサンプリング軌道の判定.
CollisionInfo TestSampledCapsuleActivation(const CapsuleCollider& Weapon, const ColliderBase& Receiver, std::uint32_t ActivationId)
{
	return TestSampledCapsule(Weapon, Receiver, ActivationId);
}


// 通常斬撃のサンプルと身体の時間をそろえ、別の状態へ移る瞬間をまたいで補間しない.
CollisionInfo TestBossAttack1BodyContact(const CapsuleCollider& Weapon, const CapsuleCollider& Body) noexcept
{
	if (!Weapon.IsSampledTracePending() || !Body.IsActive() || !Body.IsVertical()) { return {}; }
	const auto samples{ Weapon.GetSampledTrace() };
	const auto blade = [](const CapsuleCollider::SegmentSample& Value) {
		return SwordParrySweep::Sample{ Value.Start, Value.End, Value.Radius, Value.FrameFraction };
	};
	const auto body_pose = [](const CapsuleCollider::Pose& Pose, float Fraction) {
		const float half{ (std::max)(0.0f, Pose.Height * 0.5f - Pose.Radius) };
		return SwordParrySweep::Sample{ { Pose.Center.x, Pose.Center.y - half, Pose.Center.z },
			{ Pose.Center.x, Pose.Center.y + half, Pose.Center.z }, Pose.Radius, Fraction };
	};
	const bool can_sweep{ Body.CanReceiveSweep() };
	for (std::size_t i{}; i < samples.size(); ++i)
	{
		const auto& first{ samples[i] };
		const auto& last{ samples[(std::min)(i + 1, samples.size() - 1)] };
		if (first.BossAttack1ClipSeconds < 0.0f || last.BossAttack1ClipSeconds < 0.0f) { continue; }
		const auto a{ blade(first) }, b{ blade(last) };
		if (!can_sweep && b.Fraction < 1.0f) { continue; }
		const auto start{ can_sweep ? a : b };
		const auto search = [&](float Begin, float End, const CapsuleCollider::Pose& EndPose) {
			const SwordParrySweep::Sample attacks[]{ SwordParrySweep::At(start, b, Begin), SwordParrySweep::At(start, b, End) };
			const SwordParrySweep::Sample bodies[]{ body_pose(Body.GetMotionPose(Begin), Begin), body_pose(EndPose, End) };
			return SwordParrySweep::FirstContact(attacks, bodies);
		};
		SwordParrySweep::Contact contact{};
		const float discontinuity{ Body.GetMotionBreakFraction() };
		if (Body.IsMotionBreakSet() && start.Fraction < discontinuity && discontinuity <= b.Fraction)
		{
			contact = search(start.Fraction, discontinuity, Body.GetBeforeMotionBreak());
			if (!contact.Hit) { contact = search(discontinuity, b.Fraction, Body.GetMotionPose(b.Fraction)); }
		}
		else { contact = search(start.Fraction, b.Fraction, Body.GetMotionPose(b.Fraction)); }
		if (!contact.Hit) { continue; }
		CollisionInfo result{};
		result.IsHit = true;
		result.SelfCollider = &Weapon;
		result.OtherCollider = &Body;
		result.SelfActivationId = Weapon.GetActivationId();
		result.FrameFraction = contact.Upper;
		result.FrameFractionLower = contact.Lower;
		result.ContactPoint = contact.Point;
		result.Normal = contact.Normal;
		return result;
	}
	return {};
}

// カプセル同士の衝突を判定する.
CollisionInfo TestCapsuleVsCapsule(const CapsuleCollider& A, const CapsuleCollider& B)
{
	if (A.IsSampledTraceSet()) { return TestSampledCapsule(A, B); }
	if (B.IsSampledTraceSet()) { return ReverseTraceInfo(TestSampledCapsule(B, A)); }
	if ((A.IsVerticalSweepActive() || B.IsVerticalSweepActive()) && A.IsVertical() && B.IsVertical() &&
		(A.IsVerticalSweepActive() || A.CanReceiveSweep()) && (B.IsVerticalSweepActive() || B.CanReceiveSweep()))
	{
		const CollisionInfo swept = TestVerticalSweep(A, B);
		if (swept.IsHit) { return swept; }
	}
	CollisionInfo info{};

	DirectX::XMVECTOR p1{}, p2{}, q1{}, q2{};
	A.GetSegment(p1, p2);
	B.GetSegment(q1, q2);

	// 線分P(A側)と線分Q(B側)の最短点を求める(Closest Point Segment-Segment).
	const DirectX::XMVECTOR r = DirectX::XMVectorSubtract(p2, p1);
	const DirectX::XMVECTOR s = DirectX::XMVectorSubtract(q2, q1);
	const DirectX::XMVECTOR e = DirectX::XMVectorSubtract(p1, q1);

	const float a_val = DirectX::XMVectorGetX(DirectX::XMVector3Dot(r, r));
	const float e_val = DirectX::XMVectorGetX(DirectX::XMVector3Dot(r, s));
	const float f_val = DirectX::XMVectorGetX(DirectX::XMVector3Dot(s, s));
	const float g_val = DirectX::XMVectorGetX(DirectX::XMVector3Dot(r, e));
	const float h_val = DirectX::XMVectorGetX(DirectX::XMVector3Dot(s, e));

	constexpr float EPSILON = 1e-6f;
	float s_param = 0.0f;
	float t_param = 0.0f;
	const float k = a_val * f_val - e_val * e_val;

	if (a_val < EPSILON)
	{
		s_param = 0.0f;
		t_param = (f_val < EPSILON) ? 0.0f : std::clamp(h_val / f_val, 0.0f, 1.0f);
	}
	else if (f_val < EPSILON)
	{
		t_param = 0.0f;
		s_param = std::clamp(-g_val / a_val, 0.0f, 1.0f);
	}
	else
	{
		if (k >= EPSILON) { s_param = std::clamp((e_val * h_val - f_val * g_val) / k, 0.0f, 1.0f); }
		t_param = (s_param * e_val + h_val) / f_val;
		// 相手の端点へ寄せたら、平行な場合も自分側の最近点を求め直す.
		if (t_param < 0.0f)
		{
			t_param = 0.0f;
			s_param = std::clamp(-g_val / a_val, 0.0f, 1.0f);
		}
		else if (t_param > 1.0f)
		{
			t_param = 1.0f;
			s_param = std::clamp((e_val - g_val) / a_val, 0.0f, 1.0f);
		}
	}

	const DirectX::XMVECTOR closest_p = DirectX::XMVectorAdd(p1, DirectX::XMVectorScale(r, s_param));
	const DirectX::XMVECTOR closest_q = DirectX::XMVectorAdd(q1, DirectX::XMVectorScale(s, t_param));

	const DirectX::XMVECTOR v_shortest = DirectX::XMVectorSubtract(closest_q, closest_p); // A -> B方向.
	const float dist_sq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(v_shortest));

	const float required_distance    = A.GetRadius() + B.GetRadius();
	const float required_distance_sq = required_distance * required_distance;

	if (dist_sq <= required_distance_sq)
	{
		info.IsHit = true;

		const float distance    = std::sqrt(dist_sq);
		const DirectX::XMVECTOR v_normal  = DirectX::XMVector3Normalize(v_shortest);
		const DirectX::XMVECTOR v_contact = DirectX::XMVectorScale(DirectX::XMVectorAdd(closest_p, closest_q), 0.5f);

		info.PenetrationDepth = required_distance - distance;
		DirectX::XMStoreFloat3(&info.Normal, v_normal);
		DirectX::XMStoreFloat3(&info.ContactPoint, v_contact);

		info.SelfCollider = &A;
		info.OtherCollider = &B;
	}

	return info;
}

// カプセルと球の衝突を判定する.
CollisionInfo TestCapsuleVsSphere(const CapsuleCollider& Capsule, const SphereCollider& Sphere)
{
	if (Capsule.IsSampledTraceSet()) { return TestSampledCapsule(Capsule, Sphere); }
	CollisionInfo info{};

	DirectX::XMVECTOR p1{}, p2{};
	Capsule.GetSegment(p1, p2);

	const DirectX::XMFLOAT3 sphere_position = Sphere.GetPosition();
	const DirectX::XMVECTOR q = DirectX::XMLoadFloat3(&sphere_position);

	// 点Q(球の中心)から線分P1P2(カプセルの中心線分)への最短点を求める.
	const DirectX::XMVECTOR ab = DirectX::XMVectorSubtract(p2, p1);
	const DirectX::XMVECTOR ap = DirectX::XMVectorSubtract(q, p1);

	const float e = DirectX::XMVectorGetX(DirectX::XMVector3Dot(ap, ab));
	const float f = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(ab));

	DirectX::XMVECTOR closest_p{};
	if (e <= 0.0f)      { closest_p = p1; }
	else if (e >= f)    { closest_p = p2; }
	else                { closest_p = DirectX::XMVectorAdd(p1, DirectX::XMVectorScale(ab, e / f)); }

	const DirectX::XMVECTOR v_shortest = DirectX::XMVectorSubtract(q, closest_p); // Capsule -> Sphere方向.
	const float dist_sq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(v_shortest));

	const float required_distance    = Capsule.GetRadius() + Sphere.GetRadius();
	const float required_distance_sq = required_distance * required_distance;

	if (dist_sq <= required_distance_sq)
	{
		info.IsHit = true;

		const float distance   = std::sqrt(dist_sq);
		const DirectX::XMVECTOR v_normal = DirectX::XMVector3Normalize(v_shortest);
		const DirectX::XMVECTOR v_contact = DirectX::XMVectorAdd(closest_p, DirectX::XMVectorScale(v_normal, Capsule.GetRadius()));

		info.PenetrationDepth = required_distance - distance;
		DirectX::XMStoreFloat3(&info.Normal, v_normal);
		DirectX::XMStoreFloat3(&info.ContactPoint, v_contact);

		info.SelfCollider = &Capsule;
		info.OtherCollider = &Sphere;
	}

	return info;
}

// 球同士の衝突を判定する.
CollisionInfo TestSphereVsSphere(const SphereCollider& A, const SphereCollider& B)
{
	CollisionInfo info{};

	const DirectX::XMFLOAT3 position_a = A.GetPosition();
	const DirectX::XMFLOAT3 position_b = B.GetPosition();
	const DirectX::XMVECTOR v_a = DirectX::XMLoadFloat3(&position_a);
	const DirectX::XMVECTOR v_b = DirectX::XMLoadFloat3(&position_b);

	const DirectX::XMVECTOR v_shortest = DirectX::XMVectorSubtract(v_b, v_a); // A -> B方向.
	const float dist_sq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(v_shortest));

	const float required_distance    = A.GetRadius() + B.GetRadius();
	const float required_distance_sq = required_distance * required_distance;

	if (dist_sq <= required_distance_sq)
	{
		info.IsHit = true;

		const float distance    = std::sqrt(dist_sq);
		const DirectX::XMVECTOR v_normal  = DirectX::XMVector3Normalize(v_shortest);
		const DirectX::XMVECTOR v_contact = DirectX::XMVectorAdd(v_a, DirectX::XMVectorScale(v_normal, A.GetRadius()));

		info.PenetrationDepth = required_distance - distance;
		DirectX::XMStoreFloat3(&info.Normal, v_normal);
		DirectX::XMStoreFloat3(&info.ContactPoint, v_contact);

		info.SelfCollider = &A;
		info.OtherCollider = &B;
	}

	return info;
}

// ボックス同士の衝突を判定する.
CollisionInfo TestBoxVsBox(const BoxCollider& A, const BoxCollider& B)
{
	CollisionInfo info{};

	const DirectX::XMFLOAT3 pos_a = A.GetPosition();
	const DirectX::XMFLOAT3 pos_b = B.GetPosition();
	const DirectX::XMVECTOR center_a = DirectX::XMLoadFloat3(&pos_a);
	const DirectX::XMVECTOR center_b = DirectX::XMLoadFloat3(&pos_b);
	const DirectX::XMVECTOR to_b     = DirectX::XMVectorSubtract(center_b, center_a); // A -> B方向.

	const DirectX::XMFLOAT3& size_a = A.GetSize();
	const DirectX::XMFLOAT3& size_b = B.GetSize();
	const float half_ax = size_a.x * 0.5f, half_ay = size_a.y * 0.5f, half_az = size_a.z * 0.5f;
	const float half_bx = size_b.x * 0.5f, half_by = size_b.y * 0.5f, half_bz = size_b.z * 0.5f;

	DirectX::XMVECTOR axis_ax{}, axis_az{}, axis_bx{}, axis_bz{};
	A.GetLocalAxes(axis_ax, axis_az);
	B.GetLocalAxes(axis_bx, axis_bz);
	const DirectX::XMVECTOR axis_y  = DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f); // Yaw回転のみのため両者共通.

	// Yaw回転のみなので、分離軸は共通のY軸と両者のX/Z軸の5本で足りる.
	const DirectX::XMVECTOR candidate_axes[5] = { axis_y, axis_ax, axis_az, axis_bx, axis_bz };

	float min_overlap = (std::numeric_limits<float>::max)();
	DirectX::XMVECTOR best_normal = axis_y;

	for (const DirectX::XMVECTOR& axis : candidate_axes)
	{
		const float radius_a = std::fabs(DirectX::XMVectorGetX(DirectX::XMVector3Dot(axis_ax, axis))) * half_ax
		                      + std::fabs(DirectX::XMVectorGetY(axis)) * half_ay
		                      + std::fabs(DirectX::XMVectorGetX(DirectX::XMVector3Dot(axis_az, axis))) * half_az;
		const float radius_b = std::fabs(DirectX::XMVectorGetX(DirectX::XMVector3Dot(axis_bx, axis))) * half_bx
		                      + std::fabs(DirectX::XMVectorGetY(axis)) * half_by
		                      + std::fabs(DirectX::XMVectorGetX(DirectX::XMVector3Dot(axis_bz, axis))) * half_bz;

		const float signed_distance = DirectX::XMVectorGetX(DirectX::XMVector3Dot(to_b, axis));
		const float overlap = (radius_a + radius_b) - std::fabs(signed_distance);

		if (overlap < 0.0f) { return info; } // この軸で分離している = 衝突していない.

		if (overlap < min_overlap)
		{
			min_overlap  = overlap;
			best_normal  = (signed_distance >= 0.0f) ? axis : DirectX::XMVectorNegate(axis);
		}
	}

	info.IsHit = true;
	info.PenetrationDepth = min_overlap;
	DirectX::XMStoreFloat3(&info.Normal, DirectX::XMVector3Normalize(best_normal));

	// 接触点は近似(両中心の中点. 厳密な接触点の算出は行わない).
	const DirectX::XMVECTOR v_contact = DirectX::XMVectorScale(DirectX::XMVectorAdd(center_a, center_b), 0.5f);
	DirectX::XMStoreFloat3(&info.ContactPoint, v_contact);

	info.SelfCollider = &A;
	info.OtherCollider = &B;

	return info;
}

// ボックスと球の衝突を判定する.
CollisionInfo TestBoxVsSphere(const BoxCollider& Box, const SphereCollider& Sphere)
{
	CollisionInfo info{};

	const DirectX::XMFLOAT3 box_pos = Box.GetPosition();
	const DirectX::XMVECTOR v_box_center = DirectX::XMLoadFloat3(&box_pos);

	const DirectX::XMFLOAT3 sphere_pos = Sphere.GetPosition();
	const DirectX::XMVECTOR v_sphere_center = DirectX::XMLoadFloat3(&sphere_pos);

	// Yawでは高さが変わらないので、球の中心を箱の上下端に収める.
	const float half_y = Box.GetSize().y * 0.5f;
	const float local_y = std::clamp(DirectX::XMVectorGetY(v_sphere_center) - DirectX::XMVectorGetY(v_box_center), -half_y, half_y);
	const DirectX::XMVECTOR v_closest_xz = ClosestPointOnBoxXZ(Box, v_box_center, v_sphere_center);
	const DirectX::XMVECTOR closest = DirectX::XMVectorAdd(v_closest_xz, DirectX::XMVectorSet(0.0f, local_y, 0.0f, 0.0f));

	const DirectX::XMVECTOR v_shortest = DirectX::XMVectorSubtract(v_sphere_center, closest); // Box -> Sphere方向.
	const float dist_sq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(v_shortest));
	const float radius  = Sphere.GetRadius();

	if (dist_sq <= radius * radius)
	{
		info.IsHit = true;

		const float distance = std::sqrt(dist_sq);
		// 球の中心がBox内部にある場合(distance≈0)は法線が不定になるため上向きにフォールバック.
		const DirectX::XMVECTOR v_normal = (dist_sq > 1e-8f) ? DirectX::XMVector3Normalize(v_shortest) : DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

		info.PenetrationDepth = radius - distance;
		DirectX::XMStoreFloat3(&info.Normal, v_normal);
		DirectX::XMStoreFloat3(&info.ContactPoint, closest);

		info.SelfCollider = &Box;
		info.OtherCollider = &Sphere;
	}

	return info;
}

// ボックスとカプセルの衝突を判定する.
CollisionInfo TestBoxVsCapsule(const BoxCollider& Box, const CapsuleCollider& Capsule)
{
	if (Capsule.IsSampledTraceSet()) { return ReverseTraceInfo(TestSampledCapsule(Capsule, Box)); }
	CollisionInfo info{};

	// 通常の実体判定は鉛直カプセル. 武器軌道は上の専用経路で扱う.
	DirectX::XMVECTOR p1{}, p2{};
	Capsule.GetSegment(p1, p2);
	const float radius = Capsule.GetRadius();

	const DirectX::XMFLOAT3 box_pos = Box.GetPosition();
	const DirectX::XMVECTOR v_box_center = DirectX::XMLoadFloat3(&box_pos);

	const float half_y = Box.GetSize().y * 0.5f;

	// 箱とカプセル中心線の高さ範囲.
	const float box_min_y     = DirectX::XMVectorGetY(v_box_center) - half_y;
	const float box_max_y     = DirectX::XMVectorGetY(v_box_center) + half_y;
	const float capsule_min_y = (std::min)(DirectX::XMVectorGetY(p1), DirectX::XMVectorGetY(p2));
	const float capsule_max_y = (std::max)(DirectX::XMVectorGetY(p1), DirectX::XMVectorGetY(p2));

	// 鉛直カプセルなので、水平面の判定は中心線の片端だけでよい.
	const DirectX::XMVECTOR v_closest_xz = ClosestPointOnBoxXZ(Box, v_box_center, p1);
	const float capsule_y = std::clamp(DirectX::XMVectorGetY(v_box_center), capsule_min_y, capsule_max_y);
	const float box_y = std::clamp(capsule_y, box_min_y, box_max_y);

	const DirectX::XMVECTOR closest_on_box = DirectX::XMVectorSetY(v_closest_xz, box_y);

	const DirectX::XMVECTOR closest_on_capsule = DirectX::XMVectorSetY(p1, capsule_y);

	const DirectX::XMVECTOR v_shortest = DirectX::XMVectorSubtract(closest_on_capsule, closest_on_box); // Box -> Capsule方向.
	const float dist_sq = DirectX::XMVectorGetX(DirectX::XMVector3LengthSq(v_shortest));

	if (dist_sq <= radius * radius)
	{
		info.IsHit = true;

		const float distance = std::sqrt(dist_sq);
		const DirectX::XMVECTOR v_normal = (dist_sq > 1e-8f) ? DirectX::XMVector3Normalize(v_shortest) : DirectX::XMVectorSet(0.0f, 1.0f, 0.0f, 0.0f);

		info.PenetrationDepth = radius - distance;
		DirectX::XMStoreFloat3(&info.Normal, v_normal);
		DirectX::XMStoreFloat3(&info.ContactPoint, closest_on_box);

		info.SelfCollider = &Box;
		info.OtherCollider = &Capsule;
	}

	return info;
}

} // namespace CollisionMath
