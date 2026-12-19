// Renderer.h の FrameConstants と同じ順序でルート定数を受け取る。
cbuffer Frame : register(b0)
{
    float2 screen;
    float time;
    uint particleCount;
    float tilt;
    float azimuth;
    float zoom;
};

struct Particle
{
    float3 position;
    float size;
    float3 emission;
    float flare;
};

struct Sprite
{
    float4 position : SV_Position;
    float2 local : TEXCOORD0;
    float3 emission : COLOR0;
    float flare : TEXCOORD1;
};

// 同じ番号の星には毎フレーム同じ乱数列を割り当てる。
uint hash(uint value)
{
    value ^= value >> 16;
    value *= 0x7feb352du;
    value ^= value >> 15;
    value *= 0x846ca68bu;
    return value ^ (value >> 16);
}

float random(inout uint seed)
{
    seed += 0x9e3779b9u;
    return (hash(seed) >> 8) * (1.0 / 16777216.0);
}
