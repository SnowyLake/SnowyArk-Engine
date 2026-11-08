#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <limits>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include <TestRunner.h>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/vec4.hpp>

#include <Runtime/Application/Application.h>
#include <Runtime/Core/Log.h>
#include <Runtime/Core/Math.h>
#include <Runtime/Core/Path.h>
#include <Runtime/Core/Time.h>
#include <Runtime/GAL/CleanupWait.h>
#include <Runtime/GAL/FrameBegin.h>
#include <Runtime/GAL/GALBuffer.h>
#include <Runtime/GAL/GALCommandBuffer.h>
#include <Runtime/GAL/GALDevice.h>
#include <Runtime/GAL/GALPipelineState.h>
#include <Runtime/GAL/GALResourceSet.h>
#include <Runtime/GAL/GALSampler.h>
#include <Runtime/GAL/GALSwapChain.h>
#include <Runtime/GAL/GALTexture.h>
#include <Runtime/Mesh/MeshData.h>
#include <Runtime/Platform/Window.h>
#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Rendering/RenderPipeline.h>
#include <Runtime/Rendering/RenderTransforms.h>
#include <Runtime/Shader/ShaderLibrary.h>
#include <Runtime/Texture/ImageData.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{
ShaderProbeDir::~ShaderProbeDir()
{
    if (directory.empty())
    {
        return;
    }
    std::error_code error;
    std::filesystem::remove_all(directory, error);
}

int TestRunner::s_Failures = 0;
int TestRunner::s_ProbeSerial = 0;

void TestRunner::Require(const bool condition, const char* const name)
{
    if (!condition)
    {
        SnowyArk::Log::Error("FAILED: {}", name);
        ++s_Failures;
    }
}

int TestRunner::FailureCount()
{
    return s_Failures;
}

bool TestRunner::WriteShaderFile(const std::filesystem::path& path, const std::size_t byteCount)
{
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file)
    {
        return false;
    }
    if (byteCount == 0)
    {
        return static_cast<bool>(file);
    }

    const std::string bytes(byteCount, '\0');
    file.write(bytes.data(), static_cast<std::streamsize>(byteCount));
    return static_cast<bool>(file);
}

bool TestRunner::CreateUniqueProbeDir(ShaderProbeDir& probe)
{
    const std::filesystem::path shadersRoot = Path::ExecutableDirectory() / "Shaders";
    std::error_code error;
    std::filesystem::create_directories(shadersRoot, error);
    if (error)
    {
        return false;
    }

    for (int attempt = 0; attempt < 64; ++attempt)
    {
        const std::string name = "probe-" + std::to_string(++s_ProbeSerial) + "-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
        std::filesystem::path dir = shadersRoot / name;
        if (std::filesystem::create_directory(dir, error) && !error)
        {
            probe.directory = std::move(dir);
            return true;
        }
    }
    return false;
}

/// Thrown to cover cleanup-wait handling of exceptions that are not std::exception.
struct NonStdThrow
{
};

struct CleanupOwner
{
    bool* released = nullptr;

    /// Continues local cleanup after a failed wait; does not release Application GPU objects.
    ~CleanupOwner()
    {
        SnowyArk::CleanupWait::TryWait([] { throw std::runtime_error("DeviceLost"); });
        if (released != nullptr)
        {
            *released = true;
        }
    }
};

GpuCleanupWait::~GpuCleanupWait()
{
    CleanupWait::TryWait([this] { device.WaitIdle(); });
}

void TestRunner::RunGpuChecks()
{
    Window window;
    if (!window.Create({ .width = 320, .height = 240, .title = "SnowyArk GPU regression" }))
    {
        Require(false, "GPU test window creation");
        return;
    }
    RunGpuResourceChecks(window);
    RunApplicationUIChecks(window);
}

void TestRunner::RunGpuResourceChecks(Window& window)
{
    auto device = GALDevice::Create(GraphicsBackend::Vulkan);
    if (!device->Initialize(window.GetNativeHandle(), window.GetInstanceExtensions()))
    {
        Require(false, "GPU test device initialization");
        return;
    }
    auto swapChain = device->CreateSwapChain(window);
    CheckValidationLayerModule();
    ShaderLibrary shaders;
    if (!shaders.Load("Passes/Triangle.spv") || !shaders.Load("Passes/TextureProbe.spv") || !shaders.Load("Passes/Composite.spv") || !shaders.Load("Passes/ColorProbe.spv"))
    {
        Require(false, "GPU test shader load");
        return;
    }
    RenderPipeline renderPipeline;
    auto sceneWorld = std::make_unique<World>();
    auto& scene = sceneWorld->GetScene();
    auto model = scene.CreateEntity("GPU model");

    model.AddComponent<MeshRenderer>();
    Time::Advance(0.0f);
    sceneWorld->Update();
    std::unique_ptr<GALBuffer> vertexBuffer;
    std::unique_ptr<GALBuffer> indexBuffer;
    std::unique_ptr<GALBuffer> shortIndexBuffer;
    std::unique_ptr<GALTexture> texture;
    std::unique_ptr<GALTexture> narrow;
    std::unique_ptr<GALTexture> single;
    std::unique_ptr<GALSampler> sampler;
    std::unique_ptr<GALSampler> nearest;
    std::unique_ptr<GALSampler> mixedFilter;
    std::unique_ptr<GALSampler> anisotropic;
    std::unique_ptr<GALPipelineState> pipeline;
    std::unique_ptr<GALPipelineState> otherPipeline;
    std::unique_ptr<GALPipelineState> texturePipeline;
    std::unique_ptr<GALResourceSet> textureResources;
    std::vector<std::unique_ptr<GALBuffer>> uniformBuffers;
    std::vector<std::unique_ptr<GALResourceSet>> resourceSets;
    GpuCleanupWait cleanup { *device };
    const bool initialized = renderPipeline.Initialize(*device, shaders, *swapChain);
    Require(initialized, "Textured OBJ model initializes");
    if (!initialized)
    {
        return;
    }
    Require(!renderPipeline.Initialize(*device, shaders, *swapChain), "Repeated initialization preserves live resources");
    for (const auto& frame : renderPipeline.m_Frames)
    {
        Require(!frame.color && !frame.depth && !frame.composition, "Frame targets are deferred until a drawable scene needs them");
    }

    const auto image = ImageData::Load(Path::ExecutableDirectory() / "Textures/Checker.png");
    const TextureDesc textureDesc { .extent = { image.width, image.height }, .initialData = image.pixels };
    texture = device->CreateTexture(textureDesc);
    Require(texture != nullptr && texture->GetExtent().width == image.width && texture->GetExtent().height == image.height && texture->GetFormat() == Format::R8G8B8A8Srgb,
            "Texture preserves its extent and format after synchronous upload");
    RequireThrows([&] { device->CreateTexture({ .extent = { 0, image.height }, .initialData = image.pixels }); }, "Zero texture width is rejected");
    RequireThrows([&] { device->CreateTexture({ .extent = { image.width, 0 }, .initialData = image.pixels }); }, "Zero texture height is rejected");
    RequireThrows([&] { device->CreateTexture({ .extent = { UINT32_MAX, UINT32_MAX }, .initialData = image.pixels }); }, "Oversized texture extent is rejected before size multiplication");
    RequireThrows([&] { device->CreateTexture({ .extent = textureDesc.extent, .format = Format::Unknown, .initialData = image.pixels }); }, "Unknown texture format is rejected");
    RequireThrows([&] { device->CreateTexture({ .extent = textureDesc.extent, .format = Format::R32G32Sfloat, .initialData = image.pixels }); }, "Unsupported texture format is rejected");
    RequireThrows([&] { device->CreateTexture({ .extent = textureDesc.extent }); }, "Empty texture data is rejected");
    RequireThrows([&] { device->CreateTexture({ .extent = textureDesc.extent, .initialData = std::span(image.pixels).first(image.pixels.size() - 1) }); }, "Short texture data is rejected");
    RequireThrows([&] { device->CreateTexture({ .extent = { 1, 1 }, .initialData = image.pixels }); }, "Excess texture data is rejected");
    // An odd-width, non-square upload exercises tightly packed rows without implicit row padding.
    narrow = device->CreateTexture({ .extent = { 3, 2 }, .initialData = std::span(image.pixels).first(24) });
    single = device->CreateTexture({ .extent = { 1, 1 }, .initialData = std::span(image.pixels).first(4) });
    Require(narrow != nullptr && single != nullptr, "Odd-width and single-pixel uploads complete");

    sampler = device->CreateSampler({});
    Require(sampler != nullptr && sampler->GetDesc().maxAnisotropy == 1.0f && sampler->GetDesc().minFilter == Filter::Linear && sampler->GetDesc().addressU == SamplerAddressMode::Repeat,
            "Default sampler uses linear repeat without anisotropy");
    nearest = device->CreateSampler({ .minFilter = Filter::Nearest, .magFilter = Filter::Nearest, .addressU = SamplerAddressMode::ClampToEdge, .addressV = SamplerAddressMode::ClampToEdge });
    Require(nearest != nullptr && nearest->GetDesc().magFilter == Filter::Nearest && nearest->GetDesc().addressV == SamplerAddressMode::ClampToEdge, "Nearest clamp sampler is supported");
    mixedFilter = device->CreateSampler({ .minFilter = Filter::Nearest, .magFilter = Filter::Linear, .addressV = SamplerAddressMode::ClampToEdge });
    Require(mixedFilter != nullptr && mixedFilter->GetDesc().minFilter == Filter::Nearest && mixedFilter->GetDesc().magFilter == Filter::Linear, "Min and mag filters are independent");
    anisotropic = device->CreateSampler({ .maxAnisotropy = (std::numeric_limits<float>::max)() });
    Require(anisotropic != nullptr && Math::IsFinite(anisotropic->GetDesc().maxAnisotropy) && anisotropic->GetDesc().maxAnisotropy >= 1.0f &&
                anisotropic->GetDesc().maxAnisotropy < (std::numeric_limits<float>::max)(),
            "Anisotropy is clamped to hardware support");
    RequireThrows([&] { device->CreateSampler({ .minFilter = static_cast<Filter>(-1) }); }, "Invalid min filter is rejected");
    RequireThrows([&] { device->CreateSampler({ .magFilter = static_cast<Filter>(-1) }); }, "Invalid mag filter is rejected");
    RequireThrows([&] { device->CreateSampler({ .addressU = static_cast<SamplerAddressMode>(-1) }); }, "Invalid U address mode is rejected");
    RequireThrows([&] { device->CreateSampler({ .addressV = static_cast<SamplerAddressMode>(-1) }); }, "Invalid V address mode is rejected");
    RequireThrows([&] { device->CreateSampler({ .maxAnisotropy = 0.5f }); }, "Anisotropy below one is rejected");
    RequireThrows([&] { device->CreateSampler({ .maxAnisotropy = std::numeric_limits<float>::infinity() }); }, "Infinite anisotropy is rejected");
    RequireThrows([&] { device->CreateSampler({ .maxAnisotropy = std::numeric_limits<float>::quiet_NaN() }); }, "NaN anisotropy is rejected");

    constexpr MeshVertex vertices[] {
        { .position = { -0.5f, -0.5f, 0 }, .uv = { 0, 2 } },
        { .position = { 0.5f, -0.5f, 0 }, .uv = { 2, 2 } },
        { .position = { 0, 0.5f, 0 }, .uv = { 1, 0 } },
    };
    constexpr uint32_t indices[] { 0, 1, 2 };
    constexpr uint16_t shortIndices[] { 0, 1, 2 };
    const auto vertexBytes = std::as_bytes(std::span { vertices });
    vertexBuffer = device->CreateBuffer({ .usage = BufferUsage::Vertex, .initialData = vertexBytes });
    indexBuffer = device->CreateBuffer({ .usage = BufferUsage::Index, .initialData = std::as_bytes(std::span { indices }) });
    shortIndexBuffer = device->CreateBuffer({ .usage = BufferUsage::Index, .initialData = std::as_bytes(std::span { shortIndices }) });
    Require(vertexBuffer->GetSize() == sizeof(vertices) && vertexBuffer->GetUsage() == BufferUsage::Vertex, "Buffer preserves size and usage");
    Require(device->CreateBuffer({}) == nullptr, "Empty upload is rejected");
    RequireThrows([&] { device->CreateBuffer({ .usage = static_cast<BufferUsage>(-1) }); }, "Invalid usage with empty data is rejected");
    RequireThrows([&] { device->CreateBuffer({ .usage = static_cast<BufferUsage>(-1), .initialData = vertexBytes }); }, "Invalid usage is rejected");
    RequireThrows([&] { vertexBuffer->Write(vertexBytes); }, "Static buffers reject host writes");
    RequireThrows([&] { device->CreateBuffer({ .usage = BufferUsage::Uniform }); }, "Zero uniform size is rejected");
    RequireThrows([&] { device->CreateBuffer({ .usage = BufferUsage::Uniform, .size = UINT64_MAX }); }, "Oversized uniform buffer is rejected");
    RequireThrows([&] { device->CreateBuffer({ .usage = BufferUsage::Uniform, .initialData = vertexBytes, .size = 1 }); }, "Oversized initial uniform data is rejected");

    VertexBinding bindings[] { { .binding = 0, .stride = 32 }, { .binding = 0, .stride = 32 } };
    VertexAttribute attributes[] {
        { .location = 0, .binding = 0, .format = Format::R32G32B32Sfloat },
        { .location = 1, .binding = 0, .format = Format::R32G32B32Sfloat, .offset = 12 },
        { .location = 2, .binding = 0, .format = Format::R32G32Sfloat, .offset = 24 },
    };
    GraphicsPipelineDesc desc { .shaderSpirv = shaders.GetSpirv("Passes/Triangle.spv"), .colorFormat = swapChain->GetColorFormat(), .vertexBindings = bindings, .vertexAttributes = attributes };
    RequireThrows([&] { device->CreateGraphicsPipeline(desc); }, "Duplicate vertex bindings are rejected");
    desc.vertexBindings = std::span { bindings }.first(1);
    attributes[1].location = 0;
    RequireThrows([&] { device->CreateGraphicsPipeline(desc); }, "Duplicate attribute locations are rejected");
    attributes[1].location = 1;
    attributes[1].binding = 1;
    RequireThrows([&] { device->CreateGraphicsPipeline(desc); }, "Missing attribute binding is rejected");
    attributes[1].binding = 0;
    bindings[0].stride = UINT32_MAX;
    RequireThrows([&] { device->CreateGraphicsPipeline(desc); }, "Unsupported stride is rejected");
    bindings[0].stride = 32;
    ResourceBinding resourceLayout[] { { .binding = 0 }, { .binding = 0 }, { .binding = 1, .type = ResourceType::SampledTexture, .stages = ShaderStages::Fragment } };
    desc.resourceBindings = resourceLayout;
    RequireThrows([&] { device->CreateGraphicsPipeline(desc); }, "Duplicate uniform bindings are rejected");
    resourceLayout[1] = resourceLayout[2];
    desc.resourceBindings = std::span { resourceLayout }.first(2);
    resourceLayout[0].stages = static_cast<ShaderStages>(-1);
    RequireThrows([&] { device->CreateGraphicsPipeline(desc); }, "Invalid shader stages are rejected");
    resourceLayout[0].stages = ShaderStages::Vertex;
    resourceLayout[1].binding = 0;
    RequireThrows([&] { device->CreateGraphicsPipeline(desc); }, "Bindings cannot share a number across resource types");
    resourceLayout[1].binding = 1;
    resourceLayout[1].type = static_cast<ResourceType>(-1);
    RequireThrows([&] { device->CreateGraphicsPipeline(desc); }, "Invalid resource type is rejected");
    resourceLayout[1].type = ResourceType::SampledTexture;
    resourceLayout[1].stages = ShaderStages::Vertex;
    RequireThrows([&] { device->CreateGraphicsPipeline(desc); }, "Vertex texture reads are rejected by the upload contract");
    resourceLayout[1].stages = ShaderStages::VertexAndFragment;
    RequireThrows([&] { device->CreateGraphicsPipeline(desc); }, "Combined stage texture reads are rejected by the upload contract");
    resourceLayout[1].stages = ShaderStages::Fragment;
    pipeline = device->CreateGraphicsPipeline(desc);
    resourceLayout[2] = { .binding = 7, .stages = ShaderStages::Fragment };
    desc.resourceBindings = resourceLayout;
    otherPipeline = device->CreateGraphicsPipeline(desc);
    SampledTextureBinding textureEntry { .binding = 1, .texture = texture.get(), .sampler = sampler.get() };
    const auto textureEntries = std::span { &textureEntry, 1 };
    desc.shaderSpirv = shaders.GetSpirv("Passes/TextureProbe.spv");
    ResourceBinding textureLayout[] {
        { .binding = 1, .type = ResourceType::SampledTexture, .stages = ShaderStages::Fragment },
        { .binding = 7, .type = ResourceType::SampledTexture, .stages = ShaderStages::Fragment },
    };
    desc.resourceBindings = textureLayout;
    texturePipeline = device->CreateGraphicsPipeline(desc);
    SampledTextureBinding texturePair[] { textureEntry, textureEntry };
    RequireThrows([&] { device->CreateResourceSet(*texturePipeline, {}, texturePair); }, "Duplicate textures cannot hide a missing binding");
    texturePair[0] = { .binding = 7, .texture = single.get(), .sampler = anisotropic.get() };
    texturePair[1].sampler = nearest.get();
    textureResources = device->CreateResourceSet(*texturePipeline, {}, texturePair);
    Require(textureResources != nullptr, "Texture-only sets support unordered bindings and reusable samplers");
    {
        auto foreignDevice = GALDevice::Create(GraphicsBackend::Vulkan);
        Require(foreignDevice->Initialize(window.GetNativeHandle(), window.GetInstanceExtensions()), "Second device initializes for resource ownership checks");
        auto foreignTexture = foreignDevice->CreateTexture(textureDesc);
        auto foreignSampler = foreignDevice->CreateSampler({});
        texturePair[0].texture = foreignTexture.get();
        RequireThrows([&] { device->CreateResourceSet(*texturePipeline, {}, texturePair); }, "Foreign texture is rejected");
        texturePair[0].texture = texture.get();
        texturePair[0].sampler = foreignSampler.get();
        RequireThrows([&] { device->CreateResourceSet(*texturePipeline, {}, texturePair); }, "Foreign sampler is rejected");
        auto foreignDepth = foreignDevice->CreateTexture({ .extent = swapChain->GetExtent(), .format = foreignDevice->GetDepthFormat(), .usage = TextureUsage::DepthAttachment });
        auto* commands = device->BeginFrame(*swapChain);
        Require(commands != nullptr, "Frame acquired for foreign depth rejection");
        if (commands != nullptr)
        {
            commands->TransitionToColorTarget();
            RequireThrows([&] { commands->TransitionTexture(*foreignDepth, TextureState::DepthAttachment); }, "Foreign texture transition is rejected");
            RequireThrows([&] { commands->BeginRendering({ .depth = { .texture = foreignDepth.get() } }); }, "Foreign depth attachment is rejected");
            renderPipeline.Render(*device, *commands, *swapChain, scene);
            device->EndFrame(*swapChain);
        }
    }
    Require(device->GetFrameCount() > 0, "Device exposes in-flight slots");
    for (uint32_t index = 0; index < device->GetFrameCount(); ++index)
    {
        uniformBuffers.push_back(device->CreateBuffer({ .usage = BufferUsage::Uniform, .size = sizeof(RenderTransforms) }));
        auto& buffer = *uniformBuffers.back();
        Require(buffer.GetSize() == sizeof(RenderTransforms) && buffer.GetUsage() == BufferUsage::Uniform, "Uniform metadata is preserved");
        RequireThrows([&] { buffer.Write(vertexBytes, buffer.GetSize()); }, "Uniform write cannot exceed allocation");
        RequireThrows([&] { buffer.Write({}, UINT64_MAX); }, "Overflowing uniform offset is rejected");
        buffer.Write({}, buffer.GetSize());
        UniformBufferBinding entry { .binding = 0, .buffer = &buffer, .size = sizeof(RenderTransforms) };
        const auto entries = std::span { &entry, 1 };
        RequireThrows([&] { device->CreateResourceSet(*pipeline, {}, textureEntries); }, "Missing uniform binding is rejected");
        RequireThrows([&] { device->CreateResourceSet(*pipeline, entries); }, "Missing sampled texture is rejected");
        entry.buffer = nullptr;
        RequireThrows([&] { device->CreateResourceSet(*pipeline, entries, textureEntries); }, "Null uniform buffer is rejected");
        entry.buffer = vertexBuffer.get();
        RequireThrows([&] { device->CreateResourceSet(*pipeline, entries, textureEntries); }, "Vertex usage in a uniform set is rejected");
        entry.buffer = &buffer;
        entry.binding = 1;
        RequireThrows([&] { device->CreateResourceSet(*pipeline, entries, textureEntries); }, "Unknown uniform binding is rejected");
        entry.binding = 0;
        entry.offset = 1;
        RequireThrows([&] { device->CreateResourceSet(*pipeline, entries, textureEntries); }, "Misaligned or out-of-range uniform offset is rejected");
        entry.offset = 0;
        entry.size = 0;
        RequireThrows([&] { device->CreateResourceSet(*pipeline, entries, textureEntries); }, "Zero descriptor range is rejected");
        entry.size = UINT64_MAX;
        RequireThrows([&] { device->CreateResourceSet(*pipeline, entries, textureEntries); }, "Overflowing descriptor range is rejected");
        entry.size = sizeof(RenderTransforms);
        textureEntry.texture = nullptr;
        RequireThrows([&] { device->CreateResourceSet(*pipeline, entries, textureEntries); }, "Null texture is rejected");
        textureEntry.texture = texture.get();
        textureEntry.sampler = nullptr;
        RequireThrows([&] { device->CreateResourceSet(*pipeline, entries, textureEntries); }, "Null sampler is rejected");
        textureEntry.sampler = sampler.get();
        textureEntry.binding = 0;
        RequireThrows([&] { device->CreateResourceSet(*pipeline, entries, textureEntries); }, "Texture cannot occupy a uniform binding");
        textureEntry.binding = 8;
        RequireThrows([&] { device->CreateResourceSet(*pipeline, entries, textureEntries); }, "Unknown texture binding is rejected");
        textureEntry.binding = 1;
        entry.binding = 1;
        RequireThrows([&] { device->CreateResourceSet(*pipeline, entries, textureEntries); }, "Uniform cannot occupy a texture binding");
        entry.binding = 0;
        textureEntry.sampler = index % 2 == 0 ? sampler.get() : mixedFilter.get();
        resourceSets.push_back(device->CreateResourceSet(*pipeline, entries, textureEntries));
        UniformBufferBinding multiple[] { entry, entry };
        RequireThrows([&] { device->CreateResourceSet(*otherPipeline, multiple, textureEntries); }, "Duplicate resources cannot hide a missing binding");
        multiple[0].binding = 7;
        const auto multipleSet = device->CreateResourceSet(*otherPipeline, multiple, textureEntries);
        Require(multipleSet != nullptr, "Resource entries can use arbitrary binding order and shader stages");
    }

    uint32_t rendered = 0;
    for (uint32_t attempt = 0; attempt < 32 && rendered < 8; ++attempt)
    {
        window.PumpEvents();
        auto* commandBuffer = device->BeginFrame(*swapChain);
        if (commandBuffer == nullptr)
        {
            continue;
        }
        RequireThrows([&] { commandBuffer->Draw(3, 1); }, "Pipeline state does not leak across recordings");
        const auto slot = commandBuffer->GetFrameIndex();
        Require(slot < device->GetFrameCount(), "Frame slot is within resource allocation");
        auto& transform = model.GetComponent<Transform>();
        transform.SetLocalRotation(glm::angleAxis(glm::radians(static_cast<float>(rendered) * 22.5f), glm::vec3(0.0f, 0.0f, 1.0f)));
        Time::Advance(0.0f);
        sceneWorld->Update();
        const auto transforms = RenderTransforms::Create(transform.GetLocalToWorld(), swapChain->GetExtent());
        uniformBuffers.at(slot)->Write(std::as_bytes(std::span { &transforms, 1 }));
        RequireThrows([&] { commandBuffer->SetResourceSet(*resourceSets.at(slot)); }, "Pipeline binding does not leak across recordings");
        commandBuffer->SetPipeline(*otherPipeline);
        RequireThrows([&] { commandBuffer->SetResourceSet(*resourceSets.at(slot)); }, "Sets from another pipeline are rejected");
        commandBuffer->SetPipeline(*pipeline);
        RequireThrows([&] { commandBuffer->Draw(3, 1); }, "Draw requires declared uniform resources");
        commandBuffer->SetResourceSet(*resourceSets.at(slot));
        commandBuffer->SetPipeline(*pipeline);
        RequireThrows([&] { commandBuffer->Draw(3, 1); }, "Pipeline rebinding clears uniform state");
        commandBuffer->SetResourceSet(*resourceSets.at(slot));
        RequireThrows([&] { commandBuffer->DrawIndexed(3, 1); }, "Index binding does not leak across recordings");
        RequireThrows([&] { commandBuffer->SetVertexBuffer(*indexBuffer); }, "Index buffer cannot bind as vertex input");
        RequireThrows([&] { commandBuffer->SetVertexBuffer(*uniformBuffers.at(slot)); }, "Uniform buffer cannot bind as vertex input");
        RequireThrows([&] { commandBuffer->SetVertexBuffer(*vertexBuffer, UINT32_MAX); }, "Unsupported vertex binding is rejected");
        RequireThrows([&] { commandBuffer->SetVertexBuffer(*vertexBuffer, 0, vertexBuffer->GetSize()); }, "End-of-buffer vertex offset is rejected");
        RequireThrows([&] { commandBuffer->SetIndexBuffer(*vertexBuffer, IndexType::UInt16); }, "Vertex buffer cannot bind as index input");
        RequireThrows([&] { commandBuffer->SetIndexBuffer(*indexBuffer, IndexType::UInt16, 1); }, "Misaligned UInt16 offset is rejected");
        RequireThrows([&] { commandBuffer->SetIndexBuffer(*indexBuffer, IndexType::UInt32, 2); }, "Misaligned UInt32 offset is rejected");
        RequireThrows([&] { commandBuffer->SetIndexBuffer(*indexBuffer, static_cast<IndexType>(-1)); }, "Invalid index type is rejected");
        commandBuffer->SetIndexBuffer(*indexBuffer, IndexType::UInt32, sizeof(uint32_t));
        RequireThrows([&] { commandBuffer->DrawIndexed(3, 1); }, "Index range honors binding offset");

        if ((rendered / device->GetFrameCount()) % 2 == 0)
        {
            renderPipeline.Render(*device, *commandBuffer, *swapChain, scene);
        }
        else
        {
            const auto extent = swapChain->GetExtent();
            commandBuffer->TransitionToColorTarget();
            commandBuffer->BeginRendering({ .color = { .clearValue = { .r = 0.08f, .g = 0.08f, .b = 0.10f, .a = 1 } } });
            if (rendered % device->GetFrameCount() == 0)
            {
                commandBuffer->SetPipeline(*texturePipeline);
                RequireThrows([&] { commandBuffer->Draw(3, 1); }, "Texture-only draw requires a resource set");
                commandBuffer->SetResourceSet(*textureResources);
                commandBuffer->SetPipeline(*texturePipeline);
                RequireThrows([&] { commandBuffer->Draw(3, 1); }, "Pipeline rebinding clears texture-only state");
                commandBuffer->SetResourceSet(*textureResources);
            }
            else
            {
                commandBuffer->SetPipeline(*pipeline);
                commandBuffer->SetResourceSet(*resourceSets.at(slot));
            }
            commandBuffer->SetViewport({ .width = static_cast<float>(extent.width), .height = static_cast<float>(extent.height) });
            commandBuffer->SetScissor({ .width = extent.width, .height = extent.height });
            commandBuffer->SetVertexBuffer(*vertexBuffer);
            if (rendered % device->GetFrameCount() == 0)
            {
                commandBuffer->SetIndexBuffer(*shortIndexBuffer, IndexType::UInt16);
            }
            else
            {
                commandBuffer->SetIndexBuffer(*indexBuffer, IndexType::UInt32);
            }
            RequireThrows([&] { commandBuffer->DrawIndexed(4, 1); }, "Index range is validated inside a rendering pass");
            commandBuffer->DrawIndexed(3, 1);
            commandBuffer->EndRendering();
            commandBuffer->TransitionToPresent();
        }
        device->EndFrame(*swapChain);
        ++rendered;
        if (rendered == 3)
        {
            swapChain->Resize(0, 0);
            Require(device->BeginFrame(*swapChain) == nullptr, "Zero extent skips acquisition and preserves frame resources");
            const auto before = swapChain->GetExtent();
            ResizeTestWindow(window, 520, 400);
            window.PumpEvents();
            Require(window.GetWidth() != before.width || window.GetHeight() != before.height, "Resize changes the framebuffer extent");
            swapChain->Resize(window.GetWidth(), window.GetHeight());
        }
    }
    Require(rendered == 8, "Model and triangle draws survive frame-slot reuse and swapchain recreation");
    device->WaitIdle();
    RunDepthChecks(*device, *swapChain, shaders, *texture, *sampler);
    RunOffscreenChecks(*device, *swapChain, shaders);
    RunDrawingStateChecks(*device, *swapChain, shaders);
    RunResourceReplacementChecks(*device, *swapChain, shaders);
    sceneWorld.reset();
    RunSceneRenderingChecks(*device, *swapChain, shaders, renderPipeline);
    RunUIChecks(window, *device, *swapChain, renderPipeline);
    RunUIColorChecks(window, *device, *swapChain, shaders);
    RunSceneImageChecks(window, *device, *swapChain, renderPipeline);
    textureResources.reset();
    renderPipeline.Shutdown();
    Require(renderPipeline.Initialize(*device, shaders, *swapChain), "Render pipeline reinitializes after shutdown");
}

void TestRunner::RunTransformChecks()
{
    const auto rotation = [](const float degrees) { return glm::rotate(glm::mat4(1.0f), glm::radians(degrees), glm::vec3(0.0f, 0.0f, 1.0f)); };
    const auto start = RenderTransforms::Create(glm::mat4(1.0f), { 800, 400 });
    const auto rotated = RenderTransforms::Create(rotation(90.0f), { 800, 400 });
    const auto square = RenderTransforms::Create(glm::mat4(1.0f), { 400, 400 });
    const auto close = [](const float a, const float b) { return std::abs(a - b) < 0.00001f; };
    Require(close(start.model[0][0], 1) && close(start.model[1][1], 1), "Model starts at identity");
    const auto rotatedX = rotated.model * glm::vec4(1, 0, 0, 1);
    Require(close(rotatedX.x, 0) && close(rotatedX.y, 1) && close(rotatedX.z, 0) && close(rotatedX.w, 1), "90 degrees rotates X into Y");
    const auto halfTurnX = RenderTransforms::Create(rotation(180.0f), { 800, 400 }).model * glm::vec4(1, 0, 0, 1);
    const auto fullTurnX = RenderTransforms::Create(rotation(360.0f), { 800, 400 }).model * glm::vec4(1, 0, 0, 1);
    Require(close(halfTurnX.x, -1) && close(halfTurnX.y, 0), "180 degrees reverses X");
    Require(close(fullTurnX.x, 1) && close(fullTurnX.y, 0), "360 degrees returns to identity");
    Require(close(start.projection[0][0] * 2, square.projection[0][0]) && close(start.projection[1][1], square.projection[1][1]), "Resize changes horizontal perspective only");
    const auto camera = start.view * glm::vec4(2, 2, 2, 1);
    Require(close(camera.x, 0) && close(camera.y, 0) && close(camera.z, 0) && close(camera.w, 1), "View maps camera to origin");
    const auto depth = [&](const float z)
    {
        const auto clip = start.projection * glm::vec4(0, 0, z, 1);
        return clip.z / clip.w;
    };
    Require(close(depth(-0.1f), 0) && close(depth(-10), 1), "Perspective maps near/far to zero/one");
    // Golden values from the original pass, expressed as GLM columns without recomputing the transforms.
    constexpr RenderTransforms expected {
        .model = { 0.70710678f, 0.70710678f, 0, 0, -0.70710678f, 0.70710678f, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 },
        .view = { -0.70710678f, -0.40824829f, 0.57735027f, 0, 0.70710678f, -0.40824829f, 0.57735027f, 0, 0, 0.81649658f, 0.57735027f, 0, 0, 0, -3.46410162f, 1 },
        .projection = { 1.20710678f, 0, 0, 0, 0, 2.41421356f, 0, 0, 0, 0, -1.01010101f, -1, 0, 0, -0.10101010f, 0 },
    };
    for (const float angle : { 45.0f, 405.0f, -315.0f })
    {
        const auto actual = RenderTransforms::Create(rotation(angle), { 800, 400 });
        for (int column = 0; column < 4; ++column)
        {
            for (int row = 0; row < 4; ++row)
            {
                Require(close(actual.model[column][row], expected.model[column][row]), "Model preserves all elements across full turns and negative angles");
                Require(close(actual.view[column][row], expected.view[column][row]), "View preserves all camera elements");
                Require(close(actual.projection[column][row], expected.projection[column][row]), "Projection preserves all elements without a Y flip");
            }
        }
    }
    RequireThrows([] { RenderTransforms::Create(glm::mat4(1.0f), { 0, 400 }); }, "Zero extent rejected before projection division");
    RequireThrows([] { RenderTransforms::Create(glm::mat4(1.0f), { 400, 0 }); }, "Zero height rejected before projection division");
    auto invalid = glm::mat4(1.0f);
    auto reused = start;
    reused.SetModel(rotated.model);
    Require(reused.model == rotated.model && reused.view == start.view && reused.projection == start.projection, "Per-object model updates retain the frame's camera matrices");
    invalid[3][0] = std::numeric_limits<float>::infinity();
    RequireThrows([&] { RenderTransforms::Create(invalid, { 400, 400 }); }, "Infinite model position rejected");
    RequireThrows([&] { reused.SetModel(invalid); }, "Reused frame transforms reject infinite model input");
    invalid[3][0] = std::numeric_limits<float>::quiet_NaN();
    RequireThrows([&] { RenderTransforms::Create(invalid, { 400, 400 }); }, "NaN model matrix rejected");
    RequireThrows([&] { reused.SetModel(invalid); }, "Reused frame transforms reject NaN model input");
    Require(reused.model == rotated.model && reused.view == start.view && reused.projection == start.projection, "Rejected model input preserves all existing transforms");
}

void TestRunner::RunImageChecks()
{
    const auto image = ImageData::Load(Path::ExecutableDirectory() / "Textures/Checker.png");
    Require(image.width == 4 && image.height == 4 && image.pixels.size() == 64, "RGB PNG decodes to tightly packed RGBA8");
    if (image.pixels.size() == 64)
    {
        constexpr uint8_t colors[][4] { { 255, 0, 0, 255 }, { 0, 255, 0, 255 }, { 0, 0, 255, 255 }, { 255, 255, 255, 255 } };
        for (std::size_t pixel = 0; pixel < 16; ++pixel)
        {
            const auto& color = colors[((pixel / 4) % 2) * 2 + pixel % 2];
            for (std::size_t channel = 0; channel < 4; ++channel)
            {
                Require(std::to_integer<uint8_t>(image.pixels[pixel * 4 + channel]) == color[channel], "PNG channel order, opaque alpha, and top-first rows match the fixture");
            }
        }
    }
    ShaderProbeDir probe;
    Require(CreateUniqueProbeDir(probe), "Exclusive image probe directory can be created");
    if (probe.directory.empty())
    {
        return;
    }
    RequireThrows([&] { ImageData::Load(probe.directory / "missing.png"); }, "Missing image throws");
    Require(WriteShaderFile(probe.directory / "empty.png", 0), "Empty image probe can be written");
    RequireThrows([&] { ImageData::Load(probe.directory / "empty.png"); }, "Empty image throws");
    Require(WriteShaderFile(probe.directory / "corrupt.png", 32), "Corrupt image probe can be written");
    RequireThrows([&] { ImageData::Load(probe.directory / "corrupt.png"); }, "Undecodable image throws");
    constexpr uint8_t tga[] {
        0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 1, 0, 32, 0x28, 3, 2, 1, 4, 30, 20, 10, 40,
    };
    const auto alphaPath = probe.directory / L"\u56FE\u50CF.tga";
    {
        std::ofstream file(alphaPath, std::ios::binary);
        file.write(reinterpret_cast<const char*>(tga), sizeof(tga));
        Require(static_cast<bool>(file), "RGBA image with a native Unicode path can be written");
    }
    const auto alphaImage = ImageData::Load(alphaPath);
    const std::vector<std::byte> expected { std::byte { 1 }, std::byte { 2 }, std::byte { 3 }, std::byte { 4 }, std::byte { 10 }, std::byte { 20 }, std::byte { 30 }, std::byte { 40 } };
    Require(alphaImage.width == 2 && alphaImage.height == 1 && alphaImage.pixels == expected, "Native path loading preserves RGBA pixels and source alpha");
}
}

/// Runs the SnowyArk test executable.
int main(const int argc, char* argv[])
{
    using namespace SnowyArk;

    if (argc == 2 && std::string_view(argv[1]) == "--log")
    {
        TestRunner::RunLogChecks();
        return TestRunner::FailureCount() == 0 ? 0 : 1;
    }

    TestRunner::RunLogHistoryChecks();
    TestRunner::RunTransformChecks();
    TestRunner::RunImageChecks();
    TestRunner::RunMeshChecks();
    TestRunner::RunSceneChecks();
    TestRunner::RunHierarchyChecks();
    TestRunner::RunMathChecks();
    TestRunner::RunSceneRenderChecks();
    TestRunner::RunSceneEditorChecks();
    TestRunner::RunEditorCameraChecks();
    TestRunner::RunSceneViewportChecks();

    {
        Application application;
        bool called = false;
        Time::Advance(0.0f);
        application.Tick([&](GALCommandBuffer&) { called = true; });
        TestRunner::Require(!called, "Uninitialized runtime skips frame hooks");
        TestRunner::RequireThrows([&] { application.GetDevice(); }, "Device borrow requires initialized runtime");
        TestRunner::RequireThrows([&] { application.GetSwapChain(); }, "Swapchain borrow requires initialized runtime");
        TestRunner::RequireThrows([&] { application.GetWorld(); }, "Scene borrow requires initialized runtime");
    }

    if (argc == 2 && std::string_view(argv[1]) == "--gpu")
    {
        try
        {
            TestRunner::RunGpuChecks();
        }
        catch (const std::exception& exception)
        {
            Log::Error(exception.what());
            TestRunner::Require(false, "GPU regression completed without unexpected exceptions");
        }
        return TestRunner::FailureCount() == 0 ? 0 : 1;
    }

    const AcquiredFrameAction success = AcquiredFrameAction::Decide(SwapChainAcquireStatus::Success, 2);
    TestRunner::Require(success.recordAndPresent && !success.requestRecreation && success.imageIndex == 2, "Success acquire records the image");

    const AcquiredFrameAction suboptimal = AcquiredFrameAction::Decide(SwapChainAcquireStatus::Suboptimal, 1);
    TestRunner::Require(suboptimal.recordAndPresent && suboptimal.requestRecreation && suboptimal.imageIndex == 1, "Suboptimal acquire completes the frame and defers recreation");

    const AcquiredFrameAction firstOutOfDate = AcquiredFrameAction::Decide(SwapChainAcquireStatus::OutOfDate, 3);
    const AcquiredFrameAction secondOutOfDate = AcquiredFrameAction::Decide(SwapChainAcquireStatus::OutOfDate, 3);
    TestRunner::Require(!firstOutOfDate.recordAndPresent && firstOutOfDate.requestRecreation && firstOutOfDate.imageIndex == 0, "OutOfDate skips recording without using a placeholder image index");
    TestRunner::Require(!secondOutOfDate.recordAndPresent && secondOutOfDate.requestRecreation && secondOutOfDate.imageIndex == 0,
                        "Consecutive OutOfDate results keep skipping instead of retrying acquire");

    bool waitRan = false;
    TestRunner::Require(CleanupWait::TryWait([&] { waitRan = true; }), "Successful cleanup wait returns true");
    TestRunner::Require(waitRan, "Successful cleanup wait invokes the wait");

    bool stdWaitPropagated = false;
    bool continuedAfterStdWait = false;
    try
    {
        TestRunner::Require(!CleanupWait::TryWait([] { throw std::runtime_error("DeviceLost"); }), "std::exception cleanup wait returns false");
        continuedAfterStdWait = true;
    }
    catch (...)
    {
        stdWaitPropagated = true;
    }
    TestRunner::Require(!stdWaitPropagated && continuedAfterStdWait, "Caller continues after a std::exception cleanup wait");

    bool nonStdWaitPropagated = false;
    bool continuedAfterNonStdWait = false;
    try
    {
        TestRunner::Require(!CleanupWait::TryWait([] { throw NonStdThrow {}; }), "Non-std cleanup wait returns false");
        continuedAfterNonStdWait = true;
    }
    catch (...)
    {
        nonStdWaitPropagated = true;
    }
    TestRunner::Require(!nonStdWaitPropagated && continuedAfterNonStdWait, "Caller continues after a non-std cleanup wait");

    bool destructorReleased = false;
    bool destructorPropagated = false;
    try
    {
        CleanupOwner owner;
        owner.released = &destructorReleased;
    }
    catch (...)
    {
        destructorPropagated = true;
    }
    TestRunner::Require(destructorReleased && !destructorPropagated, "Destructor continues after a failed cleanup wait");

    Window zeroWidth;
    WindowDesc zeroWidthDesc;
    zeroWidthDesc.width = 0;
    zeroWidthDesc.height = 720;
    TestRunner::Require(!zeroWidth.Create(zeroWidthDesc), "Zero width is rejected without glfwInit");

    Window zeroHeight;
    WindowDesc zeroHeightDesc;
    zeroHeightDesc.width = 1280;
    zeroHeightDesc.height = 0;
    TestRunner::Require(!zeroHeight.Create(zeroHeightDesc), "Zero height is rejected without glfwInit");

    Window tooWide;
    WindowDesc tooWideDesc;
    tooWideDesc.width = static_cast<uint32_t>((std::numeric_limits<int>::max)()) + 1u;
    tooWideDesc.height = 720;
    TestRunner::Require(!tooWide.Create(tooWideDesc), "Width greater than INT_MAX is rejected without glfwInit");

    ShaderProbeDir probe;
    TestRunner::Require(TestRunner::CreateUniqueProbeDir(probe), "Exclusive shader probe directory can be created");
    if (!probe.directory.empty())
    {
        const std::string prefix = probe.directory.filename().string();
        ShaderLibrary shaders;
        TestRunner::Require(!shaders.Load((prefix + "/missing.spv").c_str()), "Missing SPIR-V returns false");
        TestRunner::Require(TestRunner::WriteShaderFile(probe.directory / "empty.spv", 0), "Empty shader probe can be written");
        TestRunner::Require(!shaders.Load((prefix + "/empty.spv").c_str()), "Empty SPIR-V returns false");
        TestRunner::Require(TestRunner::WriteShaderFile(probe.directory / "odd.spv", 3), "Odd-sized shader probe can be written");
        TestRunner::Require(!shaders.Load((prefix + "/odd.spv").c_str()), "Odd-sized SPIR-V returns false");

        const std::string wordRel = prefix + "/word.spv";
        TestRunner::Require(TestRunner::WriteShaderFile(probe.directory / "word.spv", 4), "4-byte shader probe can be written");
        TestRunner::Require(shaders.Load(wordRel.c_str()), "4-byte SPIR-V size is accepted");
        const std::vector<uint32_t>& spirv = shaders.GetSpirv(wordRel.c_str());
        TestRunner::Require(spirv.size() == 1, "4-byte SPIR-V has one word");
        TestRunner::Require(TestRunner::WriteShaderFile(probe.directory / "word.spv", 8), "8-byte shader probe can be written");
        TestRunner::Require(shaders.Load(wordRel.c_str()), "Same-key reload is accepted");
        TestRunner::Require(spirv.size() == 2, "Same-key Load replaces vector contents");
    }

    if (TestRunner::FailureCount() > 0)
    {
        Log::Error("{} test(s) failed.", TestRunner::FailureCount());
        return 1;
    }

    Log::Info("SnowyArk frame, cleanup, window, device-feature, and shader load regression checks passed.");
    return 0;
}
