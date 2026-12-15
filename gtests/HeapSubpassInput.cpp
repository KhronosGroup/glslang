// SPDX-FileCopyrightText: 2026 The Khronos Group Inc.
// SPDX-License-Identifier: BSD-3-Clause
// Copyright (C) 2026 The Khronos Group Inc.
//
// All rights reserved.
//
// Redistribution and use in source and binary forms, with or without
// modification, are permitted provided that the following conditions
// are met:
//
//    Redistributions of source code must retain the above copyright
//    notice, this list of conditions and the following disclaimer.
//
//    Redistributions in binary form must reproduce the above
//    copyright notice, this list of conditions and the following
//    disclaimer in the documentation and/or other materials provided
//    with the distribution.
//
//    Neither the name of The Khronos Group Inc. nor the names of its
//    contributors may be used to endorse or promote products derived
//    from this software without specific prior written permission.
//
// THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
// "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
// LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS
// FOR A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE
// COPYRIGHT HOLDERS OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT,
// INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING,
// BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
// LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
// CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT
// LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN
// ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN IF ADVISED OF THE
// POSSIBILITY OF SUCH DAMAGE.

#include "TestFixture.h"
#include "SPIRV/NonSemanticShaderDebugInfo.h"

#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace glslangtest {
namespace {

const std::string preamble = R"glsl(#version 460
#extension GL_EXT_descriptor_heap : require
#extension GL_EXT_heap_subpass_inputs : require
)glsl";

class HeapSubpassInputTest : public ::testing::Test {
protected:
    struct Result {
        bool success;
        std::string log;
        std::vector<uint32_t> spirv;
    };

    Result compile(const std::vector<std::string>& sources, EShLanguage stage = EShLangFragment,
                   bool debug = false, bool keepUncalled = false, bool compileOnly = false,
                   glslang::EShTargetLanguageVersion target = glslang::EShTargetSpv_1_4)
    {
        const auto messages = static_cast<EShMessages>(EShMsgSpvRules | EShMsgVulkanRules |
                                                       (keepUncalled ? EShMsgKeepUncalled : EShMsgDefault));
        std::vector<std::unique_ptr<glslang::TShader>> shaders;
        glslang::TProgram program;
        for (const auto& source : sources) {
            auto shader = std::make_unique<glslang::TShader>(stage);
            const char* text = source.c_str();
            shader->setStrings(&text, 1);
            shader->setEnvInput(glslang::EShSourceGlsl, stage, glslang::EShClientVulkan, 100);
            shader->setEnvClient(glslang::EShClientVulkan, glslang::EShTargetVulkan_1_1);
            shader->setEnvTarget(glslang::EShTargetSpv, target);
            if (compileOnly)
                shader->setCompileOnly();
            if (!shader->parse(GetDefaultResources(), 460, false, messages))
                return {false, shader->getInfoLog(), {}};
            program.addShader(shader.get());
            shaders.push_back(std::move(shader));
        }
        if (!compileOnly && !program.link(messages))
            return {false, program.getInfoLog(), {}};

        Result result{true, program.getInfoLog(), {}};
        glslang::SpvOptions options;
        options.compileOnly = compileOnly;
        options.disableOptimizer = true;
        options.generateDebugInfo = debug;
        options.emitNonSemanticShaderDebugInfo = debug;
        // The public validator does not yet know DescriptorHeapExtendedKHR.
        // Check the actual binary operands and call types below.
        options.validate = false;
        glslang::GlslangToSpv(*(compileOnly ? shaders.front()->getIntermediate() : program.getIntermediate(stage)),
                              result.spirv, &options);
        return result;
    }

    // These shaders only read plain heap data at the entry-point call site.
    // Helpers must read their own copies, including when forwarding parameters.
    void checkParameterDataCopies(const Result& result, bool bufferWrites = false)
    {
        ASSERT_TRUE(result.success) << result.log;
        ASSERT_GE(result.spirv.size(), 5u);
        std::map<uint32_t, uint32_t> valueTypes;
        std::map<uint32_t, spv::StorageClass> pointerClasses;
        std::map<uint32_t, uint32_t> pointerRoots;
        std::set<uint32_t> functionParameters;
        std::set<uint32_t> boolTypes;
        uint32_t entryPoint = 0, currentFunction = 0;
        unsigned heapLoads = 0, localStores = 0, storageBufferStores = 0;
        bool extendedCapability = false;
        for (size_t offset = 5; offset < result.spirv.size();) {
            const auto* words = result.spirv.data() + offset;
            const unsigned count = words[0] >> spv::WordCountShift;
            ASSERT_GT(count, 0u);
            ASSERT_LE(offset + count, result.spirv.size());
            const auto op = static_cast<spv::Op>(words[0] & spv::OpCodeMask);
            bool hasResult, hasType;
            spv::HasResultAndType(op, &hasResult, &hasType);
            if (hasResult && hasType)
                valueTypes[words[2]] = words[1];
            switch (op) {
            case spv::Op::OpCapability:
                extendedCapability |= words[1] == static_cast<unsigned>(spv::Capability::DescriptorHeapExtendedKHR);
                break;
            case spv::Op::OpEntryPoint:
                entryPoint = words[2];
                break;
            case spv::Op::OpTypePointer:
            case spv::Op::OpTypeUntypedPointerKHR:
                pointerClasses[words[1]] = static_cast<spv::StorageClass>(words[2]);
                break;
            case spv::Op::OpTypeBool:
                boolTypes.insert(words[1]);
                break;
            case spv::Op::OpTypeVector:
            case spv::Op::OpTypeArray:
                if (boolTypes.count(words[2]))
                    boolTypes.insert(words[1]);
                break;
            case spv::Op::OpFunction:
                currentFunction = words[2];
                break;
            case spv::Op::OpFunctionParameter:
                functionParameters.insert(words[2]);
                pointerRoots[words[2]] = words[2];
                break;
            case spv::Op::OpVariable:
            case spv::Op::OpUntypedVariableKHR:
                pointerRoots[words[2]] = words[2];
                break;
            case spv::Op::OpAccessChain:
                pointerRoots[words[2]] = pointerRoots.at(words[3]);
                break;
            case spv::Op::OpUntypedAccessChainKHR:
                pointerRoots[words[2]] = pointerRoots.at(words[4]);
                break;
            case spv::Op::OpBufferPointerEXT:
                pointerRoots[words[2]] = words[2];
                break;
            case spv::Op::OpFunctionCall:
                for (unsigned i = 4; i < count; ++i) {
                    const auto storage = pointerClasses.find(valueTypes.at(words[i]));
                    if (storage != pointerClasses.end() && storage->second == spv::StorageClass::Function) {
                        // A nested call gets a new data copy, so its writes must
                        // not alias the caller's own input-parameter storage.
                        EXPECT_EQ(functionParameters.count(pointerRoots.at(words[i])), 0u);
                    }
                }
                break;
            case spv::Op::OpLoad:
                if (pointerClasses.at(valueTypes.at(words[3])) == spv::StorageClass::UniformConstant) {
                    ++heapLoads;
                    if (entryPoint != 0) {
                        EXPECT_EQ(currentFunction, entryPoint);
                    }
                    EXPECT_EQ(boolTypes.count(words[1]), 0u);
                }
                break;
            case spv::Op::OpStore: {
                const auto storage = pointerClasses.at(valueTypes.at(words[1]));
                EXPECT_NE(storage, spv::StorageClass::UniformConstant);
                localStores += storage == spv::StorageClass::Function;
                storageBufferStores += storage == spv::StorageClass::StorageBuffer;
                break;
            }
            default:
                break;
            }
            offset += count;
        }
        EXPECT_GT(heapLoads, 0u);
        EXPECT_GT(localStores, 0u);
        EXPECT_EQ(storageBufferStores > 0, bufferWrites);
        EXPECT_TRUE(extendedCapability);
    }

    void checkFunctions(const Result& result)
    {
        ASSERT_TRUE(result.success) << result.log;
        ASSERT_GE(result.spirv.size(), 5u);
        std::map<uint32_t, uint32_t> valueTypes;
        std::map<uint32_t, uint32_t> valueFunctions;
        std::map<uint32_t, uint32_t> functionTypes;
        std::map<uint32_t, std::vector<uint32_t>> parameterTypes;
        struct Call { uint32_t caller; std::vector<uint32_t> operands; };
        std::vector<Call> calls;
        std::vector<std::pair<uint32_t, uint32_t>> localUses;
        std::set<uint32_t> ids;
        uint32_t currentFunction = 0;
        for (size_t offset = 5; offset < result.spirv.size();) {
            const auto* words = result.spirv.data() + offset;
            const unsigned count = words[0] >> spv::WordCountShift;
            const auto op = static_cast<spv::Op>(words[0] & spv::OpCodeMask);
            ASSERT_GT(count, 0u);
            ASSERT_LE(offset + count, result.spirv.size());
            bool hasResult, hasType;
            spv::HasResultAndType(op, &hasResult, &hasType);
            if (hasResult) {
                const uint32_t id = words[hasType ? 2 : 1];
                EXPECT_GT(id, 0u);
                EXPECT_LT(id, result.spirv[3]);
                EXPECT_TRUE(ids.insert(id).second) << "duplicate result ID " << id;
                valueFunctions[id] = currentFunction;
                if (hasType)
                    valueTypes[id] = words[1];
            }
            switch (op) {
            case spv::Op::OpTypeFunction:
                parameterTypes[words[1]] = {words + 3, words + count};
                break;
            case spv::Op::OpFunction:
                currentFunction = words[2];
                functionTypes[words[2]] = words[4];
                break;
            case spv::Op::OpFunctionEnd:
                currentFunction = 0;
                break;
            case spv::Op::OpFunctionCall:
                calls.push_back({currentFunction, {words + 3, words + count}});
                break;
            case spv::Op::OpLoad:
                localUses.emplace_back(currentFunction, words[3]);
                break;
            case spv::Op::OpStore:
                localUses.emplace_back(currentFunction, words[1]);
                localUses.emplace_back(currentFunction, words[2]);
                break;
            case spv::Op::OpUntypedAccessChainKHR:
                localUses.emplace_back(currentFunction, words[4]);
                break;
            default:
                break;
            }
            offset += count;
        }
        ASSERT_FALSE(calls.empty());
        for (const auto& call : calls) {
            ASSERT_NE(functionTypes.count(call.operands[0]), 0u);
            const auto& types = parameterTypes.at(functionTypes.at(call.operands[0]));
            ASSERT_EQ(call.operands.size(), types.size() + 1);
            for (size_t i = 0; i < types.size(); ++i) {
                EXPECT_EQ(valueTypes.at(call.operands[i + 1]), types[i]);
                localUses.emplace_back(call.caller, call.operands[i + 1]);
            }
        }
        for (const auto& use : localUses) {
            ASSERT_NE(valueFunctions.count(use.second), 0u);
            EXPECT_TRUE(valueFunctions.at(use.second) == 0 || valueFunctions.at(use.second) == use.first)
                << "ID " << use.second << " belongs to another function";
        }
    }
};

TEST_F(HeapSubpassInputTest, ImageOperands)
{
    // Use distinct heap slot, attachment index, and sample values to catch
    // confusion between them, including the GLSL/SPIR-V operand reordering.
    for (const std::string prefix : {"", "i", "u"}) {
        for (bool multisample : {false, true}) {
            for (const std::string operation : {"subpassLoad", "subpassDepthLoad", "subpassStencilLoad"}) {
                if (operation == "subpassStencilLoad" && prefix.empty())
                    continue;
                const bool indexed = operation == "subpassLoad";
                const std::string source = preamble +
                    "layout(descriptor_heap) uniform " + prefix + "subpassInput" + (multisample ? "MS" : "") +
                    " inputs[];\nlayout(location=0) out " + prefix + "vec4 result;\n" +
                    "void main() { result = " + operation + "(inputs[3]" + (indexed ? ", 17u" : "") +
                    (multisample ? ", 2" : "") + "); }\n";
                SCOPED_TRACE(source);
                const auto result = compile({source});
                ASSERT_TRUE(result.success) << result.log;
                ASSERT_GE(result.spirv.size(), 5u);

                std::map<uint32_t, uint32_t> constantValues;
                std::map<uint32_t, uint32_t> constantTypes;
                std::map<uint32_t, uint32_t> integerSignedness;
                unsigned readCount = 0;
                bool hasExtendedCapability = false;
                bool hasResourceHeap = false;
                for (size_t offset = 5; offset < result.spirv.size();) {
                    const auto* words = result.spirv.data() + offset;
                    const unsigned count = words[0] >> spv::WordCountShift;
                    const auto op = static_cast<spv::Op>(words[0] & spv::OpCodeMask);
                    ASSERT_GT(count, 0u);
                    ASSERT_LE(offset + count, result.spirv.size());
                    if (op == spv::Op::OpTypeInt && words[2] == 32)
                        integerSignedness[words[1]] = words[3];
                    if (op == spv::Op::OpConstant && count == 4) {
                        constantValues[words[2]] = words[3];
                        constantTypes[words[2]] = words[1];
                    }
                    if (op == spv::Op::OpCapability && words[1] == 5188)
                        hasExtendedCapability = true;
                    if (op == spv::Op::OpDecorate) {
                        EXPECT_NE(words[2], static_cast<unsigned>(spv::Decoration::InputAttachmentIndex));
                        if (words[2] == static_cast<unsigned>(spv::Decoration::BuiltIn)) {
                            EXPECT_NE(words[3], static_cast<unsigned>(spv::BuiltIn::SamplerHeapEXT));
                            hasResourceHeap |= words[3] == static_cast<unsigned>(spv::BuiltIn::ResourceHeapEXT);
                        }
                    }
                    if (op == spv::Op::OpImageRead) {
                        ++readCount;
                        ASSERT_EQ(count, 6u + unsigned(multisample) + unsigned(indexed));
                        uint32_t expectedMask = indexed ? 0x100000u :
                            operation == "subpassDepthLoad" ? 0x40000u : 0x80000u;
                        if (multisample)
                            expectedMask |= 0x40u;
                        if (prefix == "i")
                            expectedMask |= 0x1000u;
                        if (prefix == "u")
                            expectedMask |= 0x2000u;
                        EXPECT_EQ(words[5], expectedMask);
                        if (multisample) {
                            EXPECT_EQ(constantValues.at(words[6]), 2u);
                            EXPECT_EQ(integerSignedness.at(constantTypes.at(words[6])), 1u);
                        }
                        if (indexed) {
                            const uint32_t index = words[6 + unsigned(multisample)];
                            EXPECT_EQ(constantValues.at(index), 17u);
                            EXPECT_EQ(integerSignedness.at(constantTypes.at(index)), 0u);
                        }
                    }
                    offset += count;
                }
                EXPECT_EQ(readCount, 1u);
                EXPECT_TRUE(hasExtendedCapability);
                EXPECT_TRUE(hasResourceHeap);
            }
        }
    }
}

TEST_F(HeapSubpassInputTest, RejectsInvalidUses)
{
    struct Case { const char* source; const char* error; };
    const Case cases[] = {
        {"#extension GL_EXT_heap_subpass_inputs : disable\n"
         "layout(descriptor_heap) uniform subpassInput inputs[];\nvoid main() {}",
         "GL_EXT_heap_subpass_inputs"},
        {"#extension GL_EXT_descriptor_heap : disable\n"
         "layout(descriptor_heap) uniform subpassInput inputs[];\nvoid main() {}",
         "GL_EXT_descriptor_heap"},
        {"layout(descriptor_heap) uniform subpassInput inputs[];\n"
         "#extension GL_EXT_heap_subpass_inputs : disable\n"
         "void main() { subpassLoad(inputs[0], 0u); }", "GL_EXT_heap_subpass_inputs"},
        {"layout(descriptor_heap) uniform subpassInput inputs[];\n"
         "void main() { subpassLoad(inputs[0]); }", "heap subpass input requires"},
        {"layout(descriptor_heap) uniform subpassInputMS inputs[];\n"
         "void main() { subpassLoad(inputs[0], 0); }", "heap subpass input requires"},
        {"layout(binding=0, input_attachment_index=0) uniform subpassInput inputValue;\n"
         "void main() { subpassLoad(inputValue, 0u); }", "must be read from the resource heap"},
        {"layout(binding=0, input_attachment_index=0) uniform subpassInput inputValue;\n"
         "void main() { subpassDepthLoad(inputValue); }", "must be read from the resource heap"},
        {"layout(binding=0, input_attachment_index=0) uniform usubpassInputMS inputValue;\n"
         "void main() { subpassStencilLoad(inputValue, 0); }", "must be read from the resource heap"},
        {"layout(descriptor_heap) uniform subpassInput inputs[];\n"
         "void main() { subpassStencilLoad(inputs[0]); }", "requires an integer subpass input"},
        {"layout(descriptor_heap) uniform subpassInput inputs[];\n"
         "void main() { subpassLoad(inputs[0], 0.5); }", "no matching overloaded function"},
        {"layout(descriptor_heap) uniform subpassInputMS inputs[];\n"
         "void main() { subpassDepthLoad(inputs[0]); }", "no matching overloaded function"},
        {"layout(descriptor_heap) uniform usubpassInput inputs[];\n"
         "void main() { subpassStencilLoad(inputs[0], 1); }", "no matching overloaded function"},
        {"layout(descriptor_heap, input_attachment_index=0) uniform subpassInput inputs[];\n"
         "void main() {}", "heap subpass inputs use the attachment specified by the load function"},
        {"#extension GL_EXT_structured_descriptor_heap : require\n"
         "struct Nested { subpassInput inputValue; };\n"
         "samplerheap BadHeap { Nested nested; } badHeap;\nvoid main() {}",
         "subpass inputs must be in the resource heap"},
        {"#extension GL_EXT_structured_descriptor_heap : require\n"
         "#extension GL_EXT_heap_subpass_inputs : disable\n"
         "struct Nested { subpassInput inputValue; };\n"
         "resourceheap Inputs { Nested nested; } inputs;\nvoid main() {}",
         "GL_EXT_heap_subpass_inputs"},
        {"#extension GL_EXT_shader_tile_image : require\n"
         "#extension GL_EXT_structured_descriptor_heap : require\n"
         "resourceheap Inputs { subpassInput value; } inputs;\nvoid main() {}",
         "GL_EXT_shader_tile_image"},
    };
    for (const auto& test : cases) {
        SCOPED_TRACE(test.source);
        const auto result = compile({preamble + test.source});
        EXPECT_FALSE(result.success);
        EXPECT_NE(result.log.find(test.error), std::string::npos) << result.log;
    }
    const auto compute = compile({preamble + "layout(descriptor_heap) uniform subpassInput inputs[];\n"
                                 "layout(local_size_x=1) in; void main() {}"}, EShLangCompute);
    EXPECT_FALSE(compute.success);
    EXPECT_NE(compute.log.find("not supported in this stage"), std::string::npos) << compute.log;
}

TEST_F(HeapSubpassInputTest, ChecksParameterOriginsAcrossCompilationUnits)
{
    for (bool heapLoad : {false, true}) {
        const std::string helper = preamble + "vec4 loadInput(subpassInput inputValue) { return " +
            (heapLoad ? "subpassLoad(inputValue, 1u); }\n" : "subpassLoad(inputValue); }\n");
        const std::string declarations =
            "vec4 loadInput(subpassInput inputValue);\n"
            "vec4 forwardInput(subpassInput inputValue) { return loadInput(inputValue); }\n"
            "layout(descriptor_heap) uniform subpassInput heapInputs[];\n"
            "layout(binding=0, input_attachment_index=0) uniform subpassInput boundInput;\n"
            "layout(location=0) out vec4 result;\n";
        for (bool heapArgument : {false, true}) {
            const std::string entry = preamble + declarations + "void main() { result = forwardInput(" +
                (heapArgument ? "heapInputs[3]" : "boundInput") + "); }\n";
            SCOPED_TRACE(helper + entry);
            const auto result = compile({entry, helper});
            EXPECT_EQ(result.success, heapLoad == heapArgument) << result.log;
            if (!result.success) {
                EXPECT_NE(result.log.find("subpass input"), std::string::npos) << result.log;
            }
        }
        // A single invalid caller must not be hidden by another valid caller.
        const std::string mixed = preamble + declarations +
            "void main() { result = forwardInput(heapInputs[3]) + forwardInput(boundInput); }\n";
        const auto result = compile({helper, mixed});
        EXPECT_FALSE(result.success);
        EXPECT_NE(result.log.find("subpass input"), std::string::npos) << result.log;

        // Origin constraints apply before dead-function elimination as well.
        const std::string unused = preamble + declarations + "void unused() { forwardInput(" +
            (heapLoad ? "boundInput" : "heapInputs[3]") + "); }\nvoid main() {}\n";
        const auto unusedResult = compile({helper, unused});
        EXPECT_FALSE(unusedResult.success);
        EXPECT_NE(unusedResult.log.find("subpass input"), std::string::npos) << unusedResult.log;
    }
}

TEST_F(HeapSubpassInputTest, FunctionArgumentTypesMatch)
{
    const auto result = compile({preamble + R"glsl(
vec4 loadInput(subpassInput value, uint index) { return subpassLoad(value, index); }
vec4 forwardInput(subpassInput value) { return loadInput(value, 1u); }
vec4 legacy(subpassInput value) { return subpassLoad(value); }
layout(descriptor_heap) uniform subpassInput inputs[];
layout(binding=0, input_attachment_index=0) uniform subpassInput boundInput;
layout(location=0) out vec4 result;
void main() { result = forwardInput(inputs[3]) + legacy(boundInput); }
)glsl"});
    ASSERT_TRUE(result.success) << result.log;
    ASSERT_GE(result.spirv.size(), 5u);
    std::map<uint32_t, uint32_t> valueTypes;
    std::map<uint32_t, uint32_t> functionTypes;
    std::map<uint32_t, std::vector<uint32_t>> parameterTypes;
    std::vector<std::vector<uint32_t>> calls;
    for (size_t offset = 5; offset < result.spirv.size();) {
        const auto* words = result.spirv.data() + offset;
        const unsigned count = words[0] >> spv::WordCountShift;
        ASSERT_GT(count, 0u);
        ASSERT_LE(offset + count, result.spirv.size());
        switch (static_cast<spv::Op>(words[0] & spv::OpCodeMask)) {
        case spv::Op::OpTypeFunction:
            parameterTypes[words[1]] = {words + 3, words + count};
            break;
        case spv::Op::OpFunction:
            functionTypes[words[2]] = words[4];
            break;
        case spv::Op::OpFunctionCall:
            calls.emplace_back(words + 3, words + count);
            break;
        case spv::Op::OpConstant:
        case spv::Op::OpFunctionParameter:
        case spv::Op::OpLoad:
        case spv::Op::OpVariable:
        case spv::Op::OpAccessChain:
        case spv::Op::OpUntypedAccessChainKHR:
            valueTypes[words[2]] = words[1];
            break;
        default:
            break;
        }
        offset += count;
    }
    ASSERT_EQ(calls.size(), 3u);
    for (const auto& call : calls) {
        const auto& types = parameterTypes.at(functionTypes.at(call[0]));
        ASSERT_EQ(call.size(), types.size() + 1);
        for (size_t i = 0; i < types.size(); ++i)
            EXPECT_EQ(valueTypes.at(call[i + 1]), types[i]);
    }
}

TEST_F(HeapSubpassInputTest, PreservesExpressionOrigins)
{
    const std::string declarations = preamble + R"glsl(
#extension GL_EXT_nonuniform_qualifier : require
layout(descriptor_heap) uniform subpassInput inputs[2];
layout(binding=0, input_attachment_index=0) uniform subpassInput boundInput;
layout(location=0) out vec4 result;
vec4 helper(subpassInput p) { return subpassLoad((0, nonuniformEXT(p)), 1u); }
)glsl";
    for (const std::string expression : {"(0, inputs[1])", "nonuniformEXT(inputs[1])",
                                         "inputs[nonuniformEXT(1)]"}) {
        SCOPED_TRACE(expression);
        const auto result = compile({declarations + "void main() { result = helper(" + expression + "); }"});
        checkFunctions(result);
    }
    for (const std::string expression : {"(0, boundInput)", "nonuniformEXT(boundInput)"}) {
        const auto result = compile({declarations + "void main() { result = helper(" + expression + "); }"});
        EXPECT_FALSE(result.success);
        EXPECT_NE(result.log.find("must be read from the resource heap"), std::string::npos) << result.log;
    }
}

TEST_F(HeapSubpassInputTest, PreservesAggregateParameterLayouts)
{
    const std::string source = preamble + R"glsl(
#extension GL_EXT_structured_descriptor_heap : require
layout(descriptor_heap, descriptor_stride=64, heap_offset=256) uniform subpassInput a[2];
layout(descriptor_heap, descriptor_stride=128) uniform subpassInput b[2];
layout(descriptor_heap, descriptor_stride=64) uniform subpassInput c[2];
layout(binding=0, input_attachment_index=0) uniform subpassInput boundInputs[2];
struct Pair { subpassInput values[2]; };
layout(heap_offset=512) resourceheap Inputs { Pair pairs[2]; } inputs;
layout(location=0) out vec4 result;
vec4 loadArray(subpassInput p[2], int index) {
    const int element = index;
    return subpassLoad(p[element], 1u);
}
vec4 forwardArray(subpassInput p[2], int index) { return loadArray(p, index); }
vec4 loadPair(Pair p, int index) { return forwardArray(p.values, index); }
vec4 loadPairs(Pair p[2]) { return loadPair(p[1], 0); }
vec4 legacy(subpassInput p[2]) { return subpassLoad(p[1]); }
void main() {
    result = forwardArray(a, 0) + forwardArray(b, 1) + forwardArray(c, 1) +
             loadPairs(inputs.pairs) + legacy(boundInputs);
}
)glsl";
    for (bool debug : {false, true}) {
        SCOPED_TRACE(debug);
        const auto result = compile({source}, EShLangFragment, debug);
        checkFunctions(result);
        ASSERT_TRUE(result.success) << result.log;
        std::map<uint32_t, uint32_t> constants;
        std::map<uint32_t, uint32_t> arrayStrides;
        std::set<uint32_t> accessedStrides;
        for (size_t offset = 5; offset < result.spirv.size();) {
            const auto* words = result.spirv.data() + offset;
            const unsigned count = words[0] >> spv::WordCountShift;
            switch (static_cast<spv::Op>(words[0] & spv::OpCodeMask)) {
            case spv::Op::OpConstant:
                if (count == 4)
                    constants[words[2]] = words[3];
                break;
            case spv::Op::OpDecorateId:
                if (words[2] == static_cast<unsigned>(spv::Decoration::ArrayStrideIdEXT))
                    arrayStrides[words[1]] = words[3];
                break;
            case spv::Op::OpUntypedAccessChainKHR:
                if (arrayStrides.count(words[3]) && constants.count(arrayStrides.at(words[3])))
                    accessedStrides.insert(constants.at(arrayStrides.at(words[3])));
                break;
            default:
                break;
            }
            offset += count;
        }
        EXPECT_NE(accessedStrides.count(64), 0u);
        EXPECT_NE(accessedStrides.count(128), 0u);
    }
}

TEST_F(HeapSubpassInputTest, PreservesNonuniformAggregateArguments)
{
    const std::string source = preamble + R"glsl(
#extension GL_EXT_nonuniform_qualifier : require
layout(descriptor_heap, descriptor_stride=64) uniform subpassInput inputs[2][2];
layout(binding=0, input_attachment_index=0) uniform subpassInput boundInputs[2];
layout(location=0) out int result;
int countInputs(subpassInput p[2]) { return p.length(); }
int forwardArray(subpassInput p[2]) { return countInputs(nonuniformEXT(p)); }
int forwardMatrix(subpassInput p[2][2]) { return forwardArray(nonuniformEXT(p)[1]); }
void main() {
    result = forwardArray(nonuniformEXT(inputs[1])) + countInputs(nonuniformEXT(boundInputs)) +
             forwardArray(nonuniformEXT(nonuniformEXT(inputs))[1]) + forwardMatrix(nonuniformEXT(inputs));
}
)glsl";
    for (bool debug : {false, true}) {
        SCOPED_TRACE(debug);
        const auto result = compile({source}, EShLangFragment, debug);
        checkFunctions(result);
        // Applying the qualifier must not materialize an array of descriptors.
        for (size_t offset = 5; offset < result.spirv.size();) {
            const auto op = static_cast<spv::Op>(result.spirv[offset] & spv::OpCodeMask);
            EXPECT_NE(op, spv::Op::OpLoad);
            EXPECT_NE(op, spv::Op::OpCopyObject);
            offset += result.spirv[offset] >> spv::WordCountShift;
        }
    }
}

TEST_F(HeapSubpassInputTest, CopiesNonuniformAggregateParameterData)
{
    const std::string source = preamble + R"glsl(
#extension GL_EXT_structured_descriptor_heap : require
#extension GL_EXT_nonuniform_qualifier : require
struct Record { subpassInput color; uint counter; bool enabled; };
struct Outer { Record values[2]; };
resourceheap H { Outer records[2]; } h;
layout(location=0) flat in int index;
layout(location=0) out uint result;
uint leaf(Record r) {
    r.counter += 17u;
    r.enabled = !r.enabled;
    return r.counter + uint(nonuniformEXT(r).enabled);
}
uint forwardRecord(Record r) {
    r.counter = 41u;
    return leaf(nonuniformEXT(nonuniformEXT(r))) + nonuniformEXT(r).counter;
}
uint forwardOuter(Outer r) {
    r.values[index].counter = 43u;
    return forwardRecord(nonuniformEXT(r).values[index]) + leaf(nonuniformEXT(r.values[index])) +
           nonuniformEXT(r).values[index].counter;
}
void main() { result = forwardOuter(nonuniformEXT(h.records)[index]); }
)glsl";
    for (bool debug : {false, true}) {
        for (bool library : {false, true}) {
            SCOPED_TRACE(debug);
            SCOPED_TRACE(library);
            std::string input = source;
            if (library)
                input.replace(input.find("void main()"), std::string::npos,
                              "uint readHeap() { return forwardOuter(nonuniformEXT(h.records)[index]); }\n");
            const auto result = compile({input}, EShLangFragment, debug, false, library);
            checkFunctions(result);
            checkParameterDataCopies(result);
        }
    }
}

TEST_F(HeapSubpassInputTest, PreservesNonuniformAggregateQualifierSemantics)
{
    // Without descriptor heaps, NonUniform decorations are observable on the
    // image operands. A call's actual argument must not qualify its formal.
    const auto result = compile({R"glsl(#version 460
#extension GL_EXT_heap_subpass_inputs : require
#extension GL_EXT_nonuniform_qualifier : require
layout(binding=0, input_attachment_index=0) uniform subpassInput inputs[2];
layout(location=0) out vec4 result;
vec4 plain(subpassInput p[2]) { return subpassLoad(p[1]); }
vec4 qualified(nonuniformEXT subpassInput p[2]) { return subpassLoad(p[1]); }
void main() {
    result = plain(nonuniformEXT(inputs)) + qualified(inputs) + subpassLoad(nonuniformEXT(inputs)[1]);
}
)glsl"});
    checkFunctions(result);
    std::map<uint32_t, std::string> names;
    std::set<uint32_t> nonuniform;
    uint32_t currentFunction = 0, entryPoint = 0;
    unsigned reads = 0;
    for (size_t offset = 5; offset < result.spirv.size();) {
        const auto* words = result.spirv.data() + offset;
        const unsigned count = words[0] >> spv::WordCountShift;
        switch (static_cast<spv::Op>(words[0] & spv::OpCodeMask)) {
        case spv::Op::OpName:
            names[words[1]] = reinterpret_cast<const char*>(words + 2);
            break;
        case spv::Op::OpEntryPoint:
            entryPoint = words[2];
            break;
        case spv::Op::OpDecorate:
            if (words[2] == static_cast<unsigned>(spv::Decoration::NonUniformEXT))
                nonuniform.insert(words[1]);
            break;
        case spv::Op::OpFunction:
            currentFunction = words[2];
            break;
        case spv::Op::OpImageRead:
            ++reads;
            EXPECT_EQ(nonuniform.count(words[3]) != 0,
                      currentFunction == entryPoint || names.at(currentFunction).find("qualified(") == 0);
            break;
        default:
            break;
        }
        offset += count;
    }
    EXPECT_EQ(reads, 3u);
}

TEST_F(HeapSubpassInputTest, NonuniformArrayConstructorChecks)
{
    const std::string declarations = R"glsl(#version 460
#extension GL_EXT_nonuniform_qualifier : require
struct Data { float weight; };
layout(binding=0, std140) uniform Buffer { float weights[2]; Data item; } data;
layout(location=0) out float result;
float first(float p[2]) { return p[0]; }
)glsl";
    const auto result = compile({declarations + R"glsl(
void main() {
    float values[2] = float[2](3.0, 5.0);
    result = first(nonuniformEXT(values)) + nonuniformEXT(data.weights)[1] + nonuniformEXT(data.item).weight;
}
)glsl"});
    checkFunctions(result);
    std::map<uint32_t, uint32_t> valueTypes;
    unsigned copies = 0;
    for (size_t offset = 5; offset < result.spirv.size();) {
        const auto* words = result.spirv.data() + offset;
        const unsigned count = words[0] >> spv::WordCountShift;
        const auto op = static_cast<spv::Op>(words[0] & spv::OpCodeMask);
        bool hasResult, hasType;
        spv::HasResultAndType(op, &hasResult, &hasType);
        if (hasResult && hasType)
            valueTypes[words[2]] = words[1];
        if (op == spv::Op::OpCopyObject) {
            ++copies;
            EXPECT_EQ(words[1], valueTypes.at(words[3]));
        }
        offset += count;
    }
    EXPECT_EQ(copies, 3u);

    const std::pair<const char*, const char*> invalid[] = {
        {"nonuniformEXT()", "not enough data provided for construction"},
        {"nonuniformEXT(1.0, 2.0)", "too many arguments"},
        {"nonuniformEXT(values, values)[0]", "too many arguments"},
        {"float[2](1.0)[0]", "array constructor needs one argument per array element"},
    };
    for (const auto& test : invalid) {
        SCOPED_TRACE(test.first);
        const auto rejected = compile({declarations + "void main() { float values[2]; result = " +
                                       test.first + "; }"});
        EXPECT_FALSE(rejected.success);
        EXPECT_NE(rejected.log.find(test.second), std::string::npos) << rejected.log;
    }
}

TEST_F(HeapSubpassInputTest, KeepsUncalledFunctions)
{
    const auto result = compile({preamble + R"glsl(
#extension GL_EXT_structured_descriptor_heap : require
struct Pair { subpassInput value; };
layout(buffer_type, std430) buffer DataBuffer { uint value; };
struct BufferPair { subpassInput value; DataBuffer data; };
resourceheap Inputs { Pair pair; } inputs;
vec4 unusedArray(subpassInput p[2]) { return subpassLoad(p[0], 1u); }
vec4 unusedStruct(Pair p) { return subpassDepthLoad(p.value); }
void unusedBuffer(BufferPair p) { p.data.value = 17u; }
void main() {}
)glsl"}, EShLangFragment, false, true);
    ASSERT_TRUE(result.success) << result.log;
    unsigned functions = 0;
    unsigned loads = 0;
    for (size_t offset = 5; offset < result.spirv.size();) {
        const uint32_t instruction = result.spirv[offset];
        const unsigned count = instruction >> spv::WordCountShift;
        ASSERT_GT(count, 0u);
        const auto op = static_cast<spv::Op>(instruction & spv::OpCodeMask);
        functions += op == spv::Op::OpFunction;
        loads += op == spv::Op::OpImageRead;
        offset += count;
    }
    EXPECT_EQ(functions, 4u);
    EXPECT_EQ(loads, 2u);
}

TEST_F(HeapSubpassInputTest, CopiesOrdinaryFieldsOfHeapParameters)
{
    const std::string source = preamble + R"glsl(
#extension GL_EXT_structured_descriptor_heap : require
struct Record { subpassInput color; uint counter; bool enabled; };
resourceheap H { Record record; } h;
layout(location=0) out uint result;
uint leaf(Record r) { r.counter += 17u; r.enabled = !r.enabled; return r.counter; }
uint forwardRecord(Record r) { r.counter = 41u; return leaf(r) + r.counter; }
void main() { result = forwardRecord(h.record); }
)glsl";
    for (bool debug : {false, true}) {
        SCOPED_TRACE(debug);
        for (bool library : {false, true}) {
            SCOPED_TRACE(library);
            std::string input = source;
            if (library) {
                const auto entry = input.find("void main()");
                input.replace(entry, std::string::npos, "uint readHeap() { return forwardRecord(h.record); }\n");
            }
            const auto result = compile({input}, EShLangFragment, debug, false, library);
            checkFunctions(result);
            checkParameterDataCopies(result);
        }
    }
}

TEST_F(HeapSubpassInputTest, CopiesAggregateDataBeforeLaterArgumentSideEffects)
{
    for (bool array : {false, true}) {
        SCOPED_TRACE(array);
        for (bool nonuniform : {false, true}) {
            SCOPED_TRACE(nonuniform);
            for (bool constInput : {false, true}) {
                SCOPED_TRACE(constInput);
                const std::string field = array ? "r.values[1].value" : "r.value";
                const std::string aggregate = array ? "r.values" : "r";
                const std::string argument = nonuniform ? "nonuniformEXT(" + aggregate + ")" : aggregate;
                const std::string callerType = array ? "Outer" : "Record";
                const auto result = compile({preamble +
                    "#extension GL_EXT_structured_descriptor_heap : require\n"
                    "#extension GL_EXT_nonuniform_qualifier : require\n"
                    "struct Record { subpassInput color; uint value; };\n"
                    "struct Outer { Record values[2]; };\n"
                    "resourceheap H { " + callerType + " record; } h;\n"
                    "layout(location=0) out uint result;\n"
                    "uint snapshot(" + (constInput ? "const in " : "") + "Record r" +
                    (array ? "[2]" : "") + ", uint ignored) { return r" + (array ? "[1]" : "") + ".value; }\n"
                    "uint forwardRecord(" + callerType + " r) { " + field + " = 5u; return snapshot(" +
                    argument + ", " + field + " = 9u); }\n"
                    "void main() { result = forwardRecord(h.record); }\n"});
                ASSERT_TRUE(result.success) << result.log;
                checkFunctions(result);
                checkParameterDataCopies(result);

                std::map<uint32_t, uint32_t> constants, pointerRoots;
                std::set<uint32_t> parameters;
                std::vector<std::pair<size_t, uint32_t>> loads, mutations;
                for (size_t offset = 5; offset < result.spirv.size();) {
                    const auto* words = result.spirv.data() + offset;
                    const unsigned count = words[0] >> spv::WordCountShift;
                    ASSERT_GT(count, 0u);
                    const auto op = static_cast<spv::Op>(words[0] & spv::OpCodeMask);
                    switch (op) {
                    case spv::Op::OpConstant:
                        if (count == 4)
                            constants[words[2]] = words[3];
                        break;
                    case spv::Op::OpFunctionParameter:
                        parameters.insert(words[2]);
                        [[fallthrough]];
                    case spv::Op::OpVariable:
                    case spv::Op::OpUntypedVariableKHR:
                        pointerRoots[words[2]] = words[2];
                        break;
                    case spv::Op::OpAccessChain:
                        pointerRoots[words[2]] = pointerRoots.at(words[3]);
                        break;
                    case spv::Op::OpUntypedAccessChainKHR:
                        pointerRoots[words[2]] = pointerRoots.at(words[4]);
                        break;
                    case spv::Op::OpLoad:
                        loads.emplace_back(offset, pointerRoots.at(words[3]));
                        break;
                    case spv::Op::OpStore:
                        if (constants[words[2]] == 9 && parameters.count(pointerRoots.at(words[1])))
                            mutations.emplace_back(offset, pointerRoots.at(words[1]));
                        break;
                    default:
                        break;
                    }
                    offset += count;
                }
                ASSERT_EQ(mutations.size(), 1u);
                unsigned snapshots = 0;
                for (const auto& load : loads) {
                    if (load.second == mutations[0].second) {
                        ++snapshots;
                        // Copy r's fields while value is still 5, before the
                        // second argument changes the caller's value to 9.
                        EXPECT_LT(load.first, mutations[0].first);
                    }
                }
                EXPECT_EQ(snapshots, 1u);
            }
        }
    }
}

TEST_F(HeapSubpassInputTest, CopiesNestedAndSpecializationSizedParameterData)
{
    const auto result = compile({preamble + R"glsl(
#extension GL_EXT_structured_descriptor_heap : require
layout(constant_id=2) const int N = 2;
struct Record { subpassInput color; uint counter; bvec3 flags; };
struct Outer { Record values[N]; uint counter[2]; };
resourceheap H { Outer records[2]; } h;
layout(location=0) flat in int index;
layout(location=0) out uint result;
uint leaf(Record r) { r.counter += 17u; r.flags.zy = bvec2(true); return r.counter; }
uint forwardConst(const in Record r) { return leaf(r); }
uint loadOuter(Outer r) {
    r.values[index].counter = 41u;
    return forwardConst(r.values[index]) + r.values[index].counter;
}
void main() { result = loadOuter(h.records[index]); }
)glsl"});
    checkFunctions(result);
    checkParameterDataCopies(result);
    // The copy loop bound must use N, not its default value.
    std::set<uint32_t> specConstants;
    bool usesSpecializationBound = false;
    for (size_t offset = 5; offset < result.spirv.size();) {
        const auto* words = result.spirv.data() + offset;
        const unsigned count = words[0] >> spv::WordCountShift;
        const auto op = static_cast<spv::Op>(words[0] & spv::OpCodeMask);
        if (op == spv::Op::OpSpecConstant)
            specConstants.insert(words[2]);
        if (op == spv::Op::OpSLessThan || op == spv::Op::OpULessThan)
            usesSpecializationBound |= specConstants.count(words[4]) != 0;
        offset += count;
    }
    EXPECT_TRUE(usesSpecializationBound);
}

TEST_F(HeapSubpassInputTest, CopiesLinkedBufferReferenceParameterData)
{
    const std::string common = preamble + R"glsl(
#extension GL_EXT_structured_descriptor_heap : require
#extension GL_EXT_buffer_reference2 : require
layout(buffer_reference, std430, buffer_reference_align=4) buffer Target { uint value; };
struct Record { subpassInput color; Target reference; mat2 matrix; };
)glsl";
    const std::string main = R"glsl(
resourceheap H { layout(row_major) Record a; layout(column_major) Record b; } h;
layout(location=0) out vec4 result;
vec4 readRecord(Record r);
void main() { result = readRecord(h.a) + readRecord(h.b); }
)glsl";
    const std::string helper = R"glsl(
vec4 readRecord(Record r) {
    r.reference.value += 1u;
    r.matrix[1] = vec2(3.0);
    return subpassLoad(r.color, 5u) + vec4(float(r.reference.value)) + vec4(r.matrix[1], 0, 0);
}
)glsl";
    const std::vector<std::vector<std::string>> sources = {
        {common + main + helper},
        {common + main, common + helper},
        {common + helper, common + main},
    };
    for (size_t order = 0; order < sources.size(); ++order) {
        SCOPED_TRACE(order);
        for (bool debug : {false, true}) {
            SCOPED_TRACE(debug);
            const auto result = compile(sources[order], EShLangFragment, debug);
            ASSERT_TRUE(result.success) << result.log;
            ASSERT_GE(result.spirv.size(), 5u);
            checkFunctions(result);
            std::map<uint32_t, uint32_t> valueTypes;
            std::map<uint32_t, uint32_t> pointeeTypes;
            std::set<uint32_t> physicalPointerTypes;
            unsigned referenceStores = 0;
            for (size_t offset = 5; offset < result.spirv.size();) {
                const auto* words = result.spirv.data() + offset;
                const unsigned count = words[0] >> spv::WordCountShift;
                ASSERT_GT(count, 0u);
                ASSERT_LE(offset + count, result.spirv.size());
                const auto op = static_cast<spv::Op>(words[0] & spv::OpCodeMask);
                bool hasResult, hasType;
                spv::HasResultAndType(op, &hasResult, &hasType);
                if (hasResult && hasType)
                    valueTypes[words[2]] = words[1];
                if (op == spv::Op::OpTypePointer) {
                    pointeeTypes[words[1]] = words[3];
                    if (words[2] == static_cast<unsigned>(spv::StorageClass::PhysicalStorageBuffer))
                        physicalPointerTypes.insert(words[1]);
                } else if (op == spv::Op::OpStore) {
                    // Check the SPIR-V store contract without requiring a
                    // particular choice of type deduplication or conversion.
                    const auto pointerType = valueTypes.at(words[1]);
                    const auto valueType = valueTypes.at(words[2]);
                    EXPECT_EQ(pointeeTypes.at(pointerType), valueType) << "OpStore at word " << offset;
                    referenceStores += physicalPointerTypes.count(valueType) != 0;
                }
                offset += count;
            }
            EXPECT_GT(referenceStores, 0u);
        }
    }
}

TEST_F(HeapSubpassInputTest, PreservesWritesThroughBufferDescriptors)
{
    const std::string source = preamble + R"glsl(
#extension GL_EXT_structured_descriptor_heap : require
layout(buffer_type, std430) buffer DataBuffer { uint value; };
struct Record { subpassInput color; DataBuffer data; uint counter; };
resourceheap H { Record record; } h;
layout(location=0) out uint result;
uint updateRecord(Record r) {
    r.counter = 17u;
    r.data.value = r.counter;
    return r.data.value;
}
)glsl";
    for (bool library : {false, true}) {
        for (bool debug : {false, true}) {
            SCOPED_TRACE(library);
            SCOPED_TRACE(debug);
            const auto result = compile({source + (library ? "uint readHeap() { return updateRecord(h.record); }\n" :
                "void main() { result = updateRecord(h.record); }\n")}, EShLangFragment, debug, false, library);
            checkFunctions(result);
            checkParameterDataCopies(result, true);
        }
    }
}

TEST_F(HeapSubpassInputTest, LoadsHeapBoolScalarsVectorsAndArrays)
{
    for (auto target : {glslang::EShTargetSpv_1_3, glslang::EShTargetSpv_1_4}) {
        SCOPED_TRACE(target);
        const auto result = compile({R"glsl(#version 460
#extension GL_EXT_descriptor_heap : require
#extension GL_EXT_structured_descriptor_heap : require
resourceheap H { bool enabled; bvec4 flags; bool table[2][2]; } h;
layout(location=0) flat in int index;
layout(location=0) out uvec4 result;
void main() {
    bool table[2][2] = h.table;
    result = uvec4(h.enabled, h.flags[index], all(h.flags.wyx), table[index][1]);
}
)glsl"}, EShLangFragment, false, false, false, target);
        checkParameterDataCopies(result);
        unsigned boolConversions = 0;
        for (size_t offset = 5; offset < result.spirv.size();) {
            const auto* words = result.spirv.data() + offset;
            const auto op = static_cast<spv::Op>(words[0] & spv::OpCodeMask);
            boolConversions += op == spv::Op::OpINotEqual;
            offset += words[0] >> spv::WordCountShift;
        }
        EXPECT_GE(boolConversions, 7u);
    }
}

TEST_F(HeapSubpassInputTest, HandlesSharedOriginGraphs)
{
    // Every level forwards the same parameter twice. Recomputing the complete
    // source set on both edges used to take exponential time, even for legacy
    // descriptor-set loads without the new subpass extension.
    std::string source = R"glsl(#version 460
#extension GL_EXT_descriptor_heap : require
layout(binding=0, input_attachment_index=0) uniform subpassInput inputValue;
layout(location=0) out vec4 result;
vec4 f0(subpassInput p) { return subpassLoad(p); }
)glsl";
    for (int i = 1; i <= 28; ++i) {
        const std::string callee = "f" + std::to_string(i - 1) + "(p)";
        source += "vec4 f" + std::to_string(i) + "(subpassInput p) { return " + callee + "+" + callee + "; }\n";
    }
    source += "void main() { result = f28(inputValue); }\n";
    const auto result = compile({source});
    checkFunctions(result);
}

TEST_F(HeapSubpassInputTest, ExportsEachSourceFunctionOnce)
{
    for (unsigned stride : {64u, 128u}) {
        SCOPED_TRACE(stride);
        const auto result = compile({preamble +
            "layout(descriptor_heap, descriptor_stride=64) uniform subpassInput a[2];\n"
            "layout(descriptor_heap, descriptor_stride=" + std::to_string(stride) + ") uniform subpassInput b[2];\n"
            "int countInputs(subpassInput p[2]) { return p.length(); }\n"
            "int countA() { return countInputs(a); }\n"
            "int countB() { return countInputs(b); }\n"}, EShLangFragment, false, false, true);
        checkFunctions(result);
        std::map<std::string, unsigned> exports;
        for (size_t offset = 5; offset < result.spirv.size();) {
            const auto* words = result.spirv.data() + offset;
            const unsigned count = words[0] >> spv::WordCountShift;
            const auto op = static_cast<spv::Op>(words[0] & spv::OpCodeMask);
            if (op == spv::Op::OpDecorate && words[2] == static_cast<unsigned>(spv::Decoration::LinkageAttributes) &&
                words[count - 1] == static_cast<unsigned>(spv::LinkageType::Export)) {
                std::string name;
                for (unsigned i = 3; i + 1 < count; ++i) {
                    for (unsigned byte = 0; byte < 4 && ((words[i] >> (8 * byte)) & 0xff); ++byte)
                        name.push_back(static_cast<char>((words[i] >> (8 * byte)) & 0xff));
                }
                ++exports[name];
            }
            offset += count;
        }
        EXPECT_EQ(exports.size(), 3u);
        EXPECT_EQ(exports["countInputs"], 1u);
        EXPECT_EQ(exports["countA"], 1u);
        EXPECT_EQ(exports["countB"], 1u);
    }
}

TEST_F(HeapSubpassInputTest, CompilesHeapLibrariesWithoutEntryPoints)
{
    const std::string source = R"glsl(#version 460
#extension GL_EXT_descriptor_heap : require
#extension GL_EXT_structured_descriptor_heap : require
layout(descriptor_heap) uniform texture2D textures[];
resourceheap Data { uint value; } data;
samplerheap State { sampler sampleState; } state;
vec4 readValue() { return textureLod(sampler2D(textures[1], state.sampleState), vec2(0), 0) + data.value; }
)glsl";
    for (auto target : {glslang::EShTargetSpv_1_3, glslang::EShTargetSpv_1_4, glslang::EShTargetSpv_1_6}) {
        for (bool library : {false, true}) {
            SCOPED_TRACE(target);
            SCOPED_TRACE(library);
            const auto result = compile({source + (library ? "" :
                "layout(location=0) out vec4 result;\nvoid main() { result = readValue(); }\n")},
                EShLangFragment, false, false, library, target);
            ASSERT_TRUE(result.success) << result.log;
            ASSERT_GE(result.spirv.size(), 5u);
            std::set<uint32_t> heapVariables;
            std::set<uint32_t> interface;
            unsigned entryPoints = 0;
            for (size_t offset = 5; offset < result.spirv.size();) {
                const auto* words = result.spirv.data() + offset;
                const unsigned count = words[0] >> spv::WordCountShift;
                const auto op = static_cast<spv::Op>(words[0] & spv::OpCodeMask);
                if (op == spv::Op::OpDecorate && words[2] == static_cast<unsigned>(spv::Decoration::BuiltIn) &&
                    (words[3] == static_cast<unsigned>(spv::BuiltIn::ResourceHeapEXT) ||
                     words[3] == static_cast<unsigned>(spv::BuiltIn::SamplerHeapEXT)))
                    heapVariables.insert(words[1]);
                if (op == spv::Op::OpEntryPoint) {
                    ++entryPoints;
                    // Entry-point name is "main", occupying two words.
                    interface.insert(words + 5, words + count);
                }
                offset += count;
            }
            EXPECT_EQ(heapVariables.size(), 2u);
            EXPECT_EQ(entryPoints, library ? 0u : 1u);
            for (auto heap : heapVariables)
                EXPECT_EQ(interface.count(heap), !library && target >= glslang::EShTargetSpv_1_4 ? 1u : 0u);
        }
    }
}

TEST_F(HeapSubpassInputTest, UsesValidDebugTypesForUntypedParameters)
{
    const auto result = compile({preamble + R"glsl(
layout(descriptor_heap) uniform subpassInput inputs[2];
layout(location=0) out int result;
int countInputs(subpassInput p[2]) { return p.length(); }
void main() { result = countInputs(inputs); }
)glsl"}, EShLangFragment, true);
    ASSERT_TRUE(result.success) << result.log;
    std::set<uint32_t> debugTypes;
    std::vector<uint32_t> pointees;
    for (size_t offset = 5; offset < result.spirv.size();) {
        const auto* words = result.spirv.data() + offset;
        const unsigned count = words[0] >> spv::WordCountShift;
        const auto op = static_cast<spv::Op>(words[0] & spv::OpCodeMask);
        if (op == spv::Op::OpExtInst) {
            if (words[4] >= NonSemanticShaderDebugInfoDebugTypeBasic && words[4] <= NonSemanticShaderDebugInfoDebugTypeTemplateParameterPack)
                debugTypes.insert(words[2]);
            if (words[4] == NonSemanticShaderDebugInfoDebugTypePointer)
                pointees.push_back(words[5]);
        }
        offset += count;
    }
    ASSERT_FALSE(pointees.empty());
    for (uint32_t pointee : pointees)
        EXPECT_NE(debugTypes.count(pointee), 0u);
}

} // anonymous namespace
} // namespace glslangtest
