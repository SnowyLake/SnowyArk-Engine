#pragma once

namespace SnowyArk
{

class Scene;
struct Transform;
class World;

class TransformSystem
{
    friend class Scene;
    friend struct Transform;
    friend class World;

private:
    static void Update(Scene& scene);
    static void Invalidate(Transform& transform);
    static void UpdateCache(const Transform& transform);
    static void UpdateSubtree(Transform& transform);
};

}
