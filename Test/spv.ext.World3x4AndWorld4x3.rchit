#version 460
#extension GL_EXT_ray_tracing : require

// Both layouts of a matrix share one SPIR-V variable; only the 3x4 one is transposed.

layout(location = 0) rayPayloadInEXT vec4 hitValue;

void main()
{
    // the 3x4 matrix is used first
    vec3 normal = normalize(mat3(gl_ObjectToWorld3x4EXT) * vec3(1.0, 0.0, 0.0));
    vec3 position = gl_ObjectToWorldEXT * vec4(1.0);

    // the 4x3 matrix is used first, then again after the 3x4 one
    vec3 column = gl_WorldToObjectEXT[3];
    vec4 row = gl_WorldToObject3x4EXT[2];
    float element = gl_WorldToObjectEXT[2][1];

    hitValue = row + vec4(normal + position + column, element);
}
