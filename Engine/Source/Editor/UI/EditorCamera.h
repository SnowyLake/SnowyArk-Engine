#pragma once

#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include <Runtime/Rendering/RenderView.h>

namespace SnowyArk
{
class EditorCamera
{
    friend class TestRunner;

private:
    glm::vec3 m_Pivot { 0.0f };
    float m_Distance = 3.464101615f;
    float m_Yaw = 0.785398163f;
    float m_Pitch = 0.615479709f;

public:
    RenderView GetRenderView(Extent2D extent) const;
    void Orbit(glm::vec2 mouseDelta);
    void Pan(glm::vec2 mouseDelta, float viewportHeight);
    void Zoom(float wheelSteps);

private:
    glm::vec3 GetOffsetDirection() const;
};
}
