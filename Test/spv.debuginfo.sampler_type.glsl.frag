#version 460

layout(rgba8, binding = 0) uniform image2D test_image2D;

layout(rgba8ui, binding = 1) uniform uimage2D test_uimage2D;

layout(binding = 2) uniform sampler test_sampler;

layout(binding = 3) uniform sampler2D test_sampler2D;

layout(binding = 4) uniform usampler3D test_usampler3D;

layout(binding = 5) uniform samplerCubeArray test_samplerCubeArray;

layout(binding = 6) uniform texture2DArray test_texture2DArray;

// Same physical array type, distinct source dimensions.
layout(binding = 7) uniform sampler2D first[2][3];
layout(binding = 8) uniform sampler2D second[3][2];
layout(location = 0) out vec4 color;

vec4 fetchRow(sampler2D row[3]) {
    return texelFetch(row[2], ivec2(0), 0);
}

vec4 fetchMatrix(sampler2D matrix[2][3]) {
    // The specialized fetchRow must retain its definition location and row type.
    return fetchRow(matrix[1]);
}

void main() {
    color = fetchMatrix(first) + texelFetch(second[2][1], ivec2(0), 0);
}
