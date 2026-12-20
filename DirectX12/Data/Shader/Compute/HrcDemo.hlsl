cbuffer Demo : register(b0)
{
	uint Size;
	uint LightCount;
	float2 LightPosition;
	float2 WallPosition;
	uint OcclusionEnabled;
};

Texture2D<float4> Lighting : register(t0);
RWTexture2D<float4> Color : register(u0);
RWTexture2D<float> Mask : register(u1);

static const float2 EXTRA_LIGHTS[7] = {
	float2(0.76, 0.18), float2(0.30, 0.80), float2(0.15, 0.19), float2(0.84, 0.71),
	float2(0.54, 0.15), float2(0.16, 0.65), float2(0.86, 0.44)
};
static const float3 PALETTE[3] = {
	float3(1.0, 0.34, 0.09), float3(0.10, 0.51, 1.0), float3(0.30, 1.0, 0.67)
};

bool IsWall(float2 uv)
{
	return all(abs(uv - WallPosition) < float2(0.022, 0.207));
}

float3 Source(float2 uv, float2 center, float radius, float3 tint)
{
	return tint * (1.0 - smoothstep(0.75 * radius, radius, length(uv - center)));
}

[numthreads(8, 8, 1)]
void Generate(uint3 id : SV_DispatchThreadID)
{
	if (any(id.xy >= Size)) { return; }
	float2 uv = (float2(id.xy) + 0.5) / Size;
	float3 emission = 1.5 * Source(uv, LightPosition, 0.067, PALETTE[0]);
	for (uint i = 1; i < LightCount; ++i) {
		emission += Source(uv, EXTRA_LIGHTS[i - 1], 0.025, PALETTE[i % 3]);
	}
	Color[id.xy] = float4(emission, 1);
	Mask[id.xy] = (OcclusionEnabled != 0 && IsWall(uv)) ? 1.0 : 0.0;
}

[numthreads(8, 8, 1)]
void Display(uint3 id : SV_DispatchThreadID)
{
	if (any(id.xy >= Size)) { return; }
	float2 uv = (float2(id.xy) + 0.5) / Size;
	float3 light = max(Lighting.Load(int3(id.xy, 0)).rgb, 0.0);
	float3 mapped = 1.0 - exp(-0.62 * light);
	float3 color = pow(mapped + (1.0 - mapped) * float3(0.007, 0.010, 0.016), 1.0 / 2.2);
	if (IsWall(uv)) { color = float3(0.30, 0.33, 0.39); }
	Color[id.xy] = float4(color, 1);
}
