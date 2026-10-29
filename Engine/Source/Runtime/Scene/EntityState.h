#pragma once

namespace SnowyArk
{

/// Scene-owned state; user systems use Scene::IsActive to exclude inactive and pending entities.
class EntityState
{
    friend class Entity;
    friend class Scene;
    friend class ScriptSystem;

private:
    bool m_ActiveSelf = true;
    bool m_PendingDestroy = false;
};

}
