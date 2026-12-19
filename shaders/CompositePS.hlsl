#include "Common.hlsli"

Texture2D<float4> galaxy : register(t1);

float stars(float2 pixel, float cellSize)
{
    uint2 cell = uint2(pixel / cellSize);
    uint seed = hash(cell.x + 65537u * cell.y);
    float2 center;
    center.x = random(seed);
    center.y = random(seed);
    float2 delta = (frac(pixel / cellSize) - 0.1 - 0.8 * center) * cellSize;
    float distance2 = dot(delta, delta);
    float light = pow(random(seed), 6.0);
    return light * (exp2(-2.4 * distance2) + 0.012 * exp2(-0.09 * distance2));
}

float4 main(float4 position : SV_Position) : SV_Target
{
    float2 p = position.xy;
    float2 uv = (p - screen * 0.5) / screen.y;
    float3 sky = float3(0.0012, 0.0022, 0.0075) * exp2(-2.4 * dot(uv, uv));
    sky += float3(0.53, 0.71, 1.0) * (0.12 * stars(p, 15.0) + 0.7 * stars(p, 53.0));

    // 浮動小数点ターゲットに加算した光を表示範囲に圧縮する。
    float3 hdr = galaxy.Load(int3(p, 0)).rgb + sky;
    float3 mapped = 1.0 - exp(-hdr);
    return float4(pow(abs(mapped), 1.0 / 2.2), 1.0);
}
