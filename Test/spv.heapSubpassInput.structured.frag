#version 460
#extension GL_EXT_descriptor_heap : require
#extension GL_EXT_structured_descriptor_heap : require
#extension GL_EXT_heap_subpass_inputs : require

struct SingleSample {
    subpassInput color;
    subpassInput depth;
    usubpassInput stencil;
};

struct MultiSample {
    isubpassInputMS color;
    subpassInputMS depth;
    isubpassInputMS stencil;
};

resourceheap Inputs {
    SingleSample singleInputs[2];
    MultiSample multiInputs[];
} inputs;

layout(location = 0) out vec4 singleColor;
layout(location = 1) out ivec4 multiColor;
layout(location = 2) out vec2 depthResults;
layout(location = 3) out uvec2 stencilResults;

void main()
{
    singleColor = subpassLoad(inputs.singleInputs[1].color, 2u);
    multiColor = subpassLoad(inputs.multiInputs[3].color, 1u, 2);
    depthResults = vec2(subpassDepthLoad(inputs.singleInputs[1].depth).x,
                        subpassDepthLoad(inputs.multiInputs[3].depth, 2).x);
    stencilResults = uvec2(subpassStencilLoad(inputs.singleInputs[1].stencil).x,
                           subpassStencilLoad(inputs.multiInputs[3].stencil, 2).x);
}
