# Heap subpass input test shaders

These shaders exercise the draft `GL_EXT_heap_subpass_inputs` extension in
[GLSL MR !158](https://gitlab.khronos.org/GLSL/GLSL/-/merge_requests/158).
The implementation uses revision 1 of the specification, as captured at commit
`efb0a4af573ed5af7147f5bb056c8503afa52808` on November 30, 2026. The extension
requires Vulkan semantics and `GL_EXT_descriptor_heap`; the structured tests
also require `GL_EXT_structured_descriptor_heap`.

The six execution shaders below are intended for reuse in Vulkan CTS. glslang's
tests compile them and check their SPIR-V; they do not execute a Vulkan device.
A CTS implementation needs the corresponding Vulkan descriptor heap and
extended input attachment support, including the attachment mappings described
below. The test harness must check the required device features, image formats,
sample counts, and descriptor sizes before running a case.

## Compilation and SPIR-V checks

For example:

```sh
glslang -V --target-env spirv1.4 spv.heapSubpassInput.indexed.frag -o indexed.spv
```

The new loads use `OpImageRead`, `DescriptorHeapExtendedKHR`, and
`SPV_KHR_descriptor_heap`. Indexed loads use `InputAttachmentIndexKHR`; depth and
stencil loads use `DepthInputAttachmentKHR` and `StencilInputAttachmentKHR`.
Multisample instructions place the `Sample` operand before the attachment index,
although the GLSL argument order is index followed by sample.

The public SPIRV-Tools revision pinned by `known_good.json` does not yet support
these draft operands or capability. Validation is disabled only for this test
group. The dedicated Google Tests inspect the binary masks, operand order and
types, function arguments, and rejection of invalid shader source. Full
validation of these binaries must be enabled when a compatible validator is
available. Existing subpass and descriptor heap test groups retain their usual
validation settings.

Heap loads of ordinary data also require `DescriptorHeapExtendedKHR`. This
includes bool values (stored as 32-bit unsigned integers) and copying ordinary
fields of a subpass-containing input parameter. These parameter copies live in
Function memory; descriptors continue to reference the original heap. Forwarded
parameters copy the caller's current data, and buffer descriptors still refer
to their original, possibly writable, buffer contents. The Google Tests cover
these cases, specialization-sized copies, and heap library compilation.

The pinned validator also stops tracing a buffer descriptor's heap origin at a
function parameter, so it rejects `OpBufferPointerEXT` through an otherwise valid
heap parameter. Buffer parameter tests check the generated access chains and
storage classes; a successful compile or library link alone does not imply full
SPIR-V validation for this case.

## Common execution setup

Use a 4 by 4 framebuffer, layer zero, and a fullscreen draw covering every sample.
At pixel `(x, y)`, let `q = x + 4*y`. Use sample count 1 for the single-sample
shaders and 4 for the multisample shaders. Let `s` be zero for a single-sample
image and the source sample number, 0 through 3, for a multisample image.

Heap slots and input attachment indices are different values. Populate each heap
view at the indicated slot using the device's descriptor size and alignment for
that descriptor type. Each descriptor must reference the image view and aspect
that the API makes available as the selected input attachment. Supply valid
descriptors in every accessed slot and configure the resource heap before the
draw. No sampler heap is required.

Initialize the input attachments with the following values:

| Input | Suggested format | Value at `(x, y, s)` |
| --- | --- | --- |
| Float color | `VK_FORMAT_R32G32B32A32_SFLOAT` | `(q+16*s, q+16*s+0.25, -q-16*s-0.5, 1)` |
| Signed color | `VK_FORMAT_R32G32B32A32_SINT` | `(-200-q-16*s, 100+q+16*s, -7, 3)` |
| Unsigned color | `VK_FORMAT_R32G32B32A32_UINT` | `(17+q+16*s, 257+q+16*s, 65535, 1)` |
| Depth | `VK_FORMAT_D32_SFLOAT` | `(1+q+16*s)/128` |
| Stencil | `VK_FORMAT_S8_UINT`, or a supported depth/stencil format | `13+q+32*s` |

Use supported alternatives where necessary, retaining values that are exactly
representable. For combined depth/stencil images, create the appropriate
aspect-specific views. Populate multisample images with distinct values per
sample, for example by drawing with full sample shading and `gl_SampleID`, or
with one sample mask per draw. A uniform clear alone cannot test sample selection.
Apply the required attachment transitions and producer-to-consumer dependencies
before reading the inputs.

Use matching color output formats: RGBA32 float/signed/unsigned for the indexed
cases, R32 float for depth, and R32 unsigned for stencil. Disable blending. Use
compatible sample counts for the render configuration; the multisample consumer
writes the selected source sample to every covered output sample. Read back
individual samples, or extract them in a subsequent pass, without averaging
integer or depth/stencil test results. Compare exactly for the suggested formats
and values.

## Execution cases

| Shader | Heap slot(s) | Attachment selection | Push constants | Expected output |
| --- | --- | --- | --- | --- |
| `spv.heapSubpassInput.indexed.frag` | float 3, signed 5, unsigned 7 | input indices 1, 2, 3 respectively | none | The three color input values at `s=0`, in output locations 0, 1, 2 |
| `spv.heapSubpassInput.indexedMS.frag` | float 3, signed 5, unsigned 7 | indices `base`, `base+1`, `base+2` | byte 0: `uint attachmentIndex=base`; byte 4: `int sampleIndex` | The three color input values at the selected sample |
| `spv.heapSubpassInput.depth.frag` | 4 | depth attachment input | none | Depth at `s=0` in output location 0 |
| `spv.heapSubpassInput.depthMS.frag` | 4 | depth attachment input | byte 0: `int sampleIndex` | Depth at the selected sample |
| `spv.heapSubpassInput.stencil.frag` | 6 | stencil attachment input | none | Stencil at `s=0` in output location 0 |
| `spv.heapSubpassInput.stencilMS.frag` | 6 | stencil attachment input | byte 0: `int sampleIndex` | Stencil at the selected sample |

For indexed MS, start with `base=1`, then repeat with another valid base and
update the API attachment mapping accordingly. For every MS case, run all four
sample indices. Keep heap slots unchanged so attachment indices cannot be
mistaken for heap indices. Set unused attachment mappings and heap descriptors
to distinct sentinel inputs where the API permits it.

For depth and stencil cases, configure the dedicated depth/stencil input
selection described by the Vulkan extension. These loads do not take a numbered
input attachment index. Only the `.x` component is compared. Stencil shaders
use integer subpass inputs as required by `StencilInputAttachmentKHR` in the
SPIR-V draft; the GLSL draft currently spells this overload with `gsubpassInput`.

## Additional compiler coverage

`spv.heapSubpassInput.structured.frag` covers nested resource heap structures,
fixed-size and runtime arrays, and signed stencil inputs.
`spv.heapSubpassInput.functions.frag` covers scalar parameters and forwarding,
including coexistence with classical descriptor-set subpass loads.
The Google Tests also cover aggregate parameters with different heap layouts,
expression origins, cross-compilation-unit calls, and invalid extension, heap,
type, stage, and overload combinations.
