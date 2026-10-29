#pragma once

namespace SnowyArk
{

class Scene;

class TransformSystem
{
    friend class World;

private:
    static void Update(Scene& scene);
};

}
