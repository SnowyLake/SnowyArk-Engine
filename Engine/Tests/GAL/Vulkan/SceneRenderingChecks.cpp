#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

#include <TestRunner.h>
#include <glm/gtc/quaternion.hpp>

#include <Runtime/Core/Log.h>
#include <Runtime/Core/Time.h>
#include <Runtime/GAL/GALDevice.h>
#include <Runtime/GAL/GALSwapChain.h>
#include <Runtime/GAL/Vulkan/VulkanCommandBuffer.h>
#include <Runtime/GAL/Vulkan/VulkanTexture.h>
#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Rendering/RenderPipeline.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{

void TestRunner::RunSceneRenderingChecks(GALDevice& device, GALSwapChain& swapChain, ShaderLibrary& shaders, RenderPipeline& renderPipeline)
{
    auto probe = CreateColorProbePipeline(device, shaders, swapChain.GetColorFormat());
    auto sampler = device.CreateSampler({ .minFilter = Filter::Nearest, .magFilter = Filter::Nearest });
    auto expected = device.CreateBuffer({ .usage = BufferUsage::Uniform, .size = sizeof(Color) });
    constexpr Color differentFromBackground { .r = 0.08f, .g = 0.08f, .b = 0.10f, .a = -1.0f };
    expected->Write(std::as_bytes(std::span { &differentFromBackground, 1 }));
    std::vector<std::unique_ptr<GALResourceSet>> probeSets(device.GetFrameCount());
    constexpr std::array<uint32_t, 7> activeMasks { 0, 1, 5, 4, 7, 0, 1 };
    constexpr std::array<uint32_t, 7> visibleMasks { 0, 1, 5, 4, 7, 0, 4 };
    const uint32_t framesPerEpoch = device.GetFrameCount() * 2;
    const uint32_t queryCount = framesPerEpoch * static_cast<uint32_t>(activeMasks.size()) * 3;
    const auto nativeDevice = dynamic_cast<const VulkanTexture&>(*renderPipeline.m_Texture).GetDevice();
    auto queries = nativeDevice.createQueryPoolUnique({ .queryType = vk::QueryType::eOcclusion, .queryCount = queryCount });
    GpuCleanupWait cleanup { device };

    World sceneWorld;
    auto& scene = sceneWorld.GetScene();
    std::array<Entity, 3> models;
    constexpr glm::vec3 screenRight { -0.70710678f, 0.70710678f, 0.0f };
    for (size_t index = 0; index < models.size(); ++index)
    {
        auto entity = scene.CreateEntity("Rendered model");
        auto& transform = entity.AddComponent<Transform>();
        transform.position = screenRight * (static_cast<float>(index) - 1.0f) * 1.1f;
        transform.scale = glm::vec3(0.3f);
        entity.AddComponent<MeshRenderer>();
        models[index] = entity;
    }
    scene.CreateEntity("Not renderable").AddComponent<Transform>();
    scene.CreateEntity("No transform").AddComponent<MeshRenderer>();

    for (uint32_t epoch = 0; epoch < activeMasks.size(); ++epoch)
    {
        for (size_t index = 0; index < models.size(); ++index)
        {
            models[index].SetActive((activeMasks[epoch] & (1u << index)) != 0);
        }
        if (epoch == 6)
        {
            models[0].GetComponent<Transform>().position = screenRight * 1.1f;
        }
        std::vector<uint32_t> visits(device.GetFrameCount());
        uint32_t rendered = 0;
        for (uint32_t attempt = 0; attempt < framesPerEpoch * 8 && rendered < framesPerEpoch; ++attempt)
        {
            for (size_t index = 0; index < models.size(); ++index)
            {
                auto& transform = models[index].GetComponent<Transform>();
                transform.rotation = glm::angleAxis(glm::radians(static_cast<float>(epoch * 30 + rendered * 15 + index * 10)), glm::vec3(0.0f, 0.0f, 1.0f));
                transform.dirty = true;
            }
            Time::Advance(1.0f / 60.0f);
            sceneWorld.Update();
            auto* commands = device.BeginFrame(swapChain);
            if (commands == nullptr)
            {
                continue;
            }
            if (epoch == 5 && rendered == 0)
            {
                auto pending = scene.CreateEntity("Pending render exclusion");
                pending.AddComponent<Transform>();
                pending.AddComponent<MeshRenderer>();
                scene.DestroyEntity(pending);
            }
            const auto slot = commands->GetFrameIndex();
            const uint32_t firstQuery = (epoch * framesPerEpoch + rendered) * 3;
            const auto native = dynamic_cast<VulkanCommandBuffer&>(*commands).GetHandle();
            native.resetQueryPool(*queries, firstQuery, 3);
            renderPipeline.Render(device, *commands, swapChain, scene,
                                  [&](GALCommandBuffer& overlay)
                                  {
                                      if (probeSets[slot] == nullptr)
                                      {
                                          probeSets[slot] = CreateColorProbeResources(device, *probe, *expected, *renderPipeline.m_Frames[slot].color, *sampler);
                                      }
                                      const auto extent = swapChain.GetExtent();
                                      overlay.SetPipeline(*probe);
                                      overlay.SetResourceSet(*probeSets[slot]);
                                      overlay.SetViewport({ .width = static_cast<float>(extent.width), .height = static_cast<float>(extent.height) });
                                      for (uint32_t region = 0; region < 3; ++region)
                                      {
                                          const uint32_t start = extent.width * region / 3;
                                          const uint32_t end = extent.width * (region + 1) / 3;
                                          overlay.SetScissor({ .x = static_cast<int32_t>(start), .width = end - start, .height = extent.height });
                                          native.beginQuery(*queries, firstQuery + region, {});
                                          overlay.Draw(3, 1);
                                          native.endQuery(*queries, firstQuery + region);
                                      }
                                  });
            device.EndFrame(swapChain);
            ++visits[slot];
            ++rendered;
        }
        Require(rendered == framesPerEpoch, "Scene rendering completes each object-count transition");
        for (uint32_t slot = 0; slot < device.GetFrameCount(); ++slot)
        {
            Require(visits[slot] == 2, "Scene rendering reuses every slot twice in each population");
            if (epoch >= 4)
            {
                Require(renderPipeline.m_Frames[slot].objects.size() == 3, "Per-slot bindings grow to the high-water mark and survive shrinking populations");
            }
        }
    }
    device.WaitIdle();
    std::vector<uint64_t> visible(queryCount);
    Require(nativeDevice.getQueryPoolResults(*queries, 0, queryCount, visible.size() * sizeof(uint64_t), visible.data(), sizeof(uint64_t), vk::QueryResultFlagBits::e64) == vk::Result::eSuccess,
            "Scene pipeline output queries are available");
    for (uint32_t epoch = 0; epoch < visibleMasks.size(); ++epoch)
    {
        for (uint32_t frame = 0; frame < framesPerEpoch; ++frame)
        {
            for (uint32_t region = 0; region < 3; ++region)
            {
                const auto count = visible[(epoch * framesPerEpoch + frame) * 3 + region];
                const bool expectedVisible = (visibleMasks[epoch] & (1u << region)) != 0;
                const bool matches = (count != 0) == expectedVisible;
                Require(matches, "Scene pixels match independent transforms, activity, pending removal and empty-frame clearing");
                if (!matches)
                {
                    Log::Error("Scene probe epoch {}, frame {}, region {}: {} visible fragments, expected presence {}.", epoch, frame, region, count, expectedVisible);
                }
            }
        }
    }
    probeSets.clear();
    const auto framebuffer = swapChain.GetExtent();
    const Rect2D viewport { .x = static_cast<int32_t>(framebuffer.width / 4), .y = static_cast<int32_t>(framebuffer.height / 4), .width = framebuffer.width / 2, .height = framebuffer.height / 2 };
    Require(viewport.width != 0 && viewport.height != 0, "Scene viewport test requires a drawable framebuffer");
    std::vector<const GALTexture*> previousColors(device.GetFrameCount());
    std::vector<const GALTexture*> previousDepths(device.GetFrameCount());
    for (uint32_t epoch = 0; epoch < 2; ++epoch)
    {
        std::vector<uint32_t> visits(device.GetFrameCount());
        uint32_t rendered = 0;
        for (uint32_t attempt = 0; attempt < framesPerEpoch * 8 && rendered < framesPerEpoch; ++attempt)
        {
            auto* commands = device.BeginFrame(swapChain);
            if (commands == nullptr)
            {
                continue;
            }
            const auto slot = commands->GetFrameIndex();
            bool overlayCalled = false;
            const Rect2D requested = epoch == 0 ? viewport : Rect2D {};
            renderPipeline.Render(device, *commands, swapChain, scene, [&](GALCommandBuffer&) { overlayCalled = true; }, requested);
            auto& frame = renderPipeline.m_Frames[slot];
            Require(overlayCalled, "Overlay runs for offset and empty scene viewports");
            if (epoch == 0)
            {
                Require(frame.color->GetExtent().width == viewport.width && frame.color->GetExtent().height == viewport.height && frame.depth->GetExtent().width == viewport.width &&
                            frame.depth->GetExtent().height == viewport.height,
                        "Scene color and depth targets match the offset viewport size");
                previousColors[slot] = frame.color.get();
                previousDepths[slot] = frame.depth.get();
            }
            else
            {
                Require(frame.color.get() == previousColors[slot] && frame.depth.get() == previousDepths[slot], "Empty viewport retains the completed slot's scene targets");
            }
            device.EndFrame(swapChain);
            ++visits[slot];
            ++rendered;
        }
        Require(rendered == framesPerEpoch, "Viewport checks render enough frames to reuse every slot");
        for (const auto visitCount : visits)
        {
            Require(visitCount == 2, "Viewport checks visit every frame slot twice");
        }
    }
    device.WaitIdle();
    Log::Info("Scene rendering pixel probes verified zero, one, two and three models across all frame slots.");
}

}
