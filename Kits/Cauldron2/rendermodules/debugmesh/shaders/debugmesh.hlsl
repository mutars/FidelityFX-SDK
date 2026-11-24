cbuffer DebugMeshConstants : register(b0)
{
    float4x4 ViewProjection;
    float4   LightDirAndAmbient;
    float4   Intensity;
};

struct VertexIn
{
    float3 Position : POSITION;
    float3 Normal   : NORMAL;
    float3 Color    : COLOR0;
};

struct VertexOut
{
    float4 Position : SV_POSITION;
    float3 Normal   : NORMAL;
    float3 Color    : COLOR0;
};

VertexOut MainVS(VertexIn input)
{
    VertexOut output;
    output.Position = mul(ViewProjection, float4(input.Position, 1.0));
    output.Normal   = input.Normal;
    output.Color    = input.Color;
    return output;
}

float4 MainPS(VertexOut input) : SV_Target
{
    const float lambert = abs(dot(normalize(input.Normal), LightDirAndAmbient.xyz));
    const float shade   = LightDirAndAmbient.w + (1.0 - LightDirAndAmbient.w) * lambert;
    return float4(input.Color * shade * Intensity.x, 1.0);
}
