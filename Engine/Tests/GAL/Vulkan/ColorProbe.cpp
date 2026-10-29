#include <memory>
#include <span>

#include <TestRunner.h>

#include <Runtime/GAL/GALBuffer.h>
#include <Runtime/GAL/GALDevice.h>
#include <Runtime/GAL/GALPipelineState.h>
#include <Runtime/GAL/GALResourceSet.h>
#include <Runtime/Shader/ShaderLibrary.h>

namespace SnowyArk
{

std::unique_ptr<GALPipelineState> TestRunner::CreateColorProbePipeline(GALDevice& device, ShaderLibrary& shaders, const Format colorFormat)
{
    constexpr ResourceBinding layout[] {
        { .binding = 0, .type = ResourceType::UniformBuffer, .stages = ShaderStages::Fragment },
        { .binding = 1, .type = ResourceType::SampledTexture, .stages = ShaderStages::Fragment },
    };
    return device.CreateGraphicsPipeline({ .shaderSpirv = shaders.GetSpirv("Passes/ColorProbe.spv"), .colorFormat = colorFormat, .resourceBindings = layout });
}

std::unique_ptr<GALResourceSet> TestRunner::CreateColorProbeResources(GALDevice& device, const GALPipelineState& pipeline, const GALBuffer& expected, const GALTexture& texture,
                                                                      const GALSampler& sampler)
{
    const UniformBufferBinding uniform { .binding = 0, .buffer = &expected, .size = sizeof(Color) };
    const SampledTextureBinding sampled { .binding = 1, .texture = &texture, .sampler = &sampler };
    return device.CreateResourceSet(pipeline, std::span { &uniform, 1 }, std::span { &sampled, 1 });
}

}
