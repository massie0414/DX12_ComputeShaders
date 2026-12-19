// 頂点バッファを使わずに画面全体を 1 枚の三角形で覆う。
float4 main(uint id : SV_VertexID) : SV_Position
{
    float2 corner = float2(id & 1, id >> 1);
    return float4(corner * 4.0 - 1.0, 0.0, 1.0);
}
