#include "Common.hlsli"

StructuredBuffer<Particle> particles : register(t0);

float2 rotate(float2 p, float angle)
{
    float s, c;
    sincos(angle, s, c);
    return float2(c * p.x - s * p.y, s * p.x + c * p.y);
}

Sprite main(uint vertex : SV_VertexID, uint instance : SV_InstanceID)
{
    Particle star = particles[instance];
    float2 disk = rotate(star.position.xy, azimuth);
    disk.y = disk.y * cos(tilt) - star.position.z * sin(tilt);
    float2 center = rotate(disk, 0.30);

    // 4 頂点の triangle strip を画面に正対させる。サイズは高さ 720 px を基準とする。
    float2 corner = float2(vertex & 1, vertex >> 1) * 2.0 - 1.0;
    float scale = min(screen.x * 0.48, screen.y * 0.735) * zoom;
    float2 pixel = center * scale + corner * star.size * max(0.7, scale / 530.0);

    Sprite output;
    output.position = float4(pixel * 2.0 / screen, 0.0, 1.0);
    output.local = corner;
    output.emission = star.emission;
    output.flare = star.flare;
    return output;
}
