cbuffer Scene : register(b0)
{
    float4x4 view;
    float4x4 proj;
    float3 eye;
    float padding;
};

cbuffer Stage : register(b1)
{
    float4 animation; // time, tension, parry, finisher.
    float4 player;
    float4 boss;
};

struct VertexOutput
{
    float4 position : SV_POSITION;
    float2 uv : TEXCOORD0;
};

struct PixelOutput
{
    float4 color : SV_TARGET;
    float depth : SV_DEPTH;
};

VertexOutput VS(uint Id : SV_VertexID)
{
    VertexOutput output;
    output.uv = float2((Id << 1) & 2, Id & 2);
    output.position = float4(output.uv * float2(2, -2) + float2(-1, 1), 0, 1);
    return output;
}

float Hash(float3 P)
{
    P = frac(P * 0.1031);
    P += dot(P, P.yzx + 33.33);
    return frac((P.x + P.y) * P.z);
}

float Noise(float3 P)
{
    float3 cell = floor(P);
    float3 f = frac(P);
    f = f * f * (3 - 2 * f);
    return lerp(lerp(lerp(Hash(cell), Hash(cell + float3(1,0,0)), f.x),
                     lerp(Hash(cell + float3(0,1,0)), Hash(cell + float3(1,1,0)), f.x), f.y),
                lerp(lerp(Hash(cell + float3(0,0,1)), Hash(cell + float3(1,0,1)), f.x),
                     lerp(Hash(cell + float3(0,1,1)), Hash(cell + float3(1,1,1)), f.x), f.y), f.z);
}

float Mist(float3 P)
{
    return Noise(P) * 0.58 + Noise(P * 2.03 + 11.7) * 0.28 + Noise(P * 4.11 + 23.3) * 0.14;
}

float3 Atmosphere(float3 Direction)
{
    float time = animation.x;
    float cloud = Mist(Direction * 2.5 + float3(time * 0.002, 0, -time * 0.001));
    float horizon = exp(-Direction.y * Direction.y * 8);
    float3 color = lerp(float3(0.060,0.112,0.22), float3(0.018,0.038,0.105), smoothstep(-0.15, 0.8, Direction.y));
    color += float3(0.040,0.065,0.105) * cloud + float3(0.035,0.051,0.085) * horizon;
    float azimuth = atan2(Direction.x, Direction.z);
    float shafts = pow(saturate(cos(azimuth * 9 + Direction.y * 1.5 + time * 0.008)), 18);
    shafts *= smoothstep(-0.08, 0.55, Direction.y) * (0.3 + cloud * 0.7);
    color += float3(0.09,0.085,0.06) * shafts;
    float alignment = dot(Direction, normalize(float3(0, 0.62, 1)));
    float halo = exp(-pow((alignment - 0.88) * 180, 2));
    halo += exp(-pow((alignment - 0.858) * 260, 2)) * 0.35;
    halo *= smoothstep(0.015, 0.2, Direction.y);
    color += float3(0.75,0.62,0.32) * halo * 0.52;

    float2 sphere = float2(atan2(Direction.x, Direction.z) / 6.2831853 + 0.5,
                          asin(clamp(Direction.y, -1.0, 1.0)) / 3.1415927 + 0.5);
    float2 stars = sphere * float2(320, 160) + float2(time * 0.006, 0);
    float2 cell = floor(stars);
    float seed = Hash(float3(cell, 7));
    float2 offset = float2(seed, Hash(float3(cell, 19))) * 0.55 + 0.225;
    float2 star_offset = frac(stars) - offset;
    float star = exp(-dot(star_offset, star_offset) * 180) * step(0.993, seed);
    color += float3(0.18,0.17,0.12) * star * (0.8 + 0.2 * sin(time * 0.18 + seed * 40));
    color += float3(0.035,0.018,0.012) * animation.y * horizon;
    color += float3(0.075,0.12,0.13) * animation.z * (horizon + halo * 0.4);
    return lerp(color, float3(0.19,0.20,0.38) + color * 0.15, animation.w * 0.60);
}

PixelOutput PS(VertexOutput Input)
{
    PixelOutput output;
    float3 view_ray = float3((Input.uv.x * 2 - 1) / proj[0][0], (1 - Input.uv.y * 2) / proj[1][1], 1);
    float3 ray = normalize(mul(view_ray, (float3x3)view));
    float3 sky = Atmosphere(ray);
    float3 color = sky;
    output.depth = 1;
    if (ray.y < -0.0001 && eye.y > -0.025)
    {
        float distance = (-0.025 - eye.y) / ray.y;
        float3 surface = eye + ray * distance;
        float4 clip = mul(proj, mul(view, float4(surface, 1)));
        float depth = clip.z / clip.w;
        if (depth >= 0 && depth < 1)
        {
            float radial = length(surface.xz);
            float phase = radial * 0.62;
            float line_width = max(fwidth(phase), 0.02);
            float ring = 1 - smoothstep(0.025, 0.025 + line_width, abs(frac(phase / 6.2831853 + 0.5) - 0.5) * 6.2831853);
            float grain = Mist(float3(surface.xz * 0.055, animation.x * 0.002));
            float3 floor_color = float3(0.065,0.101,0.18) + grain * float3(0.031,0.042,0.072);
            floor_color += Atmosphere(float3(ray.x, -ray.y, ray.z)) * 0.08;
            floor_color += float3(0.28,0.235,0.135) * ring * exp(-radial * 0.025) * 0.4;
            floor_color += animation.z * float3(0.08,0.12,0.13) * exp(-radial * 0.025);
            floor_color = lerp(floor_color, float3(0.125,0.165,0.295), animation.w * 0.60);
            float2 player_offset = (surface.xz - player.xz) / max(player.w, 0.1);
            float2 boss_offset = (surface.xz - boss.xz) / max(boss.w, 0.1);
            float shadow = exp(-dot(player_offset, player_offset) * 1.6) * exp(-abs(player.y) * 2)
                         + exp(-dot(boss_offset, boss_offset) * 1.6) * exp(-abs(boss.y) * 2);
            floor_color *= 1 - saturate(shadow * 0.48);
            float visibility = exp(-distance * 0.035);
            color = lerp(sky, floor_color, visibility);
            output.depth = depth;
        }
    }
    output.color = float4(color, 1);
    return output;
}
