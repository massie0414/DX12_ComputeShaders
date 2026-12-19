#include "Common.hlsli"

float4 main(Sprite input) : SV_Target
{
    float2 p = abs(input.local);
    float r2 = dot(p, p);
    float light = exp2(-8.0 * r2);
    if (input.flare > 0.5)
    {
        float rays = exp2(-100.0 * min(p.x, p.y) - 6.0 * max(p.x, p.y));
        light = exp2(-180.0 * r2) + 0.05 * light + 0.45 * rays;
    }
    return float4(input.emission * light, 1.0);
}
