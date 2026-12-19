#include "Common.hlsli"

RWStructuredBuffer<Particle> particles : register(u0);

static const float Tau = 6.2831853;

float scatter(inout uint seed)
{
    float a = random(seed);
    float b = random(seed);
    return a + b + random(seed) - 1.5;
}

// 1 スレッドが 1 粒子を担当する。前フレームに依存しないので任意の時刻を描画できる。
[numthreads(256, 1, 1)]
void main(uint3 id : SV_DispatchThreadID)
{
    if (id.x >= particleCount)
        return;

    uint seed = hash(id.x);
    // 近くの星に共通の軌道を与え、腕の中に星団を作る。
    uint cluster = hash(id.x / 32 + 1000000u);
    float family = random(cluster);
    float radius = random(cluster);
    float arm = floor(random(cluster) * 2.0);
    float offset = scatter(cluster);
    float spread = 0.004 + 0.046 * random(cluster);
    float r = abs(radius + spread * scatter(seed));
    float angle = arm * Tau * 0.5 + 4.5 * log(0.23 + radius) + 1.55;
    angle += 0.18 * sin(13.0 * radius + arm * 4.0) + 0.31 * offset;
    angle += 0.05 * sin(56.0 * radius + 4.0 * arm);
    angle += spread * scatter(seed) / (0.1 + r);
    float height = 0.022 * scatter(seed);

    bool disk = family < 0.23;
    if (disk)  // 淡い円盤と、厚みのある中心部
    {
        angle = Tau * random(seed);
        height *= 1.8 + 2.6 * exp(-r * 9.0);
    }
    else if (family < 0.46)  // 主腕から分岐する細い腕
    {
        angle += 1.9 - 1.7 * radius + 0.21 * sin(radius * 17.0);
    }

    // 腕は一定の角速度で回し、円盤の星は内側ほど速く公転させる。
    float speed = disk ? 0.095 / (0.23 + r) : 0.13;
    angle += speed * time;
    float2 orbit = r * float2(cos(angle), sin(angle));

    float temperature = random(seed);
    float3 warm = float3(1.0, 0.39, 0.10);
    float3 cool = lerp(float3(0.12, 0.16, 1.0), float3(0.07, 0.92, 1.0), random(cluster));
    float3 color = lerp(warm, cool, smoothstep(0.14, 0.39, r + temperature * 0.1));
    if (random(cluster) < 0.10 && r > 0.35)
        color = float3(1.0, 0.045, 0.25);

    float luminosity = random(seed);
    float brightness = 0.012 + 0.27 * pow(luminosity, 6.0);
    float size = 1.2 + 1.25 * luminosity;
    float flare = 0.0;
    if (random(seed) < 0.09)  // 星雲の拡散光
    {
        size = 11.0 + 38.0 * random(seed);
        brightness = 0.0045;
    }
    else if (luminosity > 0.9988)
    {
        size = 6.0 + 16.0 * random(seed);
        brightness = 2.5 + 1.4 * sin(time * 2.0 + 50.0 * temperature);
        color = lerp(color, 1.0, 0.23);
        flare = 1.0;
    }

    Particle star;
    star.position = float3(orbit, height);
    star.size = size;
    star.emission = color * brightness * (1.0 - smoothstep(0.61, 1.01, r));
    star.flare = flare;
    particles[id.x] = star;
}
