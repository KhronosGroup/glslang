#version 460
#extension GL_EXT_descriptor_heap : require
#extension GL_EXT_heap_subpass_inputs : require

// Vulkan execution inputs and expected results: heapSubpassInputs.md.
layout(descriptor_heap) uniform subpassInputMS floatInputs[];
layout(descriptor_heap) uniform isubpassInputMS intInputs[];
layout(descriptor_heap) uniform usubpassInputMS uintInputs[];

layout(push_constant) uniform Parameters {
    uint attachmentIndex;
    int sampleIndex;
} parameters;

layout(location = 0) out vec4 floatResult;
layout(location = 1) out ivec4 intResult;
layout(location = 2) out uvec4 uintResult;

void main()
{
    floatResult = subpassLoad(floatInputs[3], parameters.attachmentIndex, parameters.sampleIndex);
    intResult = subpassLoad(intInputs[5], parameters.attachmentIndex + 1u, parameters.sampleIndex);
    uintResult = subpassLoad(uintInputs[7], parameters.attachmentIndex + 2u, parameters.sampleIndex);
}
