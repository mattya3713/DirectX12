#include "Header.hlsli"

// 合成: シーンカラー+Bloom(Param0.y=強度)を出力する.
float4 PS(VsOutput input) : SV_TARGET
{
    const float4 base  = tex0.Sample(smp, input.uv);
    const float4 bloom = tex1.Sample(smp, input.uv);

    float4 color = base + bloom * Param0.y;
    if (Param0.z != 0.0f)
    {
        float2 offset = input.uv - 0.5f;
        offset.x *= Param0.w;
        const float distance = length(offset);
        const float blend = smoothstep(Param0.x - 0.05f, Param0.x + 0.05f, distance);
        const float luma = dot(color.rgb, float3(0.299f, 0.587f, 0.114f));
        const float3 gray = float3(luma, luma, luma);
        color.rgb = Param0.z > 0.0f ? lerp(gray, color.rgb, blend) : lerp(color.rgb, gray, blend);
    }
    // 最終斬撃の白黒と斬線 (Param1.xy=接触位置, z=白黒, w=斬線).
    if (Param1.z > 0.0f)
    {
        const float luma = dot(color.rgb, float3(0.299f, 0.587f, 0.114f));
        const float contrast = smoothstep(0.12f, 0.83f, luma);
        float mono = lerp(saturate(luma), contrast, 0.75f);
        if (Param1.w > 0.0f)
        {
            float2 delta = input.uv - Param1.xy;
            delta.x *= Param0.w;
            const float2 axis = float2(0.908f, -0.419f);
            const float along = dot(delta, axis);
            const float across = dot(delta, float2(-axis.y, axis.x));
            const float taper = saturate(1.0f - abs(along) / 1.06f);
            const float edge = abs(across + 0.009f * along * along);
            const float core = (1.0f - smoothstep(0.010f, 0.015f, edge / max(0.01f, taper))) * smoothstep(0.0f, 0.08f, taper);
            const float outline = (1.0f - smoothstep(0.019f, 0.026f, edge / max(0.01f, taper))) * smoothstep(0.0f, 0.08f, taper);

            // 接点の短い交差光で、斬線のどこに力が掛かったかを見せる.
            const float spark_taper = saturate(1.0f - abs(across) / 0.145f);
            const float spark = (1.0f - smoothstep(0.006f, 0.010f,
                abs(along + 0.38f * across) / max(0.01f, spark_taper))) * smoothstep(0.0f, 0.14f, spark_taper);
            // 胴体と剣の間にだけ階調を残し、外側の発光を黒に沈める.
            const float focus_distance = length(delta / float2(0.66f, 0.45f));
            const float focus = 1.0f - smoothstep(0.30f, 1.0f, focus_distance);
            const float ink = mono * lerp(0.012f, 0.76f, focus) * (1.0f - 0.95f * outline);
            const float hit = lerp(ink, 1.0f, max(core, spark));
            mono = lerp(mono, hit, Param1.w);
        }
        color.rgb = lerp(color.rgb, float3(mono, mono, mono), Param1.z);
    }
    return color;
}
