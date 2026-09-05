cbuffer PrimitiveConstants : register(b0)
{
    float4x4 WorldViewProj;
    float4 Color;
};
float4 main() : SV_TARGET { return Color; }
