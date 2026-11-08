#include <Runtime/Transform/TransformSystem.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <Runtime/Transform/Transform.h>
#include <Runtime/World/Scene.h>

namespace SnowyArk
{

void TransformSystem::Update(Scene& scene)
{
    auto view = scene.GetRegistry().view<Transform>();
    for (const auto handle : view)
    {
        auto& transform = view.get<Transform>(handle);
        if (transform.GetParent() == Entity {})
        {
            UpdateSubtree(transform);
        }
    }
}

void TransformSystem::Invalidate(Transform& transform)
{
    if (transform.m_Dirty)
    {
        return;
    }
    transform.m_Dirty = true;
    for (size_t index = 0; index < transform.GetChildCount(); ++index)
    {
        Invalidate(transform.GetChild(index).GetTransform());
    }
}

void TransformSystem::UpdateCache(const Transform& transform)
{
    if (!transform.m_Dirty)
    {
        return;
    }

    const auto parent = transform.GetParent();
    const auto local = glm::translate(glm::mat4(1.0f), transform.m_LocalPosition) * glm::mat4_cast(transform.m_LocalRotation) * glm::scale(glm::mat4(1.0f), transform.m_LocalScale);
    if (parent == Entity {})
    {
        transform.m_LocalToWorld = local;
        transform.m_WorldRotation = transform.m_LocalRotation;
    }
    else
    {
        const auto& parentTransform = parent.GetTransform();
        UpdateCache(parentTransform);
        transform.m_LocalToWorld = parentTransform.m_LocalToWorld * local;
        transform.m_WorldRotation = glm::normalize(parentTransform.m_WorldRotation * transform.m_LocalRotation);
    }
    transform.m_Dirty = false;
}

void TransformSystem::UpdateSubtree(Transform& transform)
{
    UpdateCache(transform);
    for (size_t index = 0; index < transform.GetChildCount(); ++index)
    {
        UpdateSubtree(transform.GetChild(index).GetTransform());
    }
}

}
