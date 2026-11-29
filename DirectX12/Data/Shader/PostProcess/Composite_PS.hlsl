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
    // 最終斬撃では合成色の階調を残しながら黒と白を強調する (Param1.z=強度).
    if (Param1.z > 0.0f)
    {
        const float luma = dot(color.rgb, float3(0.299f, 0.587f, 0.114f));
        const float contrast = smoothstep(0.12f, 0.83f, luma);
        const float mono = lerp(saturate(luma), contrast, 0.75f);
        color.rgb = lerp(color.rgb, float3(mono, mono, mono), Param1.z);
    }
    return color;
}
