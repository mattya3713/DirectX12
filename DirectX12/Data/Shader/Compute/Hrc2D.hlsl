// Freeman, Sannikov, Margel, arXiv:2505.02041. Four directional, anisotropic cascades.
cbuffer Cascade : register(b0)
{
	uint Size;
	uint Span;
};

Texture2D<float4> Emission : register(t0);
Texture2D<float> Occlusion : register(t1);
Texture2D<float4> Intervals : register(t2);
Texture2D<float4> CoarseIntervals : register(t3);
Texture2D<float4> CoarseFluence : register(t4);
RWTexture2D<float4> Output : register(u0);

static const float4 VACUUM = float4(0, 0, 0, 1);
static const float TAU = 6.28318530718;

bool Inside(int2 p)
{
	return all(p >= 0) && all(p < int(Size));
}

int2 ToImage(int2 p, uint quadrant)
{
	if (quadrant == 0) { return p; }
	if (quadrant == 1) { return int2(Size - 1 - p.x, p.y); }
	if (quadrant == 2) { return p.yx; }
	return int2(p.y, Size - 1 - p.x);
}

int2 ToQuadrant(int2 p, uint quadrant)
{
	if (quadrant == 0) { return p; }
	if (quadrant == 1) { return int2(Size - 1 - p.x, p.y); }
	if (quadrant == 2) { return p.yx; }
	return int2(Size - 1 - p.y, p.x);
}

float4 Merge(float4 near_segment, float4 far_segment)
{
	return float4(near_segment.rgb + near_segment.a * far_segment.rgb, near_segment.a * far_segment.a);
}

float4 HalfCell(int2 pixel, float distance)
{
	if (!Inside(pixel)) { return VACUUM; }
	float t = pow(1.0 - saturate(Occlusion.Load(int3(pixel, 0))), distance);
	return float4(Emission.Load(int3(pixel, 0)).rgb * distance, t);
}

int2 Offset(uint span, uint direction)
{
	return int2(span, int(2 * direction) - int(span));
}

// Along the ray, probe spacing doubles. Across the ray, every row retains a probe.
float4 ReadInterval(uint span, int2 p, uint direction, uint quadrant, bool coarse)
{
	if (!Inside(p)) { return VACUUM; }
	int3 address = int3((uint(p.x) / span) * (span + 1) + direction, quadrant * Size + p.y, 0);
	return coarse ? CoarseIntervals.Load(address) : Intervals.Load(address);
}

float3 ReadFluence(uint span, int2 p, uint cone, uint quadrant)
{
	if (!Inside(p)) { return 0.0; }
	return CoarseFluence.Load(int3((uint(p.x) / span) * span + cone, quadrant * Size + p.y, 0)).rgb;
}

float ConeAngle(uint span, uint cone)
{
	float lower = float(2 * int(cone) - int(span)) / float(span);
	return atan(lower + (2.0 / span)) - atan(lower);
}

[numthreads(8, 8, 1)]
void Seed(uint3 id : SV_DispatchThreadID)
{
	if (id.x >= 2 * Size || id.y >= 4 * Size) { return; }
	uint quadrant = id.y / Size;
	int2 p = int2(id.x / 2, id.y % Size);
	int2 step = Offset(1, id.x % 2);
	float length_half = 0.5 * length(float2(step));
	Output[id.xy] = Merge(HalfCell(ToImage(p, quadrant), length_half),
		HalfCell(ToImage(p + step, quadrant), length_half));
}

float4 JoinChildren(int2 p, uint first, uint second, uint quadrant)
{
	uint half_span = Span / 2;
	return Merge(ReadInterval(half_span, p, first, quadrant, false),
		ReadInterval(half_span, p + Offset(half_span, first), second, quadrant, false));
}

[numthreads(8, 8, 1)]
void MergeUp(uint3 id : SV_DispatchThreadID)
{
	if (id.x >= Size + Size / Span || id.y >= 4 * Size) { return; }
	int2 p = int2((id.x / (Span + 1)) * Span, id.y % Size);
	uint quadrant = id.y / Size;
	uint direction = id.x % (Span + 1);
	uint lower = direction / 2;
	uint upper = (direction + 1) / 2;

	// Odd directions use both orders of the two child slopes, which share an endpoint.
	float4 forward = JoinChildren(p, lower, upper, quadrant);
	Output[id.xy] = (lower == upper) ? forward : 0.5 * (forward + JoinChildren(p, upper, lower, quadrant));
}

[numthreads(8, 8, 1)]
void Top(uint3 id : SV_DispatchThreadID)
{
	if (id.x >= Size || id.y >= 4 * Size) { return; }
	uint quadrant = id.y / Size;
	int2 p = int2(0, id.y % Size);
	float3 a = ReadInterval(Span, p, id.x, quadrant, false).rgb;
	float3 b = ReadInterval(Span, p, id.x + 1, quadrant, false).rgb;
	// Beyond the texture boundary there is no incoming light.
	Output[id.xy] = float4(0.5 * (a + b) * ConeAngle(Span, id.x), 0);
}

float3 Follow(uint span, int2 p, uint direction, uint child, uint quadrant, bool coarse)
{
	float4 interval = ReadInterval(span, p, direction, quadrant, coarse);
	float3 far_light = ReadFluence(2 * Span, p + Offset(span, direction), child, quadrant);
	return ConeAngle(2 * Span, child) * interval.rgb + interval.a * far_light;
}

float3 Reconstruct(int2 p, uint cone, uint child, uint quadrant)
{
	float3 light = 0.0;
	// Interpolate the paired traces after applying each interval to its own endpoint.
	if ((uint(p.x) / Span) % 2 != 0) {
		float weight = (child % 2 == 0) ? 0.25 : 0.75;
		light = lerp(Follow(Span, p, cone, child, quadrant, false),
			Follow(Span, p, cone + 1, child, quadrant, false), weight);
	}
	else {
		float3 at_probe = ReadFluence(2 * Span, p, child, quadrant);
		float3 across = 0.5 * (Follow(2 * Span, p, child, child, quadrant, true)
			+ Follow(2 * Span, p, child + 1, child, quadrant, true));
		light = 0.5 * (at_probe + across);
	}
	return light;
}

[numthreads(8, 8, 1)]
void MergeDown(uint3 id : SV_DispatchThreadID)
{
	if (id.x >= Size || id.y >= 4 * Size) { return; }
	int2 p = int2((id.x / Span) * Span, id.y % Size);
	uint cone = id.x % Span;
	uint quadrant = id.y / Size;
	float3 light = Reconstruct(p, cone, 2 * cone, quadrant) + Reconstruct(p, cone, 2 * cone + 1, quadrant);
	Output[id.xy] = float4(light, 0);
}

[numthreads(8, 8, 1)]
void Resolve(uint3 id : SV_DispatchThreadID)
{
	if (any(id.xy >= Size)) { return; }
	float3 light = 0.0;
	[unroll]
	for (uint quadrant = 0; quadrant < 4; ++quadrant) {
		light += ReadFluence(1, ToQuadrant(int2(id.xy), quadrant), 0, quadrant);
	}
	Output[id.xy] = float4(light / TAU, 1);
}
