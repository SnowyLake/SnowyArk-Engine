#include <cmath>
#include <limits>
#include <memory>
#include <string>
#include <string_view>

#include <TestRunner.h>
#include <imgui.h>
#include <imgui_internal.h>

// ImGuizmo requires ImGui types to be declared first.
#include <ImGuizmo.h>

#include <Editor/UI/SceneEditor.h>
#include <Runtime/Core/Log.h>
#include <Runtime/Core/Time.h>
#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>
#include <Runtime/World/World.h>

namespace SnowyArk
{
void TestRunner::RunSceneEditorChecks()
{
    const std::unique_ptr<ImGuiContext, decltype(&ImGui::DestroyContext)> context(ImGui::CreateContext(), &ImGui::DestroyContext);
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280.0f, 720.0f);
    io.DeltaTime = 1.0f / 60.0f;
    io.ConfigInputTrickleEventQueue = false;
    io.ConfigWindowsMoveFromTitleBarOnly = true;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_DockingEnable;
    io.Fonts->Build();
    std::string clipboard;
    auto& platform = ImGui::GetPlatformIO();
    platform.Platform_ClipboardUserData = &clipboard;
    platform.Platform_SetClipboardTextFn = [](ImGuiContext* ctx, const char* text) { *static_cast<std::string*>(ctx->PlatformIO.Platform_ClipboardUserData) = text; };
    World world;
    auto& scene = world.GetScene();
    auto first = scene.CreateEntity("Room##literal");
    first.AddComponent<Transform>();
    auto peer = scene.CreateEntity("Room##literal");
    peer.AddComponent<Transform>();
    auto plain = scene.CreateEntity();
    SceneEditor editor;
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
    const auto rect = frame();
    Require(rect.x > 200 && rect.y > 30 && rect.width > 600 && rect.width < 800 && rect.height > 400 && rect.height < 600, "Scene content excludes side panels, menu, headers and Console");
    Require(ImGui::GetDrawData()->TotalVtxCount > 0, "Three-panel layout draws with an empty selection");

    const auto findPanel = [&](const std::string_view prefix)
    {
        for (auto* window : context->Windows)
        {
            if (std::string_view(window->Name).starts_with(prefix))
            {
                return window;
            }
        }
        return static_cast<ImGuiWindow*>(nullptr);
    };
    auto* hierarchy = findPanel("Hierarchy");
    auto* inspector = findPanel("Inspector");
    auto* console = findPanel("Console");
    Require(hierarchy != nullptr && inspector != nullptr && console != nullptr, "Hierarchy, Inspector and Console have independent dockable windows");
    if (hierarchy == nullptr || inspector == nullptr || console == nullptr)
    {
        return;
    }
    const auto click = [&](const ImVec2 position, const ImGuiMouseButton button = ImGuiMouseButton_Left)
    {
        io.AddMousePosEvent(position.x, position.y);
        frame();
        io.AddMouseButtonEvent(button, true);
        frame();
        io.AddMouseButtonEvent(button, false);
        frame();
    };
    click(ImVec2(hierarchy->DC.CursorStartPos.x + 20.0f, hierarchy->DC.CursorStartPos.y + 5.0f));
    Require(editor.m_Selected == plain, "Hierarchy can select an unnamed entity without Transform");
    editor.Select(first);
    frame();
    const auto inputOrigin = inspector->DC.CursorStartPos;
    click(ImVec2(inputOrigin.x + 5.0f, inputOrigin.y + 5.0f));
    Require(!first.IsActiveSelf() && editor.m_Selected == first, "Active checkbox preserves the selected inactive entity");
    click(ImVec2(inputOrigin.x + 5.0f, inputOrigin.y + 5.0f));
    Require(first.IsActiveSelf(), "Inactive entities can be enabled again in the Inspector");

    const auto replaceText = [&](const char* text)
    {
        io.AddKeyEvent(ImGuiMod_Ctrl, true);
        io.AddKeyEvent(ImGuiKey_A, true);
        frame();
        io.AddKeyEvent(ImGuiKey_A, false);
        io.AddKeyEvent(ImGuiMod_Ctrl, false);
        io.AddKeyEvent(ImGuiKey_Backspace, true);
        frame();
        io.AddKeyEvent(ImGuiKey_Backspace, false);
        io.AddInputCharactersUTF8(text);
        frame();
    };
    click(ImVec2(inputOrigin.x + 100.0f, inputOrigin.y + 5.0f));
    replaceText("");
    Require(first.GetName().empty(), "Name editing accepts an empty string immediately");
    const std::string longName = "Room##literal " + std::string(400, 'x');
    replaceText(longName.c_str());
    Require(first.GetName() == longName, "Name editing grows its string buffer and preserves literal hashes");
    editor.Select(peer);
    frame();
    Require(first.GetName() == longName && editor.m_Name == peer.GetName(), "Switching selection keeps the previous name and loads the selected entity");

    editor.Select(first);
    frame();
    auto& transform = first.GetComponent<Transform>();
    Time::Advance(0.0f);
    world.Update();
    const int selectedId = static_cast<int>(entt::to_integral(first.GetHandle()));
    const auto componentId = ImHashStr("Transform", 0, ImHashData(&selectedId, sizeof(selectedId), inspector->IDStack.back()));
    const auto tableId = ImHashStr("TransformFields", 0, componentId);
    const auto* fields = context->Tables.GetByKey(tableId);
    Require(fields != nullptr, "Transform fields share a table for aligned labels and values");
    if (fields == nullptr)
    {
        return;
    }
    const float firstVectorY = fields->OuterRect.Min.y + fields->RowCellPaddingY;
    const float vectorStep = ImGui::GetFrameHeight() + 2.0f * fields->RowCellPaddingY;
    const auto editNumber = [&](const int row, const int axis, const char* text)
    {
        const auto& values = fields->Columns[1];
        const float width = (values.WorkMaxX - values.WorkMinX - 8.0f) / 3.0f;
        const auto position =
            ImVec2(values.WorkMinX + static_cast<float>(axis) * (width + 4.0f) + (width + ImGui::GetFrameHeight()) * 0.5f, firstVectorY + static_cast<float>(row) * vectorStep + 5.0f);
        io.AddKeyEvent(ImGuiMod_Ctrl, true);
        click(position);
        io.AddKeyEvent(ImGuiMod_Ctrl, false);
        replaceText(text);
        io.AddKeyEvent(ImGuiKey_Enter, true);
        frame();
        io.AddKeyEvent(ImGuiKey_Enter, false);
        frame();
    };
    editNumber(0, 0, "2.5");
    Require(transform.position.x == 2.5f && transform.dirty, "Position input writes the selected Transform and marks it dirty");
    Time::Advance(0.0f);
    world.Update();
    Require(transform.localToWorld[3][0] == 2.5f && !transform.dirty, "Editor changes reach derived matrices in the next World update");
    editNumber(1, 2, "450");
    Require(editor.m_RotationDegrees.z == 450.0f && std::abs(glm::dot(transform.rotation, glm::quat(glm::radians(glm::vec3(0.0f, 0.0f, 90.0f))))) > 0.9999f,
            "Rotation input preserves whole turns while storing the equivalent normalized quaternion");
    frame();
    Require(editor.m_RotationDegrees.z == 450.0f, "Idle frames do not re-decompose the editor's own quaternion");
    transform.rotation = glm::quat(glm::radians(glm::vec3(15.0f, 0.0f, 0.0f)));
    frame();
    Require(std::abs(editor.m_RotationDegrees.x - 15.0f) < 0.001f, "External rotation changes refresh the idle Euler cache");
    editNumber(2, 0, "-2");
    editNumber(2, 1, "0");
    Require(transform.scale.x == -2.0f && transform.scale.y == 0.0f, "Scale editing accepts negative and zero values");
    editNumber(0, 1, "1e999");
    editNumber(1, 0, "1e999");
    editNumber(2, 2, "1e999");
    Require(transform.position.y == 0.0f && std::abs(editor.m_RotationDegrees.x - 15.0f) < 0.001f && transform.scale.z == 1.0f,
            "Overflowing text input cannot write infinite position, rotation or scale values");
    Require(peer.GetComponent<Transform>().position == glm::vec3(0.0f) && peer.GetComponent<Transform>().scale == glm::vec3(1.0f), "Editing one entity preserves peers with the same name");
    Require(!SceneEditor::IsFinite({ std::numeric_limits<float>::quiet_NaN(), 0.0f, 0.0f }) && !SceneEditor::IsFinite({ 0.0f, std::numeric_limits<float>::infinity(), 0.0f }) &&
                SceneEditor::IsFinite({ -1.0f, 0.0f, 450.0f }),
            "Numeric input validation rejects NaN and infinity without rejecting finite values");
    click(ImVec2(fields->Columns[1].WorkMinX + 5.0f, firstVectorY + 5.0f));
    Require(transform.position.x == 0.0f, "Position axis button resets its value to zero");
    click(ImVec2(fields->Columns[1].WorkMinX + 5.0f, firstVectorY + 2.0f * vectorStep + 5.0f));
    Require(transform.scale.x == 1.0f && transform.scale.y == 0.0f, "Scale axis button resets only its own value to one");

    const auto resizeInspector = [&](const float offset)
    {
        const float divider = inspector->Pos.x - 2.0f;
        io.AddMousePosEvent(divider, inspector->Pos.y + 30.0f);
        frame();
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
        frame();
        frame();
        io.AddMousePosEvent(divider + offset, inspector->Pos.y + 30.0f);
        frame();
        io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
        frame();
    };
    resizeInspector(120.0f);
    Require(inspector->Size.x < 230.0f && fields->RowPosY2 - fields->RowPosY1 >= 3.0f * ImGui::GetFrameHeight(), "Narrow Inspector stacks axes instead of clipping three fields side by side");
    const auto& narrowValues = fields->Columns[1];
    io.AddKeyEvent(ImGuiMod_Ctrl, true);
    click(ImVec2((narrowValues.WorkMinX + narrowValues.WorkMaxX) * 0.5f, fields->RowPosY1 + fields->RowCellPaddingY + ImGui::GetFrameHeightWithSpacing() + 5.0f));
    io.AddKeyEvent(ImGuiMod_Ctrl, false);
    replaceText("0.75");
    io.AddKeyEvent(ImGuiKey_Enter, true);
    frame();
    io.AddKeyEvent(ImGuiKey_Enter, false);
    frame();
    Require(transform.scale.y == 0.75f, "Stacked axis fields remain editable after resizing the Inspector");
    resizeInspector(-120.0f);

    Log::ClearHistory();
    Log::Info("visible-marker");
    Log::Warning("hidden-marker");
    frame();
    Require(editor.m_Console.m_Messages.size() == 2, "Console captures real engine logs");
    const auto toolbar = console->DC.CursorStartPos;
    const float optionsWidth = ImGui::CalcTextSize("Options").x + 2.0f * ImGui::GetStyle().FramePadding.x;
    const float clearWidth = ImGui::CalcTextSize("Clear").x + 2.0f * ImGui::GetStyle().FramePadding.x;
    const float copyWidth = ImGui::CalcTextSize("Copy").x + 2.0f * ImGui::GetStyle().FramePadding.x;
    click(ImVec2(toolbar.x + optionsWidth + clearWidth + copyWidth + 12.0f + 20.0f, toolbar.y + 5.0f));
    replaceText("visible-marker");
    Require(editor.m_Console.m_Filter == "visible-marker", "Console filter accepts keyboard input");
    click(ImVec2(toolbar.x + optionsWidth + clearWidth + 8.0f + 5.0f, toolbar.y + 5.0f));
    Require(clipboard == "[info] visible-marker\n", "Console Copy includes only the filtered messages");
    click(ImVec2(toolbar.x + optionsWidth + 4.0f + 5.0f, toolbar.y + 5.0f));
    Require(editor.m_Console.m_Messages.empty(), "Console Clear removes captured messages immediately");
    Log::Info("visible-marker after clear");
    frame();
    Require(editor.m_Console.m_Messages.size() == 1, "Console resumes capturing messages after Clear");

    first.RemoveComponent<Transform>();
    frame();
    Require(editor.m_Selected == first, "Removing Transform preserves entity selection without retaining a component pointer");
    scene.DestroyEntity(first);
    frame();
    Require(editor.m_Selected.GetHandle() == entt::null, "Pending destruction clears selection before component cleanup");
    Time::Advance(0.0f);
    world.Update();
    const auto reused = scene.CreateEntity("Replacement");
    Require(entt::to_entity(first.GetHandle()) == entt::to_entity(reused.GetHandle()), "Selection regression exercises a recycled entity index");
    frame();
    Require(editor.m_Selected.GetHandle() == entt::null, "A recycled entity ID does not inherit selection");
    editor.Select(reused);
    scene.DestroyEntity(reused);
    Time::Advance(0.0f);
    world.Update();
    scene.CreateEntity("Recycled before drawing");
    frame();
    Require(editor.m_Selected.GetHandle() == entt::null, "Destruction and ID reuse between UI frames invalidate the stored generation");
    editor.Select(peer);
    click(ImVec2(hierarchy->Pos.x + 30.0f, hierarchy->Pos.y + hierarchy->Size.y - 30.0f));
    Require(editor.m_Selected.GetHandle() == entt::null, "Clicking empty Hierarchy space clears selection");

    const auto chooseMenuItem = [&](const int row)
    {
        frame();
        Require(context->OpenPopupStack.Size == 1 && context->OpenPopupStack[0].Window != nullptr, "Context menu opens for the clicked control");
        if (context->OpenPopupStack.Size != 1 || context->OpenPopupStack[0].Window == nullptr)
        {
            return;
        }
        const auto origin = context->OpenPopupStack[0].Window->DC.CursorStartPos;
        click(ImVec2(origin.x + 30.0f, origin.y + static_cast<float>(row) * ImGui::GetTextLineHeightWithSpacing() + 5.0f));
    };
    click(ImVec2(hierarchy->Pos.x + 30.0f, hierarchy->Pos.y + hierarchy->Size.y - 30.0f), ImGuiMouseButton_Right);
    chooseMenuItem(0);
    auto created = editor.m_Selected;
    Require(created.IsValid() && created.GetName() == "Empty Entity" && !created.HasComponent<Transform>() && !created.HasComponent<MeshRenderer>(),
            "Hierarchy creates and selects an empty entity after enumeration");
    if (!created.IsValid())
    {
        return;
    }
    const auto openAddComponent = [&]
    {
        frame();
        click(ImVec2((inspector->WorkRect.Min.x + inspector->WorkRect.Max.x) * 0.5f, inspector->DC.CursorMaxPos.y - ImGui::GetFrameHeight() * 0.5f));
    };
    openAddComponent();
    chooseMenuItem(1);
    Require(created.HasComponent<MeshRenderer>() && !created.HasComponent<Transform>(), "Add Component can add MeshRenderer without silently adding Transform");
    openAddComponent();
    chooseMenuItem(0);
    Require(created.HasComponent<Transform>() && created.GetComponent<Transform>().GetEntity() == created && created.GetComponent<Transform>().position == glm::vec3(0.0f),
            "Add Component lists only missing types and binds a default Transform to its entity");
    openAddComponent();
    chooseMenuItem(0);
    Require(created.HasComponent<Transform>() && created.HasComponent<MeshRenderer>(), "Add Component does not add duplicates when all supported components exist");
    io.AddKeyEvent(ImGuiKey_Escape, true);
    frame();
    io.AddKeyEvent(ImGuiKey_Escape, false);
    frame();
    Require(context->OpenPopupStack.empty(), "Escape closes the Add Component menu with the editor's keyboard navigation enabled");

    const auto createdId = static_cast<int>(entt::to_integral(created.GetHandle()));
    const auto createdScope = ImHashData(&createdId, sizeof(createdId), inspector->IDStack.back());
    const auto createdTransformScope = ImHashStr("Transform", 0, createdScope);
    const auto createdRendererScope = ImHashStr("MeshRenderer", 0, createdScope);
    // Exercise the collision-prone state where neither header pushes an open tree-node ID.
    inspector->StateStorage.SetInt(ImHashStr("Transform", 0, createdTransformScope), 0);
    inspector->StateStorage.SetInt(ImHashStr("MeshRenderer", 0, createdRendererScope), 0);
    frame();
    const float headerY = inspector->DC.CursorStartPos.y + ImGui::GetFrameHeight() + 2.0f * ImGui::GetStyle().ItemSpacing.y;
    const float menuX = inspector->WorkRect.Max.x - ImGui::GetFrameHeight() * 0.5f;
    click(ImVec2(menuX, headerY + ImGui::GetFrameHeightWithSpacing() + 5.0f));
    chooseMenuItem(0);
    Require(!created.HasComponent<MeshRenderer>() && created.HasComponent<Transform>(), "Collapsed MeshRenderer menu removes only MeshRenderer");
    editor.m_RotationDegrees = glm::vec3(360.0f);
    click(ImVec2(menuX, headerY + 5.0f));
    chooseMenuItem(0);
    Require(!created.HasComponent<Transform>() && editor.m_Selected == created, "Collapsed Transform menu removes the component and preserves selection");
    openAddComponent();
    chooseMenuItem(0);
    Require(created.HasComponent<Transform>() && editor.m_RotationDegrees == glm::vec3(0.0f), "Re-adding Transform resets the previous component's Euler edit cache");

    editor.Select(peer);
    frame();
    click(ImVec2(hierarchy->DC.CursorStartPos.x + 20.0f, hierarchy->DC.CursorStartPos.y + 5.0f), ImGuiMouseButton_Right);
    Require(editor.m_Selected == created, "Right-click selects the entity targeted by its context menu");
    chooseMenuItem(0);
    Require(created.IsValid() && created.IsDestroyRequested() && editor.m_Selected.GetHandle() == entt::null, "Hierarchy deletion requests deferred cleanup and clears selection immediately");
    Time::Advance(0.0f);
    world.Update();
    Require(!created.IsValid() && peer.IsValid(), "World cleanup removes the deleted entity without touching peers");
    frame();
    editor.Select(peer);
    world.Shutdown();
    frame();
    Require(editor.m_Selected.GetHandle() == entt::null, "World shutdown clears selection before reading the removed entity");

    const auto restoredRect = frame();
    io.DisplayFramebufferScale = ImVec2(2.0f, 2.0f);
    const auto scaled = frame();
    Require(scaled.x == restoredRect.x * 2 && scaled.y == restoredRect.y * 2 && scaled.width == restoredRect.width * 2 && scaled.height == restoredRect.height * 2,
            "Scene rectangle converts logical coordinates to framebuffer pixels");
    io.DisplaySize = ImVec2(400.0f, 240.0f);
    frame();
    const auto narrow = frame();
    Require(narrow.width <= 800 && narrow.height <= 480, "Narrow layouts never wrap a negative content size into an unsigned extent");
    io.DisplaySize = ImVec2(0.0f, 0.0f);
    const auto minimized = frame();
    Require(minimized.width == 0 || minimized.height == 0, "Zero-size display returns an explicit empty Scene region");
    editor.ClearSelection();
}
}
