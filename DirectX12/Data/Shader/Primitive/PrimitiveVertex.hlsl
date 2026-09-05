cbuffer PrimitiveConstants : register(b0)
{
    float4x4 WorldViewProj;
    float4 Color;
};
struct VSInput { float3 Position : POSITION; };
struct VSOutput { float4 Position : SV_POSITION; };
VSOutput main(VSInput input)
{
    VSOutput output;
    output.Position = mul(float4(input.Position, 1.0f), WorldViewProj);
    return output;
}
