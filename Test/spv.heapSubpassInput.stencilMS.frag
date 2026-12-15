#version 460
#extension GL_EXT_descriptor_heap : require
#extension GL_EXT_heap_subpass_inputs : require

// Vulkan execution inputs and expected results: heapSubpassInputs.md.
layout(descriptor_heap) uniform usubpassInputMS stencilInputs[];
layout(push_constant) uniform Parameters {
    int sampleIndex;
} parameters;
layout(location = 0) out uint stencilResult;

void main()
{
    stencilResult = subpassStencilLoad(stencilInputs[6], parameters.sampleIndex).x;
}
