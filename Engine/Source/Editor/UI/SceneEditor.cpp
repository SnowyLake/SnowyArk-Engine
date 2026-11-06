#include <Editor/UI/SceneEditor.h>

#include <algorithm>
#include <cmath>
#include <cstdint>

#include <imgui.h>
#include <imgui_stdlib.h>

#include <Runtime/Core/Log.h>
#include <Runtime/Rendering/MeshRenderer.h>
#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>

// Component and hierarchy menus adapted from Hazel (Apache-2.0), with SnowyArk lifecycle and ImGui 1.92 changes.
// See Engine/ThirdParty/Hazel/NOTICE.txt and LICENSE.txt for provenance and license terms.

namespace SnowyArk
{
Rect2D SceneEditor::Draw(Scene& scene)
{
    if (!scene.IsValid(m_Selected) || m_Selected.IsDestroyRequested())
    {
        ClearSelection();
    }
    if (ImGui::GetIO().DisplaySize.x <= 0.0f || ImGui::GetIO().DisplaySize.y <= 0.0f)
    {
        return {};
    }

    const auto* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    const bool visible = ImGui::Begin("SceneEditor", nullptr,
                                      ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                                          ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_MenuBar);
    ImGui::PopStyleVar();
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 4.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(4.0f, 4.0f));
    if (visible)
    {
        DrawMenuBar();
    }
    Rect2D sceneRect;
    if (visible &&
        ImGui::BeginTable("Panels", 3, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoSavedSettings, ImGui::GetContentRegionAvail()))
    {
        ImGui::TableSetupColumn("Hierarchy", ImGuiTableColumnFlags_WidthFixed, 220.0f);
        ImGui::TableSetupColumn("Scene", ImGuiTableColumnFlags_WidthStretch, 1.0f);
        ImGui::TableSetupColumn("Inspector", ImGuiTableColumnFlags_WidthFixed, 320.0f);
        ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, ImGui::GetStyleColorVec4(ImGuiCol_TitleBg));
        ImGui::TableHeadersRow();
        ImGui::PopStyleColor();
        ImGui::TableNextColumn();
        // Child panes use the theme's window background while the Scene content stays transparent.
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImGui::GetStyleColorVec4(ImGuiCol_WindowBg));
        if (ImGui::BeginChild("Hierarchy", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AlwaysUseWindowPadding))
        {
            DrawHierarchy(scene);
        }
        ImGui::EndChild();

        ImGui::TableNextColumn();
        const float availableHeight = std::max(1.0f, ImGui::GetContentRegionAvail().y);
        const float consoleHeight = std::clamp(m_ConsoleHeight, 60.0f, std::max(60.0f, availableHeight - 80.0f));
        const float sceneHeight = m_ShowConsole ? std::max(1.0f, availableHeight - consoleHeight - 5.0f) : availableHeight;
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(4.0f, 0.0f));
        if (ImGui::BeginChild("Scene", ImVec2(0.0f, sceneHeight), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
        {
            const auto position = ImGui::GetCursorScreenPos();
            const auto size = ImGui::GetContentRegionAvail();
            const auto scale = ImGui::GetIO().DisplayFramebufferScale;
            const auto left = static_cast<int32_t>(std::ceil((position.x - viewport->Pos.x) * scale.x));
            const auto top = static_cast<int32_t>(std::ceil((position.y - viewport->Pos.y) * scale.y));
            const auto right = static_cast<int32_t>(std::floor((position.x + std::max(size.x, 0.0f) - viewport->Pos.x) * scale.x));
            const auto bottom = static_cast<int32_t>(std::floor((position.y + std::max(size.y, 0.0f) - viewport->Pos.y) * scale.y));
            sceneRect = { left, top, static_cast<uint32_t>(std::max(right - left, 0)), static_cast<uint32_t>(std::max(bottom - top, 0)) };
        }
        ImGui::EndChild();
        if (m_ShowConsole)
        {
            ImGui::InvisibleButton("ConsoleSplitter", ImVec2(-1.0f, 5.0f));
            const bool dragging = ImGui::IsItemActive();
            const bool hovered = ImGui::IsItemHovered();
            if (dragging)
            {
                m_ConsoleHeight = std::clamp(consoleHeight - ImGui::GetIO().MouseDelta.y, 60.0f, std::max(60.0f, availableHeight - 80.0f));
            }
            if (hovered || dragging)
            {
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
            }
            ImGui::GetWindowDrawList()->AddRectFilled(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                                      ImGui::GetColorU32(dragging ? ImGuiCol_SeparatorActive : (hovered ? ImGuiCol_SeparatorHovered : ImGuiCol_Separator)));
        }
        ImGui::PopStyleVar();
        if (m_ShowConsole)
        {
            if (ImGui::BeginChild("Console", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_MenuBar))
            {
                if (ImGui::BeginMenuBar())
                {
                    ImGui::TextUnformatted("Console");
                    ImGui::EndMenuBar();
                }
                m_Console.Draw();
            }
            ImGui::EndChild();
        }

        ImGui::TableNextColumn();
        if (ImGui::BeginChild("Inspector", ImVec2(0.0f, 0.0f), ImGuiChildFlags_AlwaysUseWindowPadding))
        {
            DrawInspector();
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::EndTable();
    }
    ImGui::PopStyleVar(2);
    ImGui::End();
    return sceneRect;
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
    if (!ImGui::BeginMenuBar())
    {
        return;
    }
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
        ImGui::MenuItem("Console", nullptr, &m_ShowConsole);
        ImGui::EndMenu();
    }
    if (ImGui::BeginMenu("Help"))
    {
        ImGui::TextUnformatted("SnowyArk Engine");
        ImGui::EndMenu();
    }
    ImGui::EndMenuBar();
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
    if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !hoveredEntity)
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
