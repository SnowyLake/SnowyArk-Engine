#include <cmath>
#include <limits>
#include <memory>
#include <string>

#include <TestRunner.h>
#include <glm/ext/matrix_transform.hpp>
#include <imgui.h>
#include <imgui_internal.h>

// ImGuizmo requires ImGui types to be declared first.
#include <ImGuizmo.h>

#include <Editor/UI/SceneEditor.h>
#include <Editor/UI/SceneViewport.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{
void TestRunner::RunSceneViewportChecks()
{
    using Operation = SceneViewport::Operation;
    Transform transform;
    transform.SetLocalScale({ -2.0f, 0.0f, 3.0f });
    const auto rotation = glm::quat(glm::radians(glm::vec3(20.0f, 35.0f, -70.0f)));
    transform.SetLocalRotation(rotation);
    auto matrix = glm::translate(glm::mat4(1.0f), { 2.0f, 3.0f, 4.0f }) * glm::mat4_cast(rotation);
    Require(SceneViewport::ApplyGizmo(transform, Operation::Translate, matrix) && transform.GetLocalPosition() == glm::vec3(2, 3, 4) && transform.GetLocalScale() == glm::vec3(-2, 0, 3) &&
                std::abs(glm::dot(transform.GetLocalRotation(), rotation)) > 0.9999f,
            "Gizmo translation preserves signed and zero scale and rotation");
    matrix = glm::mat4_cast(glm::quat(glm::radians(glm::vec3(0.0f, 0.0f, 90.0f))));
    Require(SceneViewport::ApplyGizmo(transform, Operation::Rotate, matrix) && transform.GetLocalPosition() == glm::vec3(2, 3, 4) && transform.GetLocalScale() == glm::vec3(-2, 0, 3) &&
                std::abs(glm::dot(transform.GetLocalRotation(), transform.GetLocalRotation()) - 1.0f) < 0.0001f,
            "Gizmo rotation writes a normalized quaternion without decomposing singular scale");
    transform.SetLocalScale({ -2, 1, -3 });
    matrix = glm::scale(glm::mat4_cast(transform.GetLocalRotation()), { 4.0f, 5.0f, 6.0f });
    const auto savedRotation = transform.GetLocalRotation();
    Require(SceneViewport::ApplyGizmo(transform, Operation::Scale, matrix) && glm::length(transform.GetLocalScale() - glm::vec3(-4, 5, -6)) < 0.0001f && transform.GetLocalRotation() == savedRotation,
            "Gizmo local scaling preserves each axis sign and rotation");
    const auto savedPosition = transform.GetLocalPosition();
    matrix[0][0] = std::numeric_limits<float>::quiet_NaN();
    Require(!SceneViewport::ApplyGizmo(transform, Operation::Translate, matrix) && transform.GetLocalPosition() == savedPosition, "Invalid Gizmo output is rejected without mutation");

    {
        World hierarchyWorld;
        auto& hierarchyScene = hierarchyWorld.GetScene();
        auto parent = hierarchyScene.CreateEntity();
        auto child = hierarchyScene.CreateEntity();
        const auto turn = glm::angleAxis(glm::radians(90.0f), glm::vec3(0.0f, 0.0f, 1.0f));
        parent.GetTransform().SetLocalPosition({ 10.0f, 0.0f, 0.0f });
        parent.GetTransform().SetLocalRotation(turn);
        parent.GetTransform().SetLocalScale(glm::vec3(2.0f));
        Require(child.GetTransform().SetParent(parent, TransformParentMode::KeepLocal), "Gizmo test creates a parented transform");
        const auto translated = glm::translate(glm::mat4(1.0f), { 10.0f, 4.0f, 0.0f });
        Require(SceneViewport::ApplyGizmo(child.GetTransform(), Operation::Translate, translated) && glm::length(child.GetTransform().GetLocalPosition() - glm::vec3(2.0f, 0.0f, 0.0f)) < 0.0001f,
                "Gizmo world translation converts through a rotated and scaled parent");
        Require(SceneViewport::ApplyGizmo(child.GetTransform(), Operation::Rotate, glm::mat4_cast(turn)) && std::abs(child.GetTransform().GetLocalRotation().w - 1.0f) < 0.0001f,
                "Gizmo world rotation converts through the parent's rotation");
        parent.GetTransform().SetLocalScale({ 0.0f, 1.0f, 1.0f });
        const auto position = child.GetTransform().GetLocalPosition();
        Require(!SceneViewport::ApplyGizmo(child.GetTransform(), Operation::Translate, translated) && child.GetTransform().GetLocalPosition() == position,
                "Gizmo translation rejects a singular parent without mutation");
    }

    const std::unique_ptr<ImGuiContext, decltype(&ImGui::DestroyContext)> context(ImGui::CreateContext(), &ImGui::DestroyContext);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable | ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigInputTrickleEventQueue = false;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    io.DisplaySize = { 1280, 720 };
    io.DeltaTime = 1.0f / 60.0f;
    io.Fonts->Build();
    World world;
    auto& scene = world.GetScene();
    auto entity = scene.CreateEntity("Gizmo subject");

    SceneEditor editor;
    editor.Select(entity);
    const auto frame = [&]
    {
        ImGui::NewFrame();
        ImGuizmo::SetImGuiContext(context.get());
        ImGuizmo::BeginFrame();
        const auto rect = editor.Draw(scene);
        ImGui::Render();
        return rect;
    };
    frame();
    auto rect = frame();
    auto* sceneWindow = ImGui::FindWindowByName("Scene");
    auto* inspector = ImGui::FindWindowByName("Inspector");
    auto* console = ImGui::FindWindowByName("Console");
    Require(sceneWindow->DockIsActive && inspector->DockIsActive && console->DockIsActive, "Default layout docks the editor panels inside one viewport");
    Require((io.ConfigFlags & ImGuiConfigFlags_ViewportsEnable) == 0, "Docking does not enable native platform viewports");
    auto* hierarchy = ImGui::FindWindowByName("Hierarchy");
    ImGui::DockContextQueueUndockWindow(context.get(), hierarchy);
    frame();
    frame();
    io.AddMousePosEvent(hierarchy->Pos.x + 100, hierarchy->Pos.y + 8);
    frame();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frame();
    Require(editor.m_Selected == entity, "Dragging a floating Hierarchy title preserves selection");
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    frame();
    io.AddMousePosEvent(hierarchy->InnerRect.Min.x + 20, hierarchy->InnerRect.Min.y + 100);
    frame();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frame();
    Require(editor.m_Selected.GetHandle() == entt::null, "Clicking empty Hierarchy content clears selection");
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    frame();
    editor.Select(entity);
    ImGui::DockContextQueueUndockWindow(context.get(), console);
    frame();
    frame();
    ImGui::DockContextQueueDock(context.get(), sceneWindow, sceneWindow->DockNode, console, ImGuiDir_None, 0.5f, false);
    frame();
    frame();
    Require(sceneWindow->DockId == console->DockId, "Console and Scene can share a dock node as tabs");
    editor.m_ShowInspector = false;
    const std::string savedLayout = ImGui::SaveIniSettingsToMemory();
    ImGui::DockBuilderRemoveNode(ImHashStr("SnowyArkDockspace"));
    editor.m_ShowInspector = true;
    ImGui::LoadIniSettingsFromMemory(savedLayout.c_str(), savedLayout.size());
    frame();
    frame();
    Require(!editor.m_ShowInspector && sceneWindow->DockId == console->DockId, "Restoring settings preserves panel visibility and merged tabs");
    editor.m_ShowInspector = true;
    editor.m_ResetLayout = true;
    frame();
    rect = frame();
    Require(sceneWindow->DockId != console->DockId && inspector->DockIsActive, "Reset rebuilds the default separated layout");
    const ImVec2 center(static_cast<float>(rect.x) + static_cast<float>(rect.width) * 0.5f, static_cast<float>(rect.y) + static_cast<float>(rect.height) * 0.5f);
    ImGui::FocusWindow(sceneWindow);
    io.AddMousePosEvent(center.x, center.y);
    frame();
    const auto press = [&](const ImGuiKey key)
    {
        io.AddKeyEvent(key, true);
        frame();
        io.AddKeyEvent(key, false);
        frame();
    };
    press(ImGuiKey_E);
    Require(editor.m_Viewport.m_Operation == Operation::Rotate, "Focused Scene consumes the rotate shortcut");
    ImGui::FocusWindow(inspector);
    press(ImGuiKey_W);
    Require(editor.m_Viewport.m_Operation == Operation::Rotate, "Inspector focus does not trigger Scene shortcuts");
    ImGui::FocusWindow(sceneWindow);
    press(ImGuiKey_R);
    io.AddMousePosEvent(center.x, center.y);
    frame();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frame();
    Require(ImGuizmo::IsUsing(), "The scale center starts a Gizmo drag");
    io.AddMousePosEvent(center.x + 20.0f, center.y);
    frame();
    Require(entity.GetComponent<Transform>().GetLocalScale().x > 1.0f, "A scale drag updates the selected Transform");
    const auto gizmoView = editor.GetRenderView().view;
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    io.AddMousePosEvent(center.x + 60.0f, center.y);
    io.AddMouseWheelEvent(0, 2);
    frame();
    Require(std::abs(entity.GetComponent<Transform>().GetLocalScale().x - 1.5f) < 0.0001f, "Ctrl snaps the scale factor to half steps");
    Require(editor.GetRenderView().view == gizmoView, "A Gizmo drag blocks camera zoom");
    io.AddMousePosEvent(inspector->Pos.x + 30, inspector->Pos.y + 80);
    frame();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    frame();
    Require(!ImGuizmo::IsUsing(), "Releasing outside Scene ends a Gizmo drag");
    const auto releasedScale = entity.GetComponent<Transform>().GetLocalScale();
    io.AddMousePosEvent(center.x + 60.0f, center.y);
    frame();
    Require(entity.GetComponent<Transform>().GetLocalScale() == releasedScale, "Returning to Scene after release does not apply an extra scale change");
    io.AddMousePosEvent(center.x, center.y);
    frame();
    const auto beforeOrbit = editor.GetRenderView().view;
    io.AddKeyEvent(ImGuiMod_Alt, true);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frame();
    io.AddMousePosEvent(center.x + 45.0f, center.y + 25.0f);
    frame();
    Require(editor.GetRenderView().view != beforeOrbit && editor.m_Viewport.m_NavigationButton == ImGuiMouseButton_Left, "Alt-left drag orbits the scene camera");
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    io.AddKeyEvent(ImGuiMod_Alt, false);
    frame();
    Require(editor.m_Viewport.m_NavigationButton < 0, "Releasing the mouse ends camera navigation");
    const auto beforeOutside = editor.GetRenderView().view;
    io.AddMousePosEvent(inspector->Pos.x + 30, inspector->Pos.y + 80);
    io.AddMouseWheelEvent(0, 2);
    frame();
    Require(editor.GetRenderView().view == beforeOutside, "Inspector wheel input does not zoom the scene");
    io.AddMousePosEvent(center.x, center.y);
    frame();
    const auto beforePan = editor.GetRenderView().view;
    io.AddMouseButtonEvent(ImGuiMouseButton_Middle, true);
    frame();
    io.AddMousePosEvent(center.x + 30.0f, center.y + 15.0f);
    frame();
    Require(editor.GetRenderView().view != beforePan && editor.m_Viewport.m_NavigationButton == ImGuiMouseButton_Middle, "Middle drag pans the scene camera");
    io.AddFocusEvent(false);
    frame();
    Require(editor.m_Viewport.m_NavigationButton < 0, "Application focus loss cancels a held navigation gesture");
    io.AddMouseButtonEvent(ImGuiMouseButton_Middle, false);
    io.AddFocusEvent(true);
    frame();
    ImGui::FocusWindow(sceneWindow);
    io.AddMousePosEvent(center.x, center.y);
    frame();
    const auto beforeDragZoom = editor.GetRenderView().view;
    io.AddKeyEvent(ImGuiMod_Alt, true);
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    frame();
    io.AddMousePosEvent(center.x, center.y + 30.0f);
    frame();
    Require(editor.GetRenderView().view != beforeDragZoom && editor.m_Viewport.m_NavigationButton == ImGuiMouseButton_Right, "Alt-right drag zooms the scene camera");
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    io.AddKeyEvent(ImGuiMod_Alt, false);
    frame();
    const auto beforeWheel = editor.GetRenderView().view;
    io.AddMouseWheelEvent(0, 1);
    frame();
    Require(editor.GetRenderView().view != beforeWheel && editor.m_Viewport.m_NavigationButton < 0, "Scene wheel zoom works after a navigation drag ends");
    editor.m_ShowScene = false;
    const auto hidden = frame();
    Require(hidden.width == 0 && hidden.height == 0, "A hidden Scene requests no offscreen render target");
}
}
