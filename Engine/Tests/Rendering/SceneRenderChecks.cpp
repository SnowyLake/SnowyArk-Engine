#include <algorithm>
#include <vector>

#include <TestRunner.h>
#include <glm/gtc/quaternion.hpp>

#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Rendering/RenderPipeline.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{

void TestRunner::RunSceneRenderChecks()
{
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
    sceneWorld.Update(0.0f);
    scene.DestroyEntity(pending);
    RenderPipeline::CollectModels(scene, models);
    const auto firstMatrix = first.GetComponent<Transform>().localToWorld;
    const auto secondMatrix = second.GetComponent<Transform>().localToWorld;
    Require(models.size() == 2 && std::ranges::find(models, firstMatrix) != models.end() && std::ranges::find(models, secondMatrix) != models.end(),
            "Extraction includes only active complete models and preserves each complete TRS matrix");
    Require(pending.IsValid() && pending.IsDestroyRequested(), "Extraction filters pending entities before physical cleanup");

    first.GetComponent<Transform>().position.x = 5.0f;
    first.GetComponent<Transform>().dirty = true;
    sceneWorld.Update(0.0f);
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
