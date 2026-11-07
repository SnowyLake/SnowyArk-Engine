#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <vector>

#include <TestRunner.h>
#include <glm/gtc/quaternion.hpp>

#include <Runtime/Core/Time.h>
#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Rendering/RenderPipeline.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{

void TestRunner::RunSceneRenderChecks()
{
    constexpr Extent2D framebuffer { .width = 800, .height = 600 };
    const auto checkViewport = [&](const std::optional<Rect2D> input, const Rect2D expected, const char* message)
    {
        const auto actual = RenderPipeline::ClipSceneViewport(input, framebuffer);
        Require(actual.x == expected.x && actual.y == expected.y && actual.width == expected.width && actual.height == expected.height, message);
    };
    checkViewport(std::nullopt, { .width = 800, .height = 600 }, "Default scene viewport covers the framebuffer");
    checkViewport(Rect2D { .x = 100, .y = 50, .width = 400, .height = 300 }, { .x = 100, .y = 50, .width = 400, .height = 300 }, "Scene viewport preserves an in-bounds offset");
    checkViewport(Rect2D { .x = 700, .y = 500, .width = 200, .height = 200 }, { .x = 700, .y = 500, .width = 100, .height = 100 }, "Scene viewport clips the right and bottom edges");
    checkViewport(Rect2D { .x = -20, .y = -30, .width = 100, .height = 80 }, { .width = 80, .height = 50 }, "Scene viewport clips negative coordinates");
    checkViewport(Rect2D { .x = 30, .y = 40, .height = 100 }, {}, "Zero-width scene viewport is empty");
    checkViewport(Rect2D { .x = 800, .y = 20, .width = 40, .height = 100 }, {}, "Out-of-bounds scene viewport is empty");
    checkViewport(Rect2D { .x = 700, .y = 500, .width = std::numeric_limits<uint32_t>::max(), .height = std::numeric_limits<uint32_t>::max() }, { .x = 700, .y = 500, .width = 100, .height = 100 },
                  "Scene viewport clipping does not overflow");

    World sceneWorld;
    auto& scene = sceneWorld.GetScene();
    std::vector<glm::mat4> models { glm::mat4(1.0f) };
    RenderPipeline::CollectModels(scene, models);
    Require(models.empty(), "An empty Scene clears the previous render snapshot");

    auto first = scene.CreateEntity("First model");
    auto& transform = first.AddComponent<Transform>();
    transform.position = { 2.0f, -1.0f, 3.0f };
    transform.rotation = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    transform.scale = { 2.0f, 3.0f, 4.0f };
    first.AddComponent<MeshRenderer>();
    auto second = scene.CreateEntity("Second model");
    second.AddComponent<Transform>().position = { -2.0f, 0.0f, 0.0f };
    second.AddComponent<MeshRenderer>();
    auto hidden = scene.CreateEntity("Inactive model");
    hidden.AddComponent<Transform>();
    hidden.AddComponent<MeshRenderer>();
    hidden.SetActive(false);
    auto pending = scene.CreateEntity("Pending model");
    pending.AddComponent<Transform>();
    pending.AddComponent<MeshRenderer>();
    scene.CreateEntity("Transform only").AddComponent<Transform>();
    scene.CreateEntity("Renderer only").AddComponent<MeshRenderer>();
    Time::Advance(0.0f);
    sceneWorld.Update();
    scene.DestroyEntity(pending);
    RenderPipeline::CollectModels(scene, models);
    const auto firstMatrix = first.GetComponent<Transform>().localToWorld;
    const auto secondMatrix = second.GetComponent<Transform>().localToWorld;
    Require(models.size() == 2 && std::ranges::find(models, firstMatrix) != models.end() && std::ranges::find(models, secondMatrix) != models.end(),
            "Extraction includes only active complete models and preserves each complete TRS matrix");
    Require(pending.IsValid() && pending.IsDestroyRequested(), "Extraction filters pending entities before physical cleanup");

    first.GetComponent<Transform>().position.x = 5.0f;
    first.GetComponent<Transform>().dirty = true;
    Time::Advance(0.0f);
    sceneWorld.Update();
    Require(std::ranges::find(models, firstMatrix) != models.end(), "Render snapshots own matrices across later Scene updates and storage changes");
    first.RemoveComponent<MeshRenderer>();
    RenderPipeline::CollectModels(scene, models);
    Require(models.size() == 1 && models.front() == secondMatrix, "Removing a renderer removes only its own draw");
    second.RemoveComponent<Transform>();
    RenderPipeline::CollectModels(scene, models);
    Require(models.empty(), "Removing Transform does not leave a stale draw");
    hidden.SetActive(true);
    RenderPipeline::CollectModels(scene, models);
    Require(models.size() == 1, "Enabling a model restores its draw without rebuilding the renderer");
    sceneWorld.Shutdown();
    RenderPipeline::CollectModels(scene, models);
    Require(models.empty(), "A closed Scene produces an empty render snapshot");
}

}
