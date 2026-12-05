// In HLSL, '*' on two matrices is a component-wise product.
// mul() is the matrix product.

cbuffer Matrices
{
    float3x3 m33a;
    float3x3 m33b;
    float2x3 m23a;
    float2x3 m23b;
    float2x2 m22;
}

float4 main() : SV_Target0
{
    float3x3 r0 = m33a * m33b;        // component-wise
    float2x3 r1 = m23a * m23b;        // component-wise, non-square
    float3x3 r2 = mul(m33a, m33b);    // matrix product
    float3x3 r3 = m33a;
    r3 *= m33b;                       // component-wise
    float2x2 r4 = m22 * 2.0;          // matrix times scalar is unchanged
    float2x2 r5 = m33a * m22;         // component-wise, m33a truncated to 2x2

    return float4(r0[0] + r1[0] + r2[0] + r3[0], r4[0][0] + r5[1][1]);
}
