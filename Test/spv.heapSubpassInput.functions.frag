#version 460
#extension GL_EXT_descriptor_heap : require
#extension GL_EXT_heap_subpass_inputs : require

// Parameter origins must be checked after all callers are available.
vec4 indexed(subpassInput inputValue, uint attachmentIndex)
{
    return subpassLoad(inputValue, attachmentIndex);
}

vec4 forwardInput(subpassInput inputValue)
{
    return indexed(inputValue, 3u);
}

vec4 depth(subpassInputMS inputValue, int sampleIndex)
{
    return subpassDepthLoad(inputValue, sampleIndex);
}

uvec4 stencil(const in usubpassInputMS inputValue, int sampleIndex)
{
    return subpassStencilLoad(inputValue, sampleIndex);
}

vec4 classical(subpassInput inputValue)
{
    return subpassLoad(inputValue);
}

layout(descriptor_heap) uniform subpassInput colors[];
layout(descriptor_heap) uniform subpassInputMS depths[];
layout(descriptor_heap) uniform usubpassInputMS stencils[];
layout(binding = 0, input_attachment_index = 0) uniform subpassInput boundInput;

layout(location = 0) out vec4 result;

void main()
{
    result = forwardInput(colors[7]) + depth(depths[5], 1) +
             vec4(stencil(stencils[3], 2)) + classical(boundInput);
}
