#include <Runtime/GAL/Vulkan/VulkanDevice.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <Runtime/Core/Log.h>
#include <Runtime/Core/Math.h>
#include <Runtime/GAL/CleanupWait.h>
#include <Runtime/GAL/FrameBegin.h>
#include <Runtime/GAL/GALBuffer.h>
#include <Runtime/GAL/GALPipelineState.h>
#include <Runtime/GAL/GALResourceSet.h>
#include <Runtime/GAL/GALSampler.h>
#include <Runtime/GAL/GALTexture.h>
#include <Runtime/GAL/Vulkan/VulkanBuffer.h>
#include <Runtime/GAL/Vulkan/VulkanPipelineState.h>
#include <Runtime/GAL/Vulkan/VulkanResourceSet.h>
#include <Runtime/GAL/Vulkan/VulkanSampler.h>
#include <Runtime/GAL/Vulkan/VulkanSwapChain.h>
#include <Runtime/GAL/Vulkan/VulkanTexture.h>
#include <Runtime/GAL/Vulkan/VulkanUtils.h>
#include <Runtime/Platform/Window.h>

namespace SnowyArk
{

VulkanDevice::~VulkanDevice() noexcept
{
    Shutdown();
}

bool VulkanDevice::Initialize(const WindowNativeHandle& nativeHandle, const std::span<const char* const> instanceExtensions)
{
    CreateInstance(instanceExtensions);
    CreateSurface(nativeHandle);
    PickPhysicalDevice();
    CreateLogicalDevice();
    CreateCommandPool();
    CreateFrameResources();
    Log::Info("Vulkan device initialized.");
    return true;
}

std::unique_ptr<GALSwapChain> VulkanDevice::CreateSwapChain(const Window& window)
{
    auto swapChain = std::make_unique<VulkanSwapChain>(m_PhysicalDevice, m_Device, m_Surface, m_GraphicsQueueFamily, m_PresentQueueFamily, window.GetWidth(), window.GetHeight());
    EnsureRenderFinishedSemaphores(swapChain->GetImageCount());
    return swapChain;
}

std::unique_ptr<GALPipelineState> VulkanDevice::CreateGraphicsPipeline(const GraphicsPipelineDesc& desc)
{
    if ((desc.colorFormat != Format::R8G8B8A8Srgb && desc.colorFormat != Format::R8G8B8A8Unorm) || desc.shaderSpirv.empty() || desc.vertexEntryName == nullptr || desc.fragmentEntryName == nullptr ||
        desc.vertexEntryName[0] == '\0' || desc.fragmentEntryName[0] == '\0')
    {
        Log::Fatal("Graphics pipeline requires RGBA8 sRGB or UNorm color, shader code and non-empty entry names.");
    }
    const auto colorFeatures = m_PhysicalDevice.getFormatProperties(VulkanUtils::ToVkFormat(desc.colorFormat)).optimalTilingFeatures;
    if (!(colorFeatures & vk::FormatFeatureFlagBits::eColorAttachment) || (desc.alphaBlendEnabled && !(colorFeatures & vk::FormatFeatureFlagBits::eColorAttachmentBlend)))
    {
        Log::Fatal("Color format does not support the requested attachment or blending state.");
    }
    const auto limits = m_PhysicalDevice.getProperties().limits;
    const auto& depth = desc.depth;
    if ((depth.format != Format::Unknown && depth.format != Format::D32Sfloat && depth.format != Format::D16Unorm) || (depth.format == Format::Unknown && (depth.testEnabled || depth.writeEnabled)) ||
        (depth.writeEnabled && !depth.testEnabled))
    {
        Log::Fatal("Depth state requires a depth format for testing and enabled testing for writes.");
    }
    const auto depthFormat = depth.format == Format::Unknown ? vk::Format::eUndefined : VulkanUtils::ToVkFormat(depth.format);
    if (depth.format != Format::Unknown && !(m_PhysicalDevice.getFormatProperties(depthFormat).optimalTilingFeatures & vk::FormatFeatureFlagBits::eDepthStencilAttachment))
    {
        Log::Fatal("Depth attachment format is not supported.");
    }
    const vk::PipelineDepthStencilStateCreateInfo depthState {
        .depthTestEnable = depth.testEnabled,
        .depthWriteEnable = depth.writeEnabled,
        .depthCompareOp = VulkanUtils::ToVkCompareOp(depth.compareOp),
        .depthBoundsTestEnable = vk::False,
        .stencilTestEnable = vk::False,
    };
    if (desc.vertexBindings.size() > limits.maxVertexInputBindings || desc.vertexAttributes.size() > limits.maxVertexInputAttributes)
    {
        Log::Fatal("Vertex layout exceeds device binding or attribute limits.");
    }
    const vk::ShaderModuleCreateInfo shaderModuleInfo {
        .codeSize = desc.shaderSpirv.size_bytes(),
        .pCode = desc.shaderSpirv.data(),
    };
    vk::raii::ShaderModule shaderModule(m_Device, shaderModuleInfo);

    const vk::PipelineShaderStageCreateInfo stages[] {
        { .stage = vk::ShaderStageFlagBits::eVertex, .module = shaderModule, .pName = desc.vertexEntryName },
        { .stage = vk::ShaderStageFlagBits::eFragment, .module = shaderModule, .pName = desc.fragmentEntryName },
    };

    std::vector<vk::VertexInputBindingDescription> bindingDescriptions;
    bindingDescriptions.reserve(desc.vertexBindings.size());
    for (const VertexBinding& binding : desc.vertexBindings)
    {
        if (binding.binding >= limits.maxVertexInputBindings || binding.stride > limits.maxVertexInputBindingStride ||
            (binding.inputRate != VertexInputRate::PerVertex && binding.inputRate != VertexInputRate::PerInstance) ||
            std::ranges::any_of(bindingDescriptions, [&](const auto& previous) { return previous.binding == binding.binding; }))
        {
            Log::Fatal("Invalid or duplicate vertex binding description.");
        }
        const vk::VertexInputRate inputRate = binding.inputRate == VertexInputRate::PerInstance ? vk::VertexInputRate::eInstance : vk::VertexInputRate::eVertex;
        bindingDescriptions.push_back({ .binding = binding.binding, .stride = binding.stride, .inputRate = inputRate });
    }

    std::vector<vk::VertexInputAttributeDescription> attributeDescriptions;
    attributeDescriptions.reserve(desc.vertexAttributes.size());
    for (const VertexAttribute& attribute : desc.vertexAttributes)
    {
        if (attribute.location >= limits.maxVertexInputAttributes || attribute.offset > limits.maxVertexInputAttributeOffset ||
            std::ranges::none_of(desc.vertexBindings, [&](const auto& binding) { return binding.binding == attribute.binding; }) ||
            std::ranges::any_of(attributeDescriptions, [&](const auto& previous) { return previous.location == attribute.location; }))
        {
            Log::Fatal("Invalid vertex attribute location, offset, or binding.");
        }
        const auto format = VulkanUtils::ToVkFormat(attribute.format);
        if (!(m_PhysicalDevice.getFormatProperties(format).bufferFeatures & vk::FormatFeatureFlagBits::eVertexBuffer))
        {
            Log::Fatal("Vertex attribute format is not supported for vertex input.");
        }
        attributeDescriptions.push_back({
            .location = attribute.location,
            .binding = attribute.binding,
            .format = format,
            .offset = attribute.offset,
        });
    }

    const vk::PipelineVertexInputStateCreateInfo vertexInput {
        .vertexBindingDescriptionCount = static_cast<uint32_t>(bindingDescriptions.size()),
        .pVertexBindingDescriptions = bindingDescriptions.data(),
        .vertexAttributeDescriptionCount = static_cast<uint32_t>(attributeDescriptions.size()),
        .pVertexAttributeDescriptions = attributeDescriptions.data(),
    };
    constexpr vk::PipelineInputAssemblyStateCreateInfo inputAssembly { .topology = vk::PrimitiveTopology::eTriangleList };
    constexpr vk::PipelineViewportStateCreateInfo viewportState { .viewportCount = 1, .scissorCount = 1 };
    if (desc.frontFace != FrontFace::Clockwise && desc.frontFace != FrontFace::CounterClockwise)
    {
        Log::Fatal("Unsupported front-face winding.");
    }
    const vk::PipelineRasterizationStateCreateInfo rasterizer {
        .depthClampEnable = vk::False,
        .rasterizerDiscardEnable = vk::False,
        .polygonMode = vk::PolygonMode::eFill,
        .cullMode = VulkanUtils::ToVkCullMode(desc.cullMode),
        .frontFace = desc.frontFace == FrontFace::Clockwise ? vk::FrontFace::eClockwise : vk::FrontFace::eCounterClockwise,
        .depthBiasEnable = vk::False,
        .lineWidth = 1.0f,
    };
    constexpr vk::PipelineMultisampleStateCreateInfo multisampling { .rasterizationSamples = vk::SampleCountFlagBits::e1, .sampleShadingEnable = vk::False };
    const vk::PipelineColorBlendAttachmentState colorBlendAttachment {
        .blendEnable = desc.alphaBlendEnabled,
        .srcColorBlendFactor = vk::BlendFactor::eSrcAlpha,
        .dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
        .colorBlendOp = vk::BlendOp::eAdd,
        .srcAlphaBlendFactor = vk::BlendFactor::eOne,
        .dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha,
        .alphaBlendOp = vk::BlendOp::eAdd,
        .colorWriteMask = vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG | vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA,
    };
    const vk::PipelineColorBlendStateCreateInfo colorBlending {
        .logicOpEnable = vk::False,
        .attachmentCount = 1,
        .pAttachments = &colorBlendAttachment,
    };
    constexpr vk::DynamicState dynamicStates[] { vk::DynamicState::eViewport, vk::DynamicState::eScissor };
    const vk::PipelineDynamicStateCreateInfo dynamicState {
        .dynamicStateCount = 2,
        .pDynamicStates = dynamicStates,
    };
    std::vector<vk::DescriptorSetLayoutBinding> resourceBindings;
    uint32_t vertexUniforms = 0;
    uint32_t fragmentUniforms = 0;
    uint32_t fragmentTextures = 0;
    for (const auto& binding : desc.resourceBindings)
    {
        if (std::ranges::any_of(resourceBindings, [&](const auto& other) { return other.binding == binding.binding; }))
        {
            Log::Fatal("Duplicate resource binding.");
        }
        if (binding.type == ResourceType::SampledTexture)
        {
            if (binding.stages != ShaderStages::Fragment)
            {
                Log::Fatal("Sampled textures currently support only fragment shader reads.");
            }
            ++fragmentTextures;
            resourceBindings.push_back(
                { .binding = binding.binding, .descriptorType = vk::DescriptorType::eCombinedImageSampler, .descriptorCount = 1, .stageFlags = vk::ShaderStageFlagBits::eFragment });
            continue;
        }
        if (binding.type != ResourceType::UniformBuffer)
        {
            Log::Fatal("Unsupported resource type.");
        }
        vk::ShaderStageFlags visibility;
        switch (binding.stages)
        {
        case ShaderStages::Vertex:
            visibility = vk::ShaderStageFlagBits::eVertex;
            ++vertexUniforms;
            break;
        case ShaderStages::Fragment:
            visibility = vk::ShaderStageFlagBits::eFragment;
            ++fragmentUniforms;
            break;
        case ShaderStages::VertexAndFragment:
            visibility = vk::ShaderStageFlagBits::eVertex | vk::ShaderStageFlagBits::eFragment;
            ++vertexUniforms;
            ++fragmentUniforms;
            break;
        default:
            Log::Fatal("Unsupported uniform shader stages.");
        }
        resourceBindings.push_back({ .binding = binding.binding, .descriptorType = vk::DescriptorType::eUniformBuffer, .descriptorCount = 1, .stageFlags = visibility });
    }
    if (desc.resourceBindings.size() - fragmentTextures > limits.maxDescriptorSetUniformBuffers || vertexUniforms > limits.maxPerStageDescriptorUniformBuffers ||
        fragmentUniforms > limits.maxPerStageDescriptorUniformBuffers || fragmentTextures > limits.maxDescriptorSetSampledImages || fragmentTextures > limits.maxDescriptorSetSamplers ||
        fragmentTextures > limits.maxPerStageDescriptorSampledImages || fragmentTextures > limits.maxPerStageDescriptorSamplers || vertexUniforms > limits.maxPerStageResources ||
        static_cast<uint64_t>(fragmentUniforms) + fragmentTextures > limits.maxPerStageResources)
    {
        Log::Fatal("Resource layout exceeds device descriptor limits.");
    }
    vk::raii::DescriptorSetLayout resourceLayout = nullptr;
    if (!resourceBindings.empty())
    {
        resourceLayout =
            vk::raii::DescriptorSetLayout(m_Device, vk::DescriptorSetLayoutCreateInfo { .bindingCount = static_cast<uint32_t>(resourceBindings.size()), .pBindings = resourceBindings.data() });
    }
    const vk::PipelineLayoutCreateInfo pipelineLayoutInfo {
        .setLayoutCount = resourceBindings.empty() ? 0u : 1u,
        .pSetLayouts = resourceBindings.empty() ? nullptr : &*resourceLayout,
    };
    vk::raii::PipelineLayout pipelineLayout(m_Device, pipelineLayoutInfo);

    const vk::Format colorFormat = VulkanUtils::ToVkFormat(desc.colorFormat);
    vk::PipelineRenderingCreateInfo renderingInfo {
        .colorAttachmentCount = 1,
        .pColorAttachmentFormats = &colorFormat,
        .depthAttachmentFormat = depthFormat,
    };
    const vk::GraphicsPipelineCreateInfo pipelineInfo {
        .pNext = &renderingInfo,
        .stageCount = 2,
        .pStages = stages,
        .pVertexInputState = &vertexInput,
        .pInputAssemblyState = &inputAssembly,
        .pViewportState = &viewportState,
        .pRasterizationState = &rasterizer,
        .pMultisampleState = &multisampling,
        .pDepthStencilState = &depthState,
        .pColorBlendState = &colorBlending,
        .pDynamicState = &dynamicState,
        .layout = pipelineLayout,
        .renderPass = nullptr,
    };

    vk::raii::Pipeline pipeline(m_Device, nullptr, pipelineInfo);
    return std::make_unique<VulkanPipelineState>(std::move(resourceLayout), std::move(pipelineLayout), std::move(pipeline),
                                                 std::vector<ResourceBinding>(desc.resourceBindings.begin(), desc.resourceBindings.end()), desc.colorFormat, depth.format);
}

std::unique_ptr<GALBuffer> VulkanDevice::CreateBuffer(const BufferDesc& desc)
{
    if (desc.usage == BufferUsage::Uniform)
    {
        if (desc.size == 0 || desc.size > m_PhysicalDevice.getProperties().limits.maxUniformBufferRange || desc.initialData.size_bytes() > desc.size)
        {
            Log::Fatal("Uniform buffer requires a nonzero size within maxUniformBufferRange and initial data that fits.");
        }
        auto allocation = CreateAllocatedBuffer(desc.size, vk::BufferUsageFlagBits::eUniformBuffer, vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent);
        auto buffer = std::make_unique<VulkanBuffer>(std::move(allocation.memory), std::move(allocation.buffer), desc.size, desc.usage);
        buffer->Write(desc.initialData, 0);
        return buffer;
    }
    vk::BufferUsageFlags usage = vk::BufferUsageFlagBits::eTransferDst;
    vk::PipelineStageFlags2 dstStage = vk::PipelineStageFlagBits2::eVertexAttributeInput;
    vk::AccessFlags2 dstAccess = vk::AccessFlagBits2::eVertexAttributeRead;
    switch (desc.usage)
    {
    case BufferUsage::Vertex:
        usage |= vk::BufferUsageFlagBits::eVertexBuffer;
        dstStage = vk::PipelineStageFlagBits2::eVertexAttributeInput;
        dstAccess = vk::AccessFlagBits2::eVertexAttributeRead;
        break;
    case BufferUsage::Index:
        usage |= vk::BufferUsageFlagBits::eIndexBuffer;
        dstStage = vk::PipelineStageFlagBits2::eIndexInput;
        dstAccess = vk::AccessFlagBits2::eIndexRead;
        break;
    default:
        Log::Fatal("Unsupported buffer usage.");
    }

    if (desc.initialData.empty())
    {
        Log::Error("Buffer initial data is empty.");
        return nullptr;
    }

    const vk::DeviceSize size = desc.initialData.size();
    AllocatedBuffer staging = CreateAllocatedBuffer(size, vk::BufferUsageFlagBits::eTransferSrc, vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent);
    void* const mapped = staging.memory.mapMemory(0, size);
    std::memcpy(mapped, desc.initialData.data(), static_cast<std::size_t>(size));
    staging.memory.unmapMemory();

    AllocatedBuffer deviceBuffer = CreateAllocatedBuffer(size, usage, vk::MemoryPropertyFlagBits::eDeviceLocal);
    CopyBuffer(*staging.buffer, *deviceBuffer.buffer, size, dstStage, dstAccess);
    return std::make_unique<VulkanBuffer>(std::move(deviceBuffer.memory), std::move(deviceBuffer.buffer), size, desc.usage);
}

Format VulkanDevice::GetDepthFormat() const
{
    for (const auto format : { Format::D32Sfloat, Format::D16Unorm })
    {
        if (m_PhysicalDevice.getFormatProperties(VulkanUtils::ToVkFormat(format)).optimalTilingFeatures & vk::FormatFeatureFlagBits::eDepthStencilAttachment)
        {
            return format;
        }
    }
    Log::Fatal("No supported depth attachment format.");
}

std::unique_ptr<GALTexture> VulkanDevice::CreateTexture(const TextureDesc& desc)
{
    const auto extent = desc.extent;
    const auto maxDimension = m_PhysicalDevice.getProperties().limits.maxImageDimension2D;
    if (extent.width == 0 || extent.height == 0 || extent.width > maxDimension || extent.height > maxDimension)
    {
        Log::Fatal("Texture requires a nonzero 2D extent within device limits.");
    }
    const bool depth = desc.usage == TextureUsage::DepthAttachment;
    const bool color = desc.usage == TextureUsage::ColorAttachment || desc.usage == (TextureUsage::ColorAttachment | TextureUsage::Sampled);
    const bool sampled = desc.usage == TextureUsage::Sampled || desc.usage == (TextureUsage::ColorAttachment | TextureUsage::Sampled);
    const bool uploaded = !desc.initialData.empty();
    if ((!sampled && !color && !depth) ||
        (depth ? (desc.format != Format::D32Sfloat && desc.format != Format::D16Unorm) : (desc.format != Format::R8G8B8A8Srgb && desc.format != Format::R8G8B8A8Unorm)))
    {
        Log::Fatal("Texture format is incompatible with its usage.");
    }
    if ((uploaded && !sampled) || (!uploaded && !color && !depth))
    {
        Log::Fatal("Sampled-only textures require initial data; attachment-only textures require empty data.");
    }
    const uint64_t texelCount = static_cast<uint64_t>(extent.width) * extent.height;
    if (uploaded && (texelCount > (std::numeric_limits<std::size_t>::max)() / 4 || desc.initialData.size_bytes() != texelCount * 4))
    {
        Log::Fatal("Texture initial data must contain exactly width * height * 4 bytes.");
    }
    const auto format = VulkanUtils::ToVkFormat(desc.format);
    vk::FormatFeatureFlags features;
    vk::ImageUsageFlags usage;
    if (depth)
    {
        features |= vk::FormatFeatureFlagBits::eDepthStencilAttachment;
        usage |= vk::ImageUsageFlagBits::eDepthStencilAttachment;
    }
    if (color)
    {
        features |= vk::FormatFeatureFlagBits::eColorAttachment;
        usage |= vk::ImageUsageFlagBits::eColorAttachment;
    }
    if (sampled)
    {
        features |= vk::FormatFeatureFlagBits::eSampledImage | vk::FormatFeatureFlagBits::eSampledImageFilterLinear;
        usage |= vk::ImageUsageFlagBits::eSampled;
    }
    if (uploaded)
    {
        features |= vk::FormatFeatureFlagBits::eTransferDst;
        usage |= vk::ImageUsageFlagBits::eTransferDst;
    }
    if ((m_PhysicalDevice.getFormatProperties(format).optimalTilingFeatures & features) != features)
    {
        Log::Fatal("Texture format does not support the required optimal tiling features.");
    }
    const auto properties = m_PhysicalDevice.getImageFormatProperties(format, vk::ImageType::e2D, vk::ImageTiling::eOptimal, usage, {});
    if (extent.width > properties.maxExtent.width || extent.height > properties.maxExtent.height)
    {
        Log::Fatal("Texture extent exceeds the supported extent for this image format and usage.");
    }

    // Declare memory first so every failure path destroys the bound image before its allocation.
    vk::raii::DeviceMemory memory = nullptr;
    const vk::ImageCreateInfo imageInfo {
        .imageType = vk::ImageType::e2D,
        .format = format,
        .extent = { extent.width, extent.height, 1 },
        .mipLevels = 1,
        .arrayLayers = 1,
        .samples = vk::SampleCountFlagBits::e1,
        .tiling = vk::ImageTiling::eOptimal,
        .usage = usage,
        .sharingMode = vk::SharingMode::eExclusive,
        .initialLayout = vk::ImageLayout::eUndefined,
    };
    vk::raii::Image image(m_Device, imageInfo);
    const auto requirements = image.getMemoryRequirements();
    // shortcut: one allocation per texture; use suballocation when resource counts require it.
    memory = vk::raii::DeviceMemory(m_Device, vk::MemoryAllocateInfo {
                                                  .allocationSize = requirements.size,
                                                  .memoryTypeIndex = FindMemoryType(requirements.memoryTypeBits, vk::MemoryPropertyFlagBits::eDeviceLocal),
                                              });
    image.bindMemory(*memory, 0);
    const vk::ImageViewCreateInfo viewInfo {
        .image = *image,
        .viewType = vk::ImageViewType::e2D,
        .format = format,
        .subresourceRange = { .aspectMask = depth ? vk::ImageAspectFlagBits::eDepth : vk::ImageAspectFlagBits::eColor, .baseMipLevel = 0, .levelCount = 1, .baseArrayLayer = 0, .layerCount = 1 },
    };
    vk::raii::ImageView view(m_Device, viewInfo);

    if (uploaded)
    {
        const vk::DeviceSize size = desc.initialData.size_bytes();
        auto staging = CreateAllocatedBuffer(size, vk::BufferUsageFlagBits::eTransferSrc, vk::MemoryPropertyFlagBits::eHostVisible | vk::MemoryPropertyFlagBits::eHostCoherent);
        void* const mapped = staging.memory.mapMemory(0, size);
        std::memcpy(mapped, desc.initialData.data(), desc.initialData.size_bytes());
        staging.memory.unmapMemory();
        auto commandBuffer = BeginUpload();
        TransitionImageLayout(commandBuffer, *image, vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal);
        CopyBufferToImage(commandBuffer, *staging.buffer, *image, extent);
        TransitionImageLayout(commandBuffer, *image, vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eShaderReadOnlyOptimal);
        EndUpload(commandBuffer);
    }
    return std::make_unique<VulkanTexture>(std::move(memory), std::move(image), std::move(view), extent, desc.format, desc.usage, uploaded);
}

std::unique_ptr<GALSampler> VulkanDevice::CreateSampler(const SamplerDesc& desc)
{
    if ((desc.minFilter != Filter::Nearest && desc.minFilter != Filter::Linear) || (desc.magFilter != Filter::Nearest && desc.magFilter != Filter::Linear) ||
        (desc.addressU != SamplerAddressMode::Repeat && desc.addressU != SamplerAddressMode::ClampToEdge) ||
        (desc.addressV != SamplerAddressMode::Repeat && desc.addressV != SamplerAddressMode::ClampToEdge) || !Math::IsFinite(desc.maxAnisotropy) || desc.maxAnisotropy < 1.0f)
    {
        Log::Fatal("Invalid sampler filter, address mode or anisotropy.");
    }
    auto effective = desc;
    effective.maxAnisotropy = m_PhysicalDevice.getFeatures().samplerAnisotropy ? std::min(desc.maxAnisotropy, m_PhysicalDevice.getProperties().limits.maxSamplerAnisotropy) : 1.0f;
    const vk::SamplerCreateInfo samplerInfo {
        .magFilter = desc.magFilter == Filter::Linear ? vk::Filter::eLinear : vk::Filter::eNearest,
        .minFilter = desc.minFilter == Filter::Linear ? vk::Filter::eLinear : vk::Filter::eNearest,
        .mipmapMode = vk::SamplerMipmapMode::eNearest,
        .addressModeU = desc.addressU == SamplerAddressMode::Repeat ? vk::SamplerAddressMode::eRepeat : vk::SamplerAddressMode::eClampToEdge,
        .addressModeV = desc.addressV == SamplerAddressMode::Repeat ? vk::SamplerAddressMode::eRepeat : vk::SamplerAddressMode::eClampToEdge,
        .addressModeW = vk::SamplerAddressMode::eRepeat,
        .anisotropyEnable = effective.maxAnisotropy > 1.0f,
        .maxAnisotropy = effective.maxAnisotropy,
        .minLod = 0.0f,
        // Preserve min/mag selection while nearest mip selection stays on the only available level.
        .maxLod = 0.25f,
        .unnormalizedCoordinates = vk::False,
    };
    return std::make_unique<VulkanSampler>(vk::raii::Sampler(m_Device, samplerInfo), effective);
}

std::unique_ptr<GALResourceSet> VulkanDevice::CreateResourceSet(const GALPipelineState& pipeline, const std::span<const UniformBufferBinding> uniforms,
                                                                const std::span<const SampledTextureBinding> textures)
{
    const auto* vulkanPipeline = dynamic_cast<const VulkanPipelineState*>(&pipeline);
    if (vulkanPipeline == nullptr || vulkanPipeline->GetDevice() != *m_Device || vulkanPipeline->GetResourceBindings().empty() ||
        uniforms.size() + textures.size() != vulkanPipeline->GetResourceBindings().size())
    {
        Log::Fatal("Resource set requires a same-device pipeline and exactly its non-empty resource layout.");
    }
    const auto limits = m_PhysicalDevice.getProperties().limits;
    std::vector<vk::DescriptorBufferInfo> bufferInfos;
    bufferInfos.reserve(uniforms.size());
    for (std::size_t index = 0; index < uniforms.size(); ++index)
    {
        const auto& binding = uniforms[index];
        const auto* buffer = dynamic_cast<const VulkanBuffer*>(binding.buffer);
        if (buffer == nullptr || buffer->GetDevice() != *m_Device || buffer->GetUsage() != BufferUsage::Uniform || binding.size == 0 || binding.size > limits.maxUniformBufferRange ||
            binding.offset % limits.minUniformBufferOffsetAlignment != 0 || binding.offset > buffer->GetSize() || binding.size > buffer->GetSize() - binding.offset ||
            std::ranges::none_of(vulkanPipeline->GetResourceBindings(), [&](const auto& entry) { return entry.binding == binding.binding && entry.type == ResourceType::UniformBuffer; }) ||
            std::ranges::any_of(uniforms.first(index), [&](const auto& previous) { return previous.binding == binding.binding; }))
        {
            Log::Fatal("Invalid uniform binding: check layout, device, usage, alignment and byte range.");
        }
        bufferInfos.push_back({ .buffer = buffer->GetHandle(), .offset = binding.offset, .range = binding.size });
    }
    std::vector<vk::DescriptorImageInfo> imageInfos;
    imageInfos.reserve(textures.size());
    std::vector<const VulkanTexture*> sampledTextures;
    sampledTextures.reserve(textures.size());
    for (std::size_t index = 0; index < textures.size(); ++index)
    {
        const auto& binding = textures[index];
        const auto* texture = dynamic_cast<const VulkanTexture*>(binding.texture);
        const auto* sampler = dynamic_cast<const VulkanSampler*>(binding.sampler);
        if (texture == nullptr || sampler == nullptr || texture->GetDevice() != *m_Device || sampler->GetDevice() != *m_Device || !texture->HasUsage(TextureUsage::Sampled) ||
            std::ranges::none_of(vulkanPipeline->GetResourceBindings(), [&](const auto& entry) { return entry.binding == binding.binding && entry.type == ResourceType::SampledTexture; }) ||
            std::ranges::any_of(textures.first(index), [&](const auto& previous) { return previous.binding == binding.binding; }))
        {
            Log::Fatal("Invalid sampled texture binding: check layout, device, texture and sampler.");
        }
        sampledTextures.push_back(texture);
        imageInfos.push_back({ .sampler = sampler->GetHandle(), .imageView = texture->GetView(), .imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal });
    }
    vk::DescriptorPoolSize poolSizes[2] {};
    uint32_t poolSizeCount = 0;
    if (!uniforms.empty())
    {
        poolSizes[poolSizeCount++] = { .type = vk::DescriptorType::eUniformBuffer, .descriptorCount = static_cast<uint32_t>(uniforms.size()) };
    }
    if (!textures.empty())
    {
        poolSizes[poolSizeCount++] = { .type = vk::DescriptorType::eCombinedImageSampler, .descriptorCount = static_cast<uint32_t>(textures.size()) };
    }
    // shortcut: one pool per immutable resource set; share pools when material counts make pool creation significant.
    vk::raii::DescriptorPool pool(
        m_Device, vk::DescriptorPoolCreateInfo { .flags = vk::DescriptorPoolCreateFlagBits::eFreeDescriptorSet, .maxSets = 1, .poolSizeCount = poolSizeCount, .pPoolSizes = poolSizes });
    const auto layout = vulkanPipeline->GetResourceLayout();
    auto sets = m_Device.allocateDescriptorSets(vk::DescriptorSetAllocateInfo { .descriptorPool = *pool, .descriptorSetCount = 1, .pSetLayouts = &layout });
    std::vector<vk::WriteDescriptorSet> writes;
    writes.reserve(uniforms.size() + textures.size());
    for (std::size_t index = 0; index < uniforms.size(); ++index)
    {
        writes.push_back(
            { .dstSet = *sets.front(), .dstBinding = uniforms[index].binding, .descriptorCount = 1, .descriptorType = vk::DescriptorType::eUniformBuffer, .pBufferInfo = &bufferInfos[index] });
    }
    for (std::size_t index = 0; index < textures.size(); ++index)
    {
        writes.push_back(
            { .dstSet = *sets.front(), .dstBinding = textures[index].binding, .descriptorCount = 1, .descriptorType = vk::DescriptorType::eCombinedImageSampler, .pImageInfo = &imageInfos[index] });
    }
    m_Device.updateDescriptorSets(writes, {});
    return std::make_unique<VulkanResourceSet>(*vulkanPipeline, std::move(pool), std::move(sets.front()), std::move(sampledTextures));
}

uint32_t VulkanDevice::GetFrameCount() const
{
    return k_MaxFramesInFlight;
}

GALCommandBuffer* VulkanDevice::BeginFrame(GALSwapChain& swapChain)
{
    auto& vulkanSwapChain = static_cast<VulkanSwapChain&>(swapChain);
    if (!vulkanSwapChain.RecreateIfNeeded())
    {
        return nullptr;
    }

    EnsureRenderFinishedSemaphores(vulkanSwapChain.GetImageCount());

    const auto waitResult = m_Device.waitForFences(*m_InFlightFences[m_FrameIndex], vk::True, UINT64_MAX);
    if (waitResult != vk::Result::eSuccess)
    {
        Log::Fatal("Failed to wait for the in-flight fence.");
    }

    const SwapChainAcquireResult acquired = vulkanSwapChain.AcquireNextImage(*m_ImageAvailableSemaphores[m_FrameIndex]);
    const AcquiredFrameAction action = AcquiredFrameAction::Decide(acquired.status, acquired.imageIndex);
    if (action.requestRecreation)
    {
        vulkanSwapChain.RequestRecreation();
    }
    if (!action.recordAndPresent)
    {
        vulkanSwapChain.RecreateIfNeeded();
        return nullptr;
    }

    m_ImageIndex = action.imageIndex;
    m_Device.resetFences(*m_InFlightFences[m_FrameIndex]);

    const vk::CommandBuffer commandBuffer = m_VkCommandBuffers[m_FrameIndex];
    commandBuffer.reset();
    commandBuffer.begin(vk::CommandBufferBeginInfo {});
    m_CommandBuffers[m_FrameIndex]->BindTarget(vulkanSwapChain.GetImage(m_ImageIndex), vulkanSwapChain.GetImageView(m_ImageIndex), vulkanSwapChain.GetVkExtent(), vulkanSwapChain.GetColorFormat());
    return m_CommandBuffers[m_FrameIndex].get();
}

void VulkanDevice::EndFrame(GALSwapChain& swapChain)
{
    auto& vulkanSwapChain = static_cast<VulkanSwapChain&>(swapChain);
    const vk::CommandBuffer commandBuffer = m_CommandBuffers[m_FrameIndex]->GetHandle();
    commandBuffer.end();

    constexpr vk::PipelineStageFlags waitStage = vk::PipelineStageFlagBits::eColorAttachmentOutput;
    const vk::SubmitInfo submitInfo {
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &*m_ImageAvailableSemaphores[m_FrameIndex],
        .pWaitDstStageMask = &waitStage,
        .commandBufferCount = 1,
        .pCommandBuffers = &commandBuffer,
        .signalSemaphoreCount = 1,
        .pSignalSemaphores = &*m_RenderFinishedSemaphores[m_ImageIndex],
    };
    m_GraphicsQueue.submit(submitInfo, *m_InFlightFences[m_FrameIndex]);

    const vk::SwapchainKHR swapchainHandle = vulkanSwapChain.GetHandle();
    const vk::PresentInfoKHR presentInfo {
        .waitSemaphoreCount = 1,
        .pWaitSemaphores = &*m_RenderFinishedSemaphores[m_ImageIndex],
        .swapchainCount = 1,
        .pSwapchains = &swapchainHandle,
        .pImageIndices = &m_ImageIndex,
    };

    try
    {
        if (const vk::Result presentResult = m_PresentQueue.presentKHR(presentInfo); presentResult == vk::Result::eSuboptimalKHR)
        {
            vulkanSwapChain.RequestRecreation();
        }
    }
    catch (const vk::OutOfDateKHRError&)
    {
        vulkanSwapChain.RequestRecreation();
    }

    m_FrameIndex = (m_FrameIndex + 1) % k_MaxFramesInFlight;
}

void VulkanDevice::WaitIdle()
{
    if (m_Device != nullptr)
    {
        m_Device.waitIdle();
    }
}

void VulkanDevice::Shutdown() noexcept
{
    CleanupWait::TryWait([this] { WaitIdle(); });
    m_CommandBuffers.clear();
    m_InFlightFences.clear();
    m_RenderFinishedSemaphores.clear();
    m_ImageAvailableSemaphores.clear();
    m_VkCommandBuffers.clear();
    m_CommandPool = nullptr;
    m_UploadCommandPool = nullptr;
    m_PresentQueue = nullptr;
    m_GraphicsQueue = nullptr;
    m_Device = nullptr;
    m_PhysicalDevice = nullptr;
    m_Surface = nullptr;
    m_DebugMessenger = nullptr;
    m_Instance = nullptr;
}

std::unique_ptr<GALDevice> VulkanDevice::Create()
{
    return std::make_unique<VulkanDevice>();
}

void VulkanDevice::CreateInstance(const std::span<const char* const> instanceExtensions)
{
    if (m_Context.enumerateInstanceVersion() < VK_API_VERSION_1_4)
    {
        Log::Fatal("The Vulkan loader does not support Vulkan 1.4. Rebuild to deploy the project's Vulkan loader.");
    }

    std::vector<const char*> extensions(instanceExtensions.begin(), instanceExtensions.end());
    std::vector<const char*> layers;
    vk::DebugUtilsMessengerCreateInfoEXT debugCreateInfo = MakeDebugMessengerCreateInfo();

    if (k_EnableValidation)
    {
        const std::vector<vk::LayerProperties> layerProperties = m_Context.enumerateInstanceLayerProperties();
        if (!HasLayer(layerProperties, "VK_LAYER_KHRONOS_validation"))
        {
            Log::Fatal("VK_LAYER_KHRONOS_validation is not available. Rebuild the Develop target and check its VulkanLayers directory.");
        }
        layers.push_back("VK_LAYER_KHRONOS_validation");
        if (!HasExtension(m_Context.enumerateInstanceExtensionProperties(), VK_EXT_DEBUG_UTILS_EXTENSION_NAME))
        {
            Log::Fatal("VK_EXT_debug_utils is not available.");
        }
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
        if (!HasExtension(m_Context.enumerateInstanceExtensionProperties(std::string { "VK_LAYER_KHRONOS_validation" }), VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME))
        {
            Log::Fatal("VK_EXT_validation_features is not provided by VK_LAYER_KHRONOS_validation. Check the project's validation layer version and deployment.");
        }
        extensions.push_back(VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
    }

    constexpr vk::ApplicationInfo appInfo {
        .pApplicationName = "SnowyArk",
        .applicationVersion = VK_MAKE_VERSION(0, 1, 0),
        .pEngineName = "SnowyArk",
        .engineVersion = VK_MAKE_VERSION(0, 1, 0),
        .apiVersion = vk::ApiVersion14,
    };

    constexpr vk::ValidationFeatureEnableEXT enabledValidationFeatures[] { vk::ValidationFeatureEnableEXT::eSynchronizationValidation };
    vk::ValidationFeaturesEXT validationFeatures {
        .pNext = &debugCreateInfo,
        .enabledValidationFeatureCount = 1,
        .pEnabledValidationFeatures = enabledValidationFeatures,
    };
    const vk::InstanceCreateInfo createInfo {
        .pNext = k_EnableValidation ? &validationFeatures : nullptr,
        .pApplicationInfo = &appInfo,
        .enabledLayerCount = static_cast<uint32_t>(layers.size()),
        .ppEnabledLayerNames = layers.empty() ? nullptr : layers.data(),
        .enabledExtensionCount = static_cast<uint32_t>(extensions.size()),
        .ppEnabledExtensionNames = extensions.data(),
    };

    m_Instance = vk::raii::Instance(m_Context, createInfo);
    if (k_EnableValidation)
    {
        m_DebugMessenger = vk::raii::DebugUtilsMessengerEXT(m_Instance, debugCreateInfo);
    }
    Log::Info("Created Vulkan instance.");
}

void VulkanDevice::CreateSurface(const WindowNativeHandle& nativeHandle)
{
    const vk::Win32SurfaceCreateInfoKHR surfaceInfo {
        .hinstance = static_cast<HINSTANCE>(nativeHandle.hinstance),
        .hwnd = static_cast<HWND>(nativeHandle.hwnd),
    };
    m_Surface = vk::raii::SurfaceKHR(m_Instance, surfaceInfo);
}

void VulkanDevice::PickPhysicalDevice()
{
    const std::vector<vk::raii::PhysicalDevice> devices = m_Instance.enumeratePhysicalDevices();
    for (const vk::raii::PhysicalDevice& device : devices)
    {
        if (device.getProperties().apiVersion < VK_API_VERSION_1_4)
        {
            continue;
        }

        const auto featureChain = device.getFeatures2<vk::PhysicalDeviceFeatures2, vk::PhysicalDeviceVulkan13Features>();
        const auto& vulkan13Features = featureChain.get<vk::PhysicalDeviceVulkan13Features>();
        if (!vulkan13Features.dynamicRendering || !vulkan13Features.synchronization2)
        {
            continue;
        }

        const std::vector<vk::QueueFamilyProperties> queueFamilies = device.getQueueFamilyProperties();
        uint32_t graphicsFamily = UINT32_MAX;
        uint32_t presentFamily = UINT32_MAX;
        for (uint32_t index = 0; index < queueFamilies.size(); ++index)
        {
            if (queueFamilies[index].queueFlags & vk::QueueFlagBits::eGraphics)
            {
                graphicsFamily = index;
            }
            if (device.getSurfaceSupportKHR(index, *m_Surface))
            {
                presentFamily = index;
            }
            if (graphicsFamily != UINT32_MAX && presentFamily != UINT32_MAX)
            {
                break;
            }
        }
        if (graphicsFamily == UINT32_MAX || presentFamily == UINT32_MAX)
        {
            continue;
        }

        if (!HasExtension(device.enumerateDeviceExtensionProperties(), VK_KHR_SWAPCHAIN_EXTENSION_NAME))
        {
            continue;
        }
        if (device.getSurfacePresentModesKHR(*m_Surface).empty() || !VulkanUtils::HasRequiredSwapSurfaceFormat(device.getSurfaceFormatsKHR(*m_Surface)))
        {
            continue;
        }

        m_PhysicalDevice = device;
        m_GraphicsQueueFamily = graphicsFamily;
        m_PresentQueueFamily = presentFamily;
        const auto properties = device.getProperties();
        Log::Info("Selected GPU '{}' (Vulkan {}.{}.{}).", static_cast<const char*>(properties.deviceName), VK_VERSION_MAJOR(properties.apiVersion), VK_VERSION_MINOR(properties.apiVersion),
                  VK_VERSION_PATCH(properties.apiVersion));
        return;
    }

    Log::Fatal("No suitable Vulkan 1.4 GPU was found. A candidate must report dynamicRendering and synchronization2, and the surface must support R8G8B8A8Srgb with SrgbNonlinear.");
}

void VulkanDevice::CreateLogicalDevice()
{
    constexpr float queuePriority = 1.0f;
    std::vector<vk::DeviceQueueCreateInfo> queueCreateInfos;
    const std::set<uint32_t> uniqueFamilies = { m_GraphicsQueueFamily, m_PresentQueueFamily };
    for (const uint32_t family : uniqueFamilies)
    {
        queueCreateInfos.push_back(vk::DeviceQueueCreateInfo { .queueFamilyIndex = family, .queueCount = 1, .pQueuePriorities = &queuePriority });
    }

    vk::PhysicalDeviceVulkan13Features vulkan13Features { .synchronization2 = vk::True, .dynamicRendering = vk::True };
    const vk::PhysicalDeviceFeatures features { .samplerAnisotropy = m_PhysicalDevice.getFeatures().samplerAnisotropy };
    constexpr const char* swapchainExtension = VK_KHR_SWAPCHAIN_EXTENSION_NAME;
    const vk::DeviceCreateInfo deviceInfo {
        .pNext = &vulkan13Features,
        .queueCreateInfoCount = static_cast<uint32_t>(queueCreateInfos.size()),
        .pQueueCreateInfos = queueCreateInfos.data(),
        .enabledExtensionCount = 1,
        .ppEnabledExtensionNames = &swapchainExtension,
        .pEnabledFeatures = &features,
    };

    m_Device = vk::raii::Device(m_PhysicalDevice, deviceInfo);
    m_GraphicsQueue = vk::raii::Queue(m_Device, m_GraphicsQueueFamily, 0);
    m_PresentQueue = vk::raii::Queue(m_Device, m_PresentQueueFamily, 0);
}

void VulkanDevice::CreateCommandPool()
{
    const vk::CommandPoolCreateInfo poolInfo {
        .flags = vk::CommandPoolCreateFlagBits::eResetCommandBuffer,
        .queueFamilyIndex = m_GraphicsQueueFamily,
    };
    m_CommandPool = vk::raii::CommandPool(m_Device, poolInfo);

    const vk::CommandPoolCreateInfo uploadPoolInfo {
        .flags = vk::CommandPoolCreateFlagBits::eTransient,
        .queueFamilyIndex = m_GraphicsQueueFamily,
    };
    m_UploadCommandPool = vk::raii::CommandPool(m_Device, uploadPoolInfo);
}

VulkanDevice::AllocatedBuffer VulkanDevice::CreateAllocatedBuffer(const vk::DeviceSize size, const vk::BufferUsageFlags usage, const vk::MemoryPropertyFlags properties)
{
    const vk::BufferCreateInfo bufferInfo {
        .size = size,
        .usage = usage,
        .sharingMode = vk::SharingMode::eExclusive,
    };
    vk::raii::Buffer buffer(m_Device, bufferInfo);
    const vk::MemoryRequirements requirements = buffer.getMemoryRequirements();
    const vk::MemoryAllocateInfo allocateInfo {
        .allocationSize = requirements.size,
        .memoryTypeIndex = FindMemoryType(requirements.memoryTypeBits, properties),
    };
    // ponytail: one VkDeviceMemory per buffer. Ceiling is maxMemoryAllocationCount (can be 4096). Upgrade path is suballocation.
    vk::raii::DeviceMemory memory(m_Device, allocateInfo);
    buffer.bindMemory(*memory, 0);
    return { .memory = std::move(memory), .buffer = std::move(buffer) };
}

uint32_t VulkanDevice::FindMemoryType(const uint32_t typeFilter, const vk::MemoryPropertyFlags properties) const
{
    const vk::PhysicalDeviceMemoryProperties memoryProperties = m_PhysicalDevice.getMemoryProperties();
    for (uint32_t index = 0; index < memoryProperties.memoryTypeCount; ++index)
    {
        const bool supported = (typeFilter & (1u << index)) != 0;
        const bool matches = (memoryProperties.memoryTypes[index].propertyFlags & properties) == properties;
        if (supported && matches)
        {
            return index;
        }
    }
    Log::Fatal("Failed to find a suitable Vulkan memory type.");
}

void VulkanDevice::CopyBuffer(const vk::Buffer source, const vk::Buffer destination, const vk::DeviceSize size, const vk::PipelineStageFlags2 dstStage, const vk::AccessFlags2 dstAccess)
{
    auto commandBuffer = BeginUpload();
    const vk::BufferCopy region { .srcOffset = 0, .dstOffset = 0, .size = size };
    commandBuffer.copyBuffer(source, destination, region);

    const vk::BufferMemoryBarrier2 barrier {
        .srcStageMask = vk::PipelineStageFlagBits2::eCopy,
        .srcAccessMask = vk::AccessFlagBits2::eTransferWrite,
        .dstStageMask = dstStage,
        .dstAccessMask = dstAccess,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .buffer = destination,
        .offset = 0,
        .size = size,
    };
    const vk::DependencyInfo dependency { .bufferMemoryBarrierCount = 1, .pBufferMemoryBarriers = &barrier };
    commandBuffer.pipelineBarrier2(dependency);
    EndUpload(commandBuffer);
}

vk::raii::CommandBuffer VulkanDevice::BeginUpload()
{
    const vk::CommandBufferAllocateInfo allocateInfo {
        .commandPool = m_UploadCommandPool,
        .level = vk::CommandBufferLevel::ePrimary,
        .commandBufferCount = 1,
    };
    auto commandBuffers = m_Device.allocateCommandBuffers(allocateInfo);
    auto commandBuffer = std::move(commandBuffers.front());
    commandBuffer.begin(vk::CommandBufferBeginInfo { .flags = vk::CommandBufferUsageFlagBits::eOneTimeSubmit });
    return commandBuffer;
}

void VulkanDevice::EndUpload(const vk::raii::CommandBuffer& commandBuffer)
{
    commandBuffer.end();

    const vk::CommandBuffer commandHandle = *commandBuffer;
    const vk::SubmitInfo submitInfo { .commandBufferCount = 1, .pCommandBuffers = &commandHandle };
    vk::raii::Fence fence(m_Device, vk::FenceCreateInfo {});
    try
    {
        m_GraphicsQueue.submit(submitInfo, *fence);
        const vk::Result waitResult = m_Device.waitForFences(*fence, vk::True, UINT64_MAX);
        if (waitResult != vk::Result::eSuccess)
        {
            Log::Fatal("Failed to wait for a resource upload.");
        }
    }
    catch (...)
    {
        // Keep the fence, command buffer, staging buffer, and destination alive through the fault-path wait.
        CleanupWait::TryWait([this] { WaitIdle(); });
        throw;
    }
}

void VulkanDevice::TransitionImageLayout(const vk::raii::CommandBuffer& commandBuffer, const vk::Image image, const vk::ImageLayout oldLayout, const vk::ImageLayout newLayout)
{
    vk::ImageMemoryBarrier2 barrier {
        .oldLayout = oldLayout,
        .newLayout = newLayout,
        .srcQueueFamilyIndex = vk::QueueFamilyIgnored,
        .dstQueueFamilyIndex = vk::QueueFamilyIgnored,
        .image = image,
        .subresourceRange = { .aspectMask = vk::ImageAspectFlagBits::eColor, .baseMipLevel = 0, .levelCount = 1, .baseArrayLayer = 0, .layerCount = 1 },
    };
    if (oldLayout == vk::ImageLayout::eUndefined && newLayout == vk::ImageLayout::eTransferDstOptimal)
    {
        barrier.srcStageMask = vk::PipelineStageFlagBits2::eNone;
        barrier.srcAccessMask = vk::AccessFlagBits2::eNone;
        barrier.dstStageMask = vk::PipelineStageFlagBits2::eCopy;
        barrier.dstAccessMask = vk::AccessFlagBits2::eTransferWrite;
    }
    else if (oldLayout == vk::ImageLayout::eTransferDstOptimal && newLayout == vk::ImageLayout::eShaderReadOnlyOptimal)
    {
        barrier.srcStageMask = vk::PipelineStageFlagBits2::eCopy;
        barrier.srcAccessMask = vk::AccessFlagBits2::eTransferWrite;
        barrier.dstStageMask = vk::PipelineStageFlagBits2::eFragmentShader;
        barrier.dstAccessMask = vk::AccessFlagBits2::eShaderSampledRead;
    }
    else
    {
        Log::Fatal("Unsupported texture upload layout transition.");
    }
    commandBuffer.pipelineBarrier2(vk::DependencyInfo { .imageMemoryBarrierCount = 1, .pImageMemoryBarriers = &barrier });
}

void VulkanDevice::CopyBufferToImage(const vk::raii::CommandBuffer& commandBuffer, const vk::Buffer source, const vk::Image destination, const Extent2D extent)
{
    const vk::BufferImageCopy region {
        .bufferOffset = 0,
        .bufferRowLength = 0,
        .bufferImageHeight = 0,
        .imageSubresource = { .aspectMask = vk::ImageAspectFlagBits::eColor, .mipLevel = 0, .baseArrayLayer = 0, .layerCount = 1 },
        .imageOffset = { 0, 0, 0 },
        .imageExtent = { extent.width, extent.height, 1 },
    };
    commandBuffer.copyBufferToImage(source, destination, vk::ImageLayout::eTransferDstOptimal, region);
}

void VulkanDevice::CreateFrameResources()
{
    const vk::CommandBufferAllocateInfo allocInfo {
        .commandPool = m_CommandPool,
        .level = vk::CommandBufferLevel::ePrimary,
        .commandBufferCount = k_MaxFramesInFlight,
    };
    m_VkCommandBuffers = vk::raii::CommandBuffers(m_Device, allocInfo);

    m_CommandBuffers.clear();
    m_ImageAvailableSemaphores.clear();
    m_InFlightFences.clear();
    m_CommandBuffers.reserve(k_MaxFramesInFlight);
    for (uint32_t index = 0; index < k_MaxFramesInFlight; ++index)
    {
        m_CommandBuffers.push_back(std::make_unique<VulkanCommandBuffer>(m_VkCommandBuffers[index], *m_Device, m_PhysicalDevice.getProperties().limits.maxVertexInputBindings, index));
        m_ImageAvailableSemaphores.emplace_back(m_Device, vk::SemaphoreCreateInfo {});
        m_InFlightFences.emplace_back(m_Device, vk::FenceCreateInfo { .flags = vk::FenceCreateFlagBits::eSignaled });
    }
}

void VulkanDevice::EnsureRenderFinishedSemaphores(const uint32_t imageCount)
{
    if (m_RenderFinishedSemaphores.size() == imageCount)
    {
        return;
    }

    std::vector<vk::raii::Semaphore> semaphores;
    semaphores.reserve(imageCount);
    for (uint32_t index = 0; index < imageCount; ++index)
    {
        semaphores.emplace_back(m_Device, vk::SemaphoreCreateInfo {});
    }

    if (!m_RenderFinishedSemaphores.empty())
    {
        WaitIdle();
    }
    m_RenderFinishedSemaphores = std::move(semaphores);
}

VKAPI_ATTR vk::Bool32 VKAPI_CALL VulkanDevice::DebugCallback(const vk::DebugUtilsMessageSeverityFlagBitsEXT severity, const vk::DebugUtilsMessageTypeFlagsEXT,
                                                             const vk::DebugUtilsMessengerCallbackDataEXT* const callbackData, void* const)
{
    const char* const message = (callbackData != nullptr && callbackData->pMessage != nullptr) ? callbackData->pMessage : "";
    try
    {
        if (severity >= vk::DebugUtilsMessageSeverityFlagBitsEXT::eError)
        {
            Log::Error("Vulkan: {}", message);
        }
        else if (severity >= vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning)
        {
            Log::Warning("Vulkan: {}", message);
        }
        else
        {
            Log::Info("Vulkan: {}", message);
        }
    }
    catch (...)
    {
        std::fputs("Vulkan: ", stderr);
        std::fputs(message, stderr);
        std::fputc('\n', stderr);
    }
    return vk::False;
}

bool VulkanDevice::HasLayer(const std::vector<vk::LayerProperties>& layers, const char* const name)
{
    return std::ranges::any_of(layers, [name](const vk::LayerProperties& layer) { return std::strcmp(layer.layerName, name) == 0; });
}

bool VulkanDevice::HasExtension(const std::vector<vk::ExtensionProperties>& extensions, const char* const name)
{
    return std::ranges::any_of(extensions, [name](const vk::ExtensionProperties& extension) { return std::strcmp(extension.extensionName, name) == 0; });
}

vk::DebugUtilsMessengerCreateInfoEXT VulkanDevice::MakeDebugMessengerCreateInfo()
{
    return vk::DebugUtilsMessengerCreateInfoEXT {
        .messageSeverity = vk::DebugUtilsMessageSeverityFlagBitsEXT::eWarning | vk::DebugUtilsMessageSeverityFlagBitsEXT::eError,
        .messageType = vk::DebugUtilsMessageTypeFlagBitsEXT::eGeneral | vk::DebugUtilsMessageTypeFlagBitsEXT::eValidation | vk::DebugUtilsMessageTypeFlagBitsEXT::ePerformance,
        .pfnUserCallback = &DebugCallback,
    };
}

}
