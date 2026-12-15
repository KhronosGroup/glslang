#version 460
#extension GL_EXT_descriptor_heap : require
#extension GL_EXT_heap_subpass_inputs : require

#ifndef GL_EXT_heap_subpass_inputs
#error GL_EXT_heap_subpass_inputs must be defined
#endif

// Vulkan execution inputs and expected results: heapSubpassInputs.md.
layout(descriptor_heap) uniform subpassInput floatInputs[];
layout(descriptor_heap) uniform isubpassInput intInputs[];
layout(descriptor_heap) uniform usubpassInput uintInputs[];

layout(location = 0) out vec4 floatResult;
layout(location = 1) out ivec4 intResult;
layout(location = 2) out uvec4 uintResult;

void main()
{
    // Heap descriptor slots and input attachment indices deliberately differ.
    floatResult = subpassLoad(floatInputs[3], 1u);
    intResult = subpassLoad(intInputs[5], 2u);
    uintResult = subpassLoad(uintInputs[7], 3u);
}
