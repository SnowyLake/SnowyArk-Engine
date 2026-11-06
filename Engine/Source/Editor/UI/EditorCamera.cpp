#include <Editor/UI/EditorCamera.h>

#include <algorithm>
#include <cmath>
#include <numbers>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>

#include <Runtime/Core/Log.h>

namespace SnowyArk
{
RenderView EditorCamera::GetRenderView(const Extent2D extent) const
{
    if (extent.width == 0 || extent.height == 0)
    {
        Log::Fatal("Editor camera requires a nonzero extent.");
    }
    const glm::vec3 direction(std::cos(m_Pitch) * std::cos(m_Yaw), std::cos(m_Pitch) * std::sin(m_Yaw), std::sin(m_Pitch));
    const float aspect = static_cast<float>(extent.width) / static_cast<float>(extent.height);
    RenderView result { glm::lookAtRH(m_Pivot + direction * m_Distance, m_Pivot, glm::vec3(0.0f, 0.0f, 1.0f)), glm::perspectiveRH_ZO(std::numbers::pi_v<float> / 4.0f, aspect, 0.01f, 10000.0f) };
    result.Validate();
    return result;
}

void EditorCamera::Orbit(const glm::vec2 mouseDelta)
{
    if (!std::isfinite(mouseDelta.x) || !std::isfinite(mouseDelta.y))
    {
        Log::Fatal("Editor camera requires finite orbit input.");
    }
    constexpr float pitchLimit = 89.0f * std::numbers::pi_v<float> / 180.0f;
    m_Yaw = std::remainder(m_Yaw - std::remainder(mouseDelta.x * 0.005f, 2.0f * std::numbers::pi_v<float>), 2.0f * std::numbers::pi_v<float>);
    m_Pitch = std::clamp(m_Pitch + mouseDelta.y * 0.005f, -pitchLimit, pitchLimit);
}

void EditorCamera::Pan(const glm::vec2 mouseDelta, const float viewportHeight)
{
    if (!std::isfinite(mouseDelta.x) || !std::isfinite(mouseDelta.y) || !std::isfinite(viewportHeight) || viewportHeight <= 0.0f)
    {
        Log::Fatal("Editor camera requires finite pan input and positive viewport height.");
    }
    const glm::vec3 direction(std::cos(m_Pitch) * std::cos(m_Yaw), std::cos(m_Pitch) * std::sin(m_Yaw), std::sin(m_Pitch));
    const glm::vec3 right = glm::normalize(glm::cross(-direction, glm::vec3(0.0f, 0.0f, 1.0f)));
    const glm::vec3 up = glm::cross(right, -direction);
    const float scale = m_Distance * 2.0f * std::tan(std::numbers::pi_v<float> / 8.0f) / viewportHeight;
    const glm::vec3 pivot = m_Pivot + (-right * mouseDelta.x + up * mouseDelta.y) * scale;
    if (!std::isfinite(pivot.x) || !std::isfinite(pivot.y) || !std::isfinite(pivot.z))
    {
        Log::Fatal("Editor camera pan exceeds finite coordinates.");
    }
    m_Pivot = pivot;
}

void EditorCamera::Zoom(const float wheelSteps)
{
    if (!std::isfinite(wheelSteps))
    {
        Log::Fatal("Editor camera requires finite zoom input.");
    }
    m_Distance = std::clamp(m_Distance * std::exp(-std::clamp(wheelSteps, -200.0f, 200.0f) * 0.1f), 0.1f, 1000.0f);
}

}
