#include <Runtime/Scene/TransformSystem.h>

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <Runtime/Scene/Scene.h>
#include <Runtime/Scene/Transform.h>

namespace SnowyArk
{

void TransformSystem::Update(Scene& scene)
{
    auto view = scene.GetRegistry().view<Transform>();
    for (const auto handle : view)
    {
        auto& transform = view.get<Transform>(handle);
        if (transform.dirty)
        {
            transform.localToWorld = glm::translate(glm::mat4(1.0f), transform.position) * glm::mat4_cast(transform.rotation) * glm::scale(glm::mat4(1.0f), transform.scale);
            transform.dirty = false;
        }
    }
}

}
