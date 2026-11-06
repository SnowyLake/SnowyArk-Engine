#include <Editor/UI/SceneViewport.h>

#include <algorithm>
#include <cmath>

#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <imgui.h>

// ImGuizmo requires ImGui types to be declared first.
#include <ImGuizmo.h>

#include <Runtime/Transform/Transform.h>

namespace SnowyArk
{
Rect2D SceneViewport::Draw(const Entity selected, ImTextureData* sceneTexture)
{
    // ImGuizmo 1.10 skips rotation/scale release handling when the pointer leaves its window.
    if (m_GizmoEntity != selected || (ImGuizmo::IsUsing() && !ImGui::IsMouseDown(ImGuiMouseButton_Left)))
    {
        ImGuizmo::Enable(false);
        m_GizmoEntity = selected;
    }
    DrawToolbar();
    const auto position = ImGui::GetCursorScreenPos();
    const auto size = ImGui::GetContentRegionAvail();
    const auto scale = ImGui::GetIO().DisplayFramebufferScale;
    const auto origin = ImGui::GetMainViewport()->Pos;
    const float left = std::ceil((position.x - origin.x) * scale.x);
    const float top = std::ceil((position.y - origin.y) * scale.y);
    const float right = std::floor((position.x + std::max(size.x, 0.0f) - origin.x) * scale.x);
    const float bottom = std::floor((position.y + std::max(size.y, 0.0f) - origin.y) * scale.y);
    if (right <= left || bottom <= top)
    {
        CancelInteraction();
        return {};
    }
    const Rect2D rect { static_cast<int32_t>(left), static_cast<int32_t>(top), static_cast<uint32_t>(right - left), static_cast<uint32_t>(bottom - top) };
    const ImVec2 imagePosition(origin.x + left / scale.x, origin.y + top / scale.y);
    const ImVec2 imageSize(static_cast<float>(rect.width) / scale.x, static_cast<float>(rect.height) / scale.y);
    ImGui::SetCursorScreenPos(imagePosition);
    if (sceneTexture != nullptr)
    {
        ImGui::Image(sceneTexture->GetTexRef(), imageSize);
    }
    else
    {
        ImGui::Dummy(imageSize);
    }
    const bool hovered = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(imagePosition, ImVec2(imagePosition.x + imageSize.x, imagePosition.y + imageSize.y));
    Navigate(hovered, imageSize.y);
    m_RenderView = m_Camera.GetRenderView({ rect.width, rect.height });
    if (selected.GetHandle() != entt::null)
    {
        if (auto* transform = selected.TryGetComponent<Transform>())
        {
            DrawGizmo(*transform, hovered, imagePosition.x, imagePosition.y, imageSize.x, imageSize.y);
            return rect;
        }
    }
    ImGuizmo::Enable(false);
    return rect;
}

const RenderView& SceneViewport::GetRenderView() const
{
    return m_RenderView;
}

void SceneViewport::CancelInteraction()
{
    m_NavigationButton = -1;
    ImGuizmo::Enable(false);
}

void SceneViewport::DrawToolbar()
{
    const auto& io = ImGui::GetIO();
    const bool shortcuts = ImGui::IsWindowFocused() && !io.WantTextInput && !ImGui::IsAnyItemActive() && !io.KeyAlt && !io.KeyCtrl && !io.KeySuper &&
                           !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) && !ImGuizmo::IsUsing() && m_NavigationButton < 0;
    constexpr const char* labels[] { "Q Select", "W Move", "E Rotate", "R Scale" };
    constexpr ImGuiKey keys[] { ImGuiKey_Q, ImGuiKey_W, ImGuiKey_E, ImGuiKey_R };
    ImGui::BeginDisabled(ImGuizmo::IsUsing() || m_NavigationButton >= 0);
    for (int index = 0; index < 4; ++index)
    {
        if (index != 0)
        {
            ImGui::SameLine();
        }
        const auto operation = static_cast<Operation>(index);
        if (ImGui::RadioButton(labels[index], m_Operation == operation) || (shortcuts && ImGui::IsKeyPressed(keys[index], false)))
        {
            m_Operation = operation;
        }
    }
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Local axes. Ctrl: move 0.5, rotate 45 degrees, scale 0.5.\nAlt + left: orbit; middle: pan; Alt + right / wheel: zoom.");
    }
}

void SceneViewport::Navigate(const bool hovered, const float height)
{
    const auto& io = ImGui::GetIO();
    const bool blocked = io.AppFocusLost || io.WantTextInput || (ImGui::IsAnyItemActive() && m_NavigationButton < 0) || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
    if (blocked || !ImGui::IsWindowFocused() || (m_NavigationButton >= 0 && !ImGui::IsMouseDown(m_NavigationButton)))
    {
        m_NavigationButton = -1;
    }
    if (blocked || ImGuizmo::IsUsing())
    {
        return;
    }
    if (hovered && m_NavigationButton < 0)
    {
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle))
        {
            m_NavigationButton = ImGuiMouseButton_Middle;
        }
        else if (io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            m_NavigationButton = ImGuiMouseButton_Left;
        }
        else if (io.KeyAlt && ImGui::IsMouseClicked(ImGuiMouseButton_Right))
        {
            m_NavigationButton = ImGuiMouseButton_Right;
        }
        if (m_NavigationButton >= 0)
        {
            ImGui::SetWindowFocus();
            return;
        }
        if (io.MouseWheel != 0.0f)
        {
            m_Camera.Zoom(io.MouseWheel);
        }
    }
    const glm::vec2 delta(io.MouseDelta.x, io.MouseDelta.y);
    switch (m_NavigationButton)
    {
    case ImGuiMouseButton_Left:
        m_Camera.Orbit(delta);
        break;
    case ImGuiMouseButton_Middle:
        m_Camera.Pan(delta, height);
        break;
    case ImGuiMouseButton_Right:
        m_Camera.Zoom(-delta.y * 0.1f);
        break;
    }
}

void SceneViewport::DrawGizmo(Transform& transform, const bool hovered, const float x, const float y, const float width, const float height)
{
    const auto& io = ImGui::GetIO();
    if (m_Operation == Operation::Select || io.AppFocusLost || io.KeyAlt || m_NavigationButton >= 0 || io.WantTextInput || (ImGui::IsAnyItemActive() && !ImGuizmo::IsUsing()) ||
        ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
    {
        ImGuizmo::Enable(false);
        return;
    }
    if (m_Operation == Operation::Scale && (transform.scale.x == 0.0f || transform.scale.y == 0.0f || transform.scale.z == 0.0f))
    {
        ImGuizmo::Enable(false);
        ImGui::GetWindowDrawList()->AddText(ImVec2(x + 8.0f, y + 8.0f), ImGui::GetColorU32(ImGuiCol_Text), "Set zero scale axes in Inspector before using Scale.");
        return;
    }
    // Use a nonsingular rotation basis; translation/rotation never decompose or overwrite signed scale.
    auto matrix = glm::translate(glm::mat4(1.0f), transform.position) * glm::mat4_cast(transform.rotation);
    if (m_Operation == Operation::Scale)
    {
        matrix = glm::scale(matrix, glm::abs(transform.scale));
    }
    const auto operation = m_Operation == Operation::Translate ? ImGuizmo::TRANSLATE : (m_Operation == Operation::Rotate ? ImGuizmo::ROTATE : ImGuizmo::SCALE);
    const float snapValue = m_Operation == Operation::Rotate ? 45.0f : 0.5f;
    const float snap[] { snapValue, snapValue, snapValue };
    ImGuizmo::Enable(hovered || ImGuizmo::IsUsing());
    ImGuizmo::SetOrthographic(false);
    ImGuizmo::SetDrawlist();
    ImGuizmo::SetRect(x, y, width, height);
    ImGui::GetWindowDrawList()->PushClipRect(ImVec2(x, y), ImVec2(x + width, y + height), true);
    if (ImGuizmo::Manipulate(glm::value_ptr(m_RenderView.view), glm::value_ptr(m_RenderView.projection), operation, ImGuizmo::LOCAL, glm::value_ptr(matrix), nullptr, io.KeyCtrl ? snap : nullptr))
    {
        ApplyGizmo(transform, m_Operation, matrix);
    }
    ImGui::GetWindowDrawList()->PopClipRect();
}

bool SceneViewport::ApplyGizmo(Transform& transform, const Operation operation, const glm::mat4& matrix)
{
    for (int column = 0; column < 4; ++column)
    {
        for (int row = 0; row < 4; ++row)
        {
            if (!std::isfinite(matrix[column][row]))
                return false;
        }
    }
    switch (operation)
    {
    case Operation::Translate:
        transform.position = glm::vec3(matrix[3]);
        break;
    case Operation::Rotate:
    {
        auto rotation = glm::quat_cast(glm::mat3(matrix));
        if (!std::isfinite(glm::dot(rotation, rotation)) || glm::dot(rotation, rotation) <= 0.0f)
            return false;
        rotation = glm::normalize(rotation);
        transform.rotation = glm::dot(rotation, transform.rotation) < 0.0f ? -rotation : rotation;
        break;
    }
    case Operation::Scale:
    {
        glm::vec3 scale;
        for (int axis = 0; axis < 3; ++axis)
        {
            scale[axis] = std::copysign(glm::length(glm::vec3(matrix[axis])), transform.scale[axis]);
            if (!std::isfinite(scale[axis]))
                return false;
        }
        transform.scale = scale;
        break;
    }
    case Operation::Select:
        return false;
    }
    transform.dirty = true;
    return true;
}
}
