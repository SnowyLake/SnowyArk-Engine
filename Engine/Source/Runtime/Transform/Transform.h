#pragma once

#include <glm/gtc/quaternion.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <Runtime/World/Component.h>

namespace SnowyArk
{

struct Transform : public Component
{
    glm::vec3 position { 0.0f };
    glm::quat rotation { 1.0f, 0.0f, 0.0f, 0.0f };
    glm::vec3 scale { 1.0f };
    /// Current after a successful non-closing World::Update; callbacks should read local TRS instead.
    glm::mat4 localToWorld { 1.0f };
    /// Set after changing local fields; TransformSystem rebuilds the matrix after deletion cleanup.
    bool dirty = true;

    Transform() = default;
};

}
