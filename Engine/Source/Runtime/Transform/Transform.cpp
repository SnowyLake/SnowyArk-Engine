#include <Runtime/Transform/Transform.h>

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/matrix_transform.hpp>

#include <Runtime/Core/Log.h>
#include <Runtime/Core/Math.h>
#include <Runtime/Transform/TransformSystem.h>
#include <Runtime/World/Scene.h>

namespace SnowyArk
{

Transform::Transform(const Transform& other)
    : Component(other), m_LocalPosition(other.m_LocalPosition), m_LocalRotation(other.m_LocalRotation), m_LocalScale(other.m_LocalScale), m_LocalEulerHint(other.m_LocalEulerHint)
{
}

Transform& Transform::operator=(const Transform& other)
{
    if (this != &other)
    {
        m_LocalPosition = other.m_LocalPosition;
        m_LocalRotation = other.m_LocalRotation;
        m_LocalScale = other.m_LocalScale;
        m_LocalEulerHint = other.m_LocalEulerHint;
        TransformSystem::Invalidate(*this);
    }
    return *this;
}

glm::vec3 Transform::GetLocalPosition() const
{
    return m_LocalPosition;
}

void Transform::SetLocalPosition(const glm::vec3 position)
{
    if (!Math::IsFinite(position))
    {
        Log::Fatal("Transform position must be finite.");
    }
    m_LocalPosition = position;
    TransformSystem::Invalidate(*this);
}

glm::quat Transform::GetLocalRotation() const
{
    return m_LocalRotation;
}

void Transform::SetLocalRotation(const glm::quat rotation)
{
    m_LocalRotation = Math::NormalizeQuaternion(rotation);
    TransformSystem::Invalidate(*this);
}

glm::vec3 Transform::GetLocalEulerAngles() const
{
    return Math::QuaternionToEuler(m_LocalRotation);
}

void Transform::SetLocalEulerAngles(const glm::vec3 angles)
{
    SetLocalRotation(Math::EulerToQuaternion(angles));
    m_LocalEulerHint = angles;
}

glm::vec3 Transform::GetLocalEulerAnglesHint() const
{
    m_LocalEulerHint = Math::ClosestEulerAngles(m_LocalRotation, m_LocalEulerHint);
    return m_LocalEulerHint;
}

glm::vec3 Transform::GetLocalScale() const
{
    return m_LocalScale;
}

void Transform::SetLocalScale(const glm::vec3 scale)
{
    if (!Math::IsFinite(scale))
    {
        Log::Fatal("Transform scale must be finite.");
    }
    m_LocalScale = scale;
    TransformSystem::Invalidate(*this);
}

glm::vec3 Transform::GetWorldPosition() const
{
    return glm::vec3(GetLocalToWorld()[3]);
}

bool Transform::SetWorldPosition(const glm::vec3 position)
{
    if (!Math::IsFinite(position))
    {
        Log::Fatal("Transform position must be finite.");
    }
    const auto parent = GetParent();
    if (parent == Entity {})
    {
        SetLocalPosition(position);
        return true;
    }
    glm::mat4 inverse;
    if (!InvertMatrix(parent.GetTransform(), inverse))
    {
        return false;
    }
    const glm::vec3 localPosition = inverse * glm::vec4(position, 1.0f);
    if (!Math::IsFinite(localPosition))
    {
        return false;
    }
    SetLocalPosition(localPosition);
    return true;
}

glm::quat Transform::GetWorldRotation() const
{
    TransformSystem::UpdateCache(*this);
    return m_WorldRotation;
}

void Transform::SetWorldRotation(const glm::quat rotation)
{
    const auto normalized = Math::NormalizeQuaternion(rotation);
    const auto parent = GetParent();
    SetLocalRotation(parent == Entity {} ? normalized : glm::inverse(parent.GetTransform().GetWorldRotation()) * normalized);
}

glm::vec3 Transform::GetWorldEulerAngles() const
{
    return Math::QuaternionToEuler(GetWorldRotation());
}

void Transform::SetWorldEulerAngles(const glm::vec3 angles)
{
    SetWorldRotation(Math::EulerToQuaternion(angles));
}

const glm::mat4& Transform::GetLocalToWorld() const
{
    TransformSystem::UpdateCache(*this);
    return m_LocalToWorld;
}

Entity Transform::GetParent() const
{
    const auto entity = GetEntity();
    return entity.GetScene() == nullptr ? Entity {} : entity.GetScene()->GetParent(entity);
}

size_t Transform::GetChildCount() const
{
    const auto entity = GetEntity();
    return entity.GetScene() == nullptr ? 0 : entity.GetScene()->GetChildCount(entity);
}

Entity Transform::GetChild(const size_t index) const
{
    const auto entity = GetEntity();
    if (entity.GetScene() == nullptr)
    {
        Log::Fatal("Transform child index is out of range.");
    }
    return entity.GetScene()->GetChild(entity, index);
}

bool Transform::SetParent(const Entity parent, const TransformParentMode mode)
{
    const auto entity = GetEntity();
    if (entity.GetScene() == nullptr)
    {
        Log::Fatal("Cannot set the parent of a detached transform.");
    }
    return entity.GetScene()->SetParent(entity, parent, mode);
}

bool Transform::CalculateLocalForParent(const Entity newParent, glm::vec3& position, glm::quat& rotation, glm::vec3& scale) const
{
    const glm::mat4 world = GetLocalToWorld();
    const glm::quat worldRotation = GetWorldRotation();
    glm::mat4 parentWorld(1.0f);
    glm::mat4 inverse(1.0f);
    glm::quat parentRotation(1.0f, 0.0f, 0.0f, 0.0f);
    if (newParent != Entity {})
    {
        const auto& parentTransform = newParent.GetTransform();
        if (!InvertMatrix(parentTransform, inverse))
        {
            return false;
        }
        parentWorld = parentTransform.GetLocalToWorld();
        parentRotation = parentTransform.GetWorldRotation();
    }
    const glm::mat4 local = inverse * world;
    const glm::quat localRotation = glm::normalize(glm::inverse(parentRotation) * worldRotation);
    const glm::mat4 axes = glm::mat4_cast(localRotation);
    const glm::vec3 localPosition(local[3]);
    const glm::vec3 localScale(glm::dot(glm::vec3(axes[0]), glm::vec3(local[0])), glm::dot(glm::vec3(axes[1]), glm::vec3(local[1])), glm::dot(glm::vec3(axes[2]), glm::vec3(local[2])));
    if (!Math::IsFinite(localPosition) || !Math::IsFinite(localScale))
    {
        return false;
    }
    // WHY: A local TRS can preserve the world quaternion yet lose shear or change a reflection. KeepWorld requires the full world matrix to match as well.
    const glm::mat4 rebuilt = parentWorld * glm::translate(glm::mat4(1.0f), localPosition) * axes * glm::scale(glm::mat4(1.0f), localScale);
    for (int column = 0; column < 4; ++column)
    {
        const double magnitude = std::hypot(static_cast<double>(world[column][0]), static_cast<double>(world[column][1]), static_cast<double>(world[column][2]));
        const double difference = std::hypot(static_cast<double>(rebuilt[column][0]) - world[column][0], static_cast<double>(rebuilt[column][1]) - world[column][1],
                                             static_cast<double>(rebuilt[column][2]) - world[column][2]);
        if (!Math::IsFinite(magnitude) || !Math::IsFinite(difference) || difference > 1.0e-5 * std::max(1.0, magnitude))
        {
            return false;
        }
    }
    position = localPosition;
    rotation = localRotation;
    scale = localScale;
    return true;
}

bool Transform::InvertMatrix(const Transform& transform, glm::mat4& inverse)
{
    for (auto* current = &transform; current != nullptr;)
    {
        const auto localScale = current->m_LocalScale;
        if (localScale.x == 0.0f || localScale.y == 0.0f || localScale.z == 0.0f)
        {
            return false;
        }
        const auto parent = current->GetParent();
        current = parent == Entity {} ? nullptr : &parent.GetTransform();
    }
    const glm::dmat4 preciseMatrix(transform.GetLocalToWorld());
    const double determinant = glm::determinant(preciseMatrix);
    if (!Math::IsFinite(determinant) || determinant == 0.0)
    {
        return false;
    }
    inverse = glm::mat4(glm::inverse(preciseMatrix));
    return Math::IsFinite(inverse);
}

}
