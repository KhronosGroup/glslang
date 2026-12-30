float4 main() : SV_Target0
{
    float3 f = float3(7.0, 8.0, 9.0);

    // As many components as the target, but f.z is not written and must keep its value
    f.xxy = float3(1.0, 2.0, 3.0);

    return float4(f, 1.0);
}
