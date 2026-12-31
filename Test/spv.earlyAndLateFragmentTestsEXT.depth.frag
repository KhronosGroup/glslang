#version 450 core
#extension GL_EXT_shader_early_and_late_fragment_tests : require
layout(early_and_late_fragment_tests_ext) in;
layout(depth_greater) out float gl_FragDepth;
layout(location = 0) out vec4 fragColor;
layout(binding = 0, std430) buffer Counter { uint count; };
void main()
{
    atomicAdd(count, 1u);
    gl_FragDepth = gl_FragCoord.z + 0.1;
    fragColor = vec4(1.0);
}
