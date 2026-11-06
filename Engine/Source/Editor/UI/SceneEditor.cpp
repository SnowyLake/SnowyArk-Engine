#include <Editor/UI/SceneEditor.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <string_view>

#include <imgui.h>
#include <imgui_internal.h>
#include <imgui_stdlib.h>

#include <Runtime/Core/Log.h>
#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>

// Component and hierarchy menus adapted from Hazel (Apache-2.0), with SnowyArk lifecycle and ImGui 1.92 changes.
// See Engine/ThirdParty/Hazel/NOTICE.txt and LICENSE.txt for provenance and license terms.

namespace SnowyArk
{
SceneEditor::SceneEditor()
    : m_Context(ImGui::GetCurrentContext())
{
    ImGuiSettingsHandler settings;
    settings.TypeName = "SnowyArk";
    settings.TypeHash = ImHashStr(settings.TypeName);
    settings.UserData = this;
    settings.ReadOpenFn = [](ImGuiContext*, ImGuiSettingsHandler* handler, const char* name) -> void* { return std::string_view(name) == "Panels" ? handler->UserData : nullptr; };
    settings.ReadLineFn = [](ImGuiContext*, ImGuiSettingsHandler*, void* entry, const char* line)
    {
        auto& editor = *static_cast<SceneEditor*>(entry);
        const std::string_view value(line);
        if (value == "Hierarchy=0" || value == "Hierarchy=1")
            editor.m_ShowHierarchy = value.back() == '1';
        if (value == "Scene=0" || value == "Scene=1")
            editor.m_ShowScene = value.back() == '1';
        if (value == "Inspector=0" || value == "Inspector=1")
            editor.m_ShowInspector = value.back() == '1';
        if (value == "Console=0" || value == "Console=1")
            editor.m_ShowConsole = value.back() == '1';
    };
    settings.WriteAllFn = [](ImGuiContext*, ImGuiSettingsHandler* handler, ImGuiTextBuffer* output)
    {
        const auto& editor = *static_cast<SceneEditor*>(handler->UserData);
        output->appendf("[SnowyArk][Panels]\nHierarchy=%d\nScene=%d\nInspector=%d\nConsole=%d\n\n", editor.m_ShowHierarchy, editor.m_ShowScene, editor.m_ShowInspector, editor.m_ShowConsole);
    };
    ImGui::AddSettingsHandler(&settings);
}

SceneEditor::~SceneEditor()
{
    if (ImGui::GetCurrentContext() == m_Context)
    {
        ImGui::RemoveSettingsHandler("SnowyArk");
    }
}

void SceneEditor::LoadLayout(const std::filesystem::path& path)
{
    m_LayoutPath = path;
    std::ifstream input(path, std::ios::binary);
    if (input)
    {
        const std::string data((std::istreambuf_iterator<char>(input)), std::istreambuf_iterator<char>());
        ImGui::LoadIniSettingsFromMemory(data.c_str(), data.size());
    }
}

void SceneEditor::SaveLayout()
{
    ImGui::GetIO().WantSaveIniSettings = false;
    if (m_LayoutPath.empty())
    {
        return;
    }
    std::error_code error;
    std::filesystem::create_directories(m_LayoutPath.parent_path(), error);
    if (error)
    {
        Log::Warning("Cannot create the editor layout directory: {}.", error.message());
        return;
    }
    size_t length = 0;
    const char* data = ImGui::SaveIniSettingsToMemory(&length);
    std::ofstream output(m_LayoutPath, std::ios::binary | std::ios::trunc);
    output.write(data, static_cast<std::streamsize>(length));
    output.close();
    if (!output)
    {
        Log::Warning("Cannot save the editor layout.");
    }
}

Rect2D SceneEditor::Draw(Scene& scene, ImTextureData* sceneTexture)
{
    if (!scene.IsValid(m_Selected) || m_Selected.IsDestroyRequested())
    {
        ClearSelection();
    }
    if (ImGui::GetIO().WantSaveIniSettings)
    {
        SaveLayout();
    }
    if (ImGui::GetIO().DisplaySize.x <= 0.0f || ImGui::GetIO().DisplaySize.y <= 0.0f)
    {
        m_Viewport.CancelInteraction();
        return {};
    }
    if (ImGui::BeginMainMenuBar())
    {
        DrawMenuBar();
        ImGui::EndMainMenuBar();
    }
    const auto* viewport = ImGui::GetMainViewport();
    const ImGuiID dockspace = ImHashStr("SnowyArkDockspace");
    if (m_ResetLayout || ImGui::DockBuilderGetNode(dockspace) == nullptr)
    {
        ImGui::DockBuilderRemoveNode(dockspace);
        ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
        ImGui::DockBuilderSetNodeSize(dockspace, viewport->WorkSize);
        ImGuiID center = dockspace;
        const auto left = ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.18f, nullptr, &center);
        const auto right = ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.31f, nullptr, &center);
        const auto bottom = ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.25f, nullptr, &center);
        ImGui::DockBuilderDockWindow("Hierarchy", left);
        ImGui::DockBuilderDockWindow("Inspector", right);
        ImGui::DockBuilderDockWindow("Console", bottom);
        ImGui::DockBuilderDockWindow("Scene", center);
        ImGui::DockBuilderFinish(dockspace);
        m_ResetLayout = false;
    }
    ImGui::DockSpaceOverViewport(dockspace, viewport);
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f, 4.0f));
    if (m_ShowHierarchy)
    {
        if (ImGui::Begin("Hierarchy", &m_ShowHierarchy))
            DrawHierarchy(scene);
        ImGui::End();
    }
    if (m_ShowInspector)
    {
        if (ImGui::Begin("Inspector", &m_ShowInspector))
            DrawInspector();
        ImGui::End();
    }
    Rect2D sceneRect;
    if (m_ShowScene)
    {
        if (ImGui::Begin("Scene", &m_ShowScene, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        {
            sceneRect = m_Viewport.Draw(m_Selected, sceneTexture);
        }
        else
        {
            m_Viewport.CancelInteraction();
        }
        ImGui::End();
    }
    else
    {
        m_Viewport.CancelInteraction();
    }
    if (m_ShowConsole)
    {
        if (ImGui::Begin("Console", &m_ShowConsole))
            m_Console.Draw();
        ImGui::End();
    }
    ImGui::PopStyleVar(2);
    return sceneRect;
}

const RenderView& SceneEditor::GetRenderView() const
{
    return m_Viewport.GetRenderView();
}

void SceneEditor::ClearSelection()
{
    m_Selected = {};
    m_Name.clear();
    m_RotationDegrees = glm::vec3(0.0f);
    m_ObservedRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    m_NameEditing = false;
    m_RotationEditing = false;
}

bool SceneEditor::IsCloseRequested() const
{
    return m_CloseRequested;
}

void SceneEditor::DrawMenuBar()
{
    if (ImGui::BeginMenu("File"))
    {
        ImGui::MenuItem("New Scene", nullptr, false, false);
        ImGui::MenuItem("Open Scene...", nullptr, false, false);
        ImGui::MenuItem("Save Scene", nullptr, false, false);
        ImGui::Separator();
        if (ImGui::MenuItem("Exit"))
        {
            m_CloseRequested = true;
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Edit"))
    {
        ImGui::MenuItem("Undo", nullptr, false, false);
        ImGui::MenuItem("Redo", nullptr, false, false);
        ImGui::Separator();
        if (ImGui::MenuItem("Deselect", nullptr, false, m_Selected.GetHandle() != entt::null))
        {
            ClearSelection();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Window"))
    {
        bool visibilityChanged = ImGui::MenuItem("Hierarchy", nullptr, &m_ShowHierarchy);
        visibilityChanged |= ImGui::MenuItem("Scene", nullptr, &m_ShowScene);
        visibilityChanged |= ImGui::MenuItem("Inspector", nullptr, &m_ShowInspector);
        visibilityChanged |= ImGui::MenuItem("Console", nullptr, &m_ShowConsole);
        if (visibilityChanged)
        {
            ImGui::MarkIniSettingsDirty();
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Save Layout"))
            SaveLayout();
        if (ImGui::MenuItem("Reset Layout"))
        {
            m_ShowHierarchy = m_ShowScene = m_ShowInspector = m_ShowConsole = true;
            m_ResetLayout = true;
            ImGui::MarkIniSettingsDirty();
        }
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help"))
    {
        ImGui::TextUnformatted("SnowyArk Engine");
        ImGui::EndMenu();
    }
}

void SceneEditor::Select(const Entity entity)
{
    if (m_Selected == entity)
    {
        return;
    }
    ClearSelection();
    m_Selected = entity;
    m_Name = entity.GetName();
    Log::Info("Selected '{}'.", m_Name);
    if (const auto* transform = entity.TryGetComponent<Transform>())
    {
        m_ObservedRotation = transform->rotation;
        m_RotationDegrees = glm::degrees(glm::eulerAngles(m_ObservedRotation));
    }
}

void SceneEditor::DrawHierarchy(Scene& scene)
{
    bool hoveredEntity = false;
    Entity deleted;
    for (const auto [handle] : scene.GetRegistry().storage<entt::entity>().each())
    {
        const auto entity = scene.GetEntity(handle);
        if (entity.IsDestroyRequested())
        {
            continue;
        }
        ImGui::PushID(static_cast<int>(entt::to_integral(handle)));
        const auto position = ImGui::GetCursorScreenPos();
        const auto name = entity.GetName();
        if (ImGui::Selectable("##Entity", entity == m_Selected, ImGuiSelectableFlags_None, ImVec2(0.0f, ImGui::GetTextLineHeight())))
        {
            Select(entity);
        }
        hoveredEntity |= ImGui::IsItemHovered();
        const auto color = ImGui::GetColorU32(entity.IsActiveSelf() ? ImGuiCol_Text : ImGuiCol_TextDisabled);
        if (name.empty())
        {
            ImGui::GetWindowDrawList()->AddText(position, color, "(Unnamed)");
        }
        else
        {
            ImGui::GetWindowDrawList()->AddText(position, color, name.data(), name.data() + name.size());
        }
        if (ImGui::BeginPopupContextItem("EntityActions"))
        {
            Select(entity);
            if (ImGui::MenuItem("Delete Entity"))
            {
                deleted = entity;
            }
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    if (ImGui::IsWindowHovered() && ImGui::GetCurrentWindow()->InnerRect.Contains(ImGui::GetIO().MousePos) && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !hoveredEntity)
    {
        ClearSelection();
    }
    if (deleted.GetHandle() != entt::null)
    {
        Log::Info("Deleted '{}'.", deleted.GetName());
        scene.DestroyEntity(deleted);
        if (m_Selected == deleted)
        {
            ClearSelection();
        }
    }
    if (ImGui::BeginPopupContextWindow("HierarchyActions", ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
    {
        if (ImGui::MenuItem("Create Empty Entity"))
        {
            Select(scene.CreateEntity("Empty Entity"));
        }
        ImGui::EndPopup();
    }
}

template <typename T, typename UIFunction>
bool SceneEditor::DrawComponent(const char* name, Entity entity, UIFunction drawFields)
{
    if (!entity.HasComponent<T>())
    {
        return false;
    }
    // Keep menu IDs distinct even when the component header is collapsed.
    ImGui::PushID(name);
    const float menuWidth = ImGui::CalcTextSize("...").x + 2.0f * ImGui::GetStyle().FramePadding.x;
    const float menuX = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - menuWidth;
    const bool open = ImGui::CollapsingHeader(name, ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_AllowOverlap);
    ImGui::SameLine(menuX);
    if (ImGui::Button("...", ImVec2(menuWidth, ImGui::GetFrameHeight())))
    {
        ImGui::OpenPopup("ComponentSettings");
    }
    bool remove = false;
    if (ImGui::BeginPopup("ComponentSettings"))
    {
        remove = ImGui::MenuItem("Remove Component");
        ImGui::EndPopup();
    }
    if (open)
    {
        drawFields(entity.GetComponent<T>());
    }
    if (remove)
    {
        entity.RemoveComponent<T>();
    }
    ImGui::PopID();
    return open && !remove;
}

template <typename T>
bool SceneEditor::DrawAddComponentEntry(const char* name)
{
    if (!m_Selected.HasComponent<T>() && ImGui::MenuItem(name))
    {
        m_Selected.AddComponent<T>();
        ImGui::CloseCurrentPopup();
        return true;
    }
    return false;
}

void SceneEditor::DrawInspector()
{
    if (m_Selected.GetHandle() == entt::null)
    {
        ImGui::TextDisabled("Select an entity");
        return;
    }

    ImGui::PushID(static_cast<int>(entt::to_integral(m_Selected.GetHandle())));
    if (!m_NameEditing && m_Name != m_Selected.GetName())
    {
        m_Name = m_Selected.GetName();
    }
    bool active = m_Selected.IsActiveSelf();
    if (ImGui::Checkbox("##Active", &active))
    {
        m_Selected.SetActive(active);
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Active");
    }
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::InputText("##Name", &m_Name))
    {
        m_Selected.SetName(m_Name);
    }
    m_NameEditing = ImGui::IsItemActive();
    ImGui::Spacing();

    const bool transformOpen = DrawComponent<Transform>("Transform", m_Selected,
                                                        [this](Transform& transform)
                                                        {
                                                            if (!ImGui::BeginTable("TransformFields", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoSavedSettings))
                                                            {
                                                                m_RotationEditing = false;
                                                                return;
                                                            }
                                                            ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthFixed, ImGui::CalcTextSize("Rotation").x);
                                                            ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
                                                            auto position = transform.position;
                                                            if (DrawVector3("Position", position, 0.01f) && IsFinite(position))
                                                            {
                                                                transform.position = position;
                                                                transform.dirty = true;
                                                            }
                                                            if (!m_RotationEditing && m_ObservedRotation != transform.rotation)
                                                            {
                                                                m_ObservedRotation = transform.rotation;
                                                                m_RotationDegrees = glm::degrees(glm::eulerAngles(m_ObservedRotation));
                                                            }
                                                            const auto previousDegrees = m_RotationDegrees;
                                                            if (DrawVector3("Rotation", m_RotationDegrees, 0.5f))
                                                            {
                                                                if (IsFinite(m_RotationDegrees))
                                                                {
                                                                    m_ObservedRotation = glm::normalize(glm::quat(glm::radians(m_RotationDegrees)));
                                                                    transform.rotation = m_ObservedRotation;
                                                                    transform.dirty = true;
                                                                }
                                                                else
                                                                {
                                                                    m_RotationDegrees = previousDegrees;
                                                                }
                                                            }
                                                            m_RotationEditing = ImGui::IsItemActive();
                                                            auto scale = transform.scale;
                                                            if (DrawVector3("Scale", scale, 0.01f, 1.0f) && IsFinite(scale))
                                                            {
                                                                transform.scale = scale;
                                                                transform.dirty = true;
                                                            }
                                                            ImGui::EndTable();
                                                        });
    if (!transformOpen)
    {
        m_RotationEditing = false;
    }
    DrawComponent<MeshRenderer>("MeshRenderer", m_Selected,
                                [this](MeshRenderer&)
                                {
                                    ImGui::TextUnformatted("Mesh: Viking room");
                                    if (!m_Selected.HasComponent<Transform>())
                                    {
                                        ImGui::TextWrapped("Add Transform to render this entity.");
                                    }
                                });
    ImGui::Spacing();
    ImGui::Separator();
    ImGui::Spacing();
    const float buttonWidth = std::min(160.0f, ImGui::GetContentRegionAvail().x);
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (ImGui::GetContentRegionAvail().x - buttonWidth) * 0.5f);
    if (ImGui::Button("Add Component", ImVec2(buttonWidth, 0.0f)))
    {
        ImGui::OpenPopup("AddComponent");
    }
    if (ImGui::BeginPopup("AddComponent"))
    {
        if (DrawAddComponentEntry<Transform>("Transform"))
        {
            m_RotationDegrees = glm::vec3(0.0f);
            m_ObservedRotation = glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            m_RotationEditing = false;
        }
        DrawAddComponentEntry<MeshRenderer>("MeshRenderer");
        if (m_Selected.HasComponent<Transform>() && m_Selected.HasComponent<MeshRenderer>())
        {
            ImGui::TextDisabled("All components already added");
        }
        ImGui::EndPopup();
    }
    ImGui::PopID();
}

bool SceneEditor::DrawVector3(const char* label, glm::vec3& value, const float speed, const float resetValue)
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::TableNextColumn();
    ImGui::PushID(label);
    ImGui::BeginGroup();
    const auto& style = ImGui::GetStyle();
    const float availableWidth = ImGui::GetContentRegionAvail().x;
    const float buttonWidth = ImGui::GetFrameHeight();
    const float minimumWidth = buttonWidth + ImGui::CalcTextSize("-0.00").x + 2.0f * style.FramePadding.x;
    constexpr float axisSpacing = 4.0f;
    const bool inlineAxes = availableWidth >= 3.0f * minimumWidth + 2.0f * axisSpacing;
    const float width = std::max(1.0f, inlineAxes ? (availableWidth - 2.0f * axisSpacing) / 3.0f : availableWidth);
    constexpr const char* labels[] = { "X", "Y", "Z" };
    const ImVec4 colors[] = { { 0.65f, 0.15f, 0.15f, 1.0f }, { 0.15f, 0.48f, 0.20f, 1.0f }, { 0.16f, 0.30f, 0.65f, 1.0f } };
    bool changed = false;
    for (int axis = 0; axis < 3; ++axis)
    {
        if (axis != 0 && inlineAxes)
        {
            ImGui::SameLine(0.0f, axisSpacing);
        }
        ImGui::PushID(axis);
        const auto color = colors[axis];
        ImGui::PushStyleColor(ImGuiCol_Button, color);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(color.x + 0.1f, color.y + 0.1f, color.z + 0.1f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(color.x * 0.8f, color.y * 0.8f, color.z * 0.8f, 1.0f));
        if (ImGui::Button(labels[axis], ImVec2(buttonWidth, 0.0f)))
        {
            value[axis] = resetValue;
            changed = true;
        }
        ImGui::PopStyleColor(3);
        if (ImGui::IsItemHovered())
        {
            ImGui::SetTooltip("Reset %s to %.0f", labels[axis], resetValue);
        }
        ImGui::SameLine(0.0f, 0.0f);
        ImGui::SetNextItemWidth(std::max(1.0f, width - buttonWidth));
        changed |= ImGui::DragFloat("##Value", &value[axis], speed, 0.0f, 0.0f, "%.2f");
        ImGui::PopID();
    }
    ImGui::EndGroup();
    ImGui::PopID();
    return changed;
}

bool SceneEditor::IsFinite(const glm::vec3& value)
{
    return std::isfinite(value.x) && std::isfinite(value.y) && std::isfinite(value.z);
}
}
