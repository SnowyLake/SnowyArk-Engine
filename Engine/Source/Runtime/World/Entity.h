#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <typeindex>
#include <utility>
#include <vector>

#include <entt/entity/component.hpp>
#include <entt/entity/entity.hpp>
#include <entt/entity/registry.hpp>

#include <Runtime/Core/Log.h>

namespace SnowyArk
{

class Scene;
struct Component;
struct ComponentInfo;
struct ScriptComponentInfo;
class ScriptComponent;
class ScriptContainer;
struct EntityInfo;
struct Transform;

/// Non-owning handle. The Scene must outlive every use, including IsValid; pending destruction remains valid until cleanup.
class Entity
{
    friend class Scene;
    friend class ScriptComponent;

private:
    entt::entity m_Handle = entt::null;
    Scene* m_Scene = nullptr;

public:
    Entity() = default;

private:
    Entity(entt::entity handle, Scene& scene);

public:
    /// Borrows the name until renaming, storage rearrangement or entity cleanup. Invalid handles throw.
    std::string_view GetName() const;

    /// Copies the name without structural changes. Rejects invalid/pending entities and a closing or faulted World.
    void SetName(std::string_view name);

    /// Every live entity owns a Transform. It cannot be removed or replaced through component storage APIs.
    Transform& GetTransform() const;

    /// Structural changes require an idle Scene or a queued structural-change callback.
    template <typename T, typename... Args>
    decltype(auto) AddComponent(Args&&... args)
    {
        ValidatePublicComponent<T>();
        auto& registry = GetRegistryForMutation();
        if (registry.all_of<T>(m_Handle))
        {
            Log::Fatal("Entity already has the requested component.");
        }
        if constexpr (std::is_base_of_v<Component, T>)
        {
            static_assert(std::is_move_constructible_v<T> && std::is_move_assignable_v<T>, "Component-derived data must support move construction and assignment for EnTT storage.");
            auto& component = registry.emplace<T>(m_Handle, std::forward<Args>(args)...);
            BindComponent(component);
            return component;
        }
        else
        {
            return registry.emplace<T>(m_Handle, std::forward<Args>(args)...);
        }
    }

    /// Component references may expire on removal, sorting or storage rearrangement. Reacquire them after structural changes.
    template <typename T>
    T& GetComponent() const
    {
        if (auto* component = TryGetComponent<T>())
        {
            return *component;
        }
        Log::Fatal("Entity or requested component is unavailable.");
    }

    template <typename T>
    T* TryGetComponent() const
    {
        ValidatePublicComponent<T>();
        static_assert(entt::component_traits<std::remove_cv_t<T>>::page_size != 0, "Tags have no instance; use AddComponent, HasComponent or RemoveComponent.");
        return IsValid() ? GetRegistryForRead().try_get<T>(m_Handle) : nullptr;
    }

    template <typename T>
    bool HasComponent() const
    {
        ValidatePublicComponent<T>();
        return IsValid() && GetRegistryForRead().all_of<T>(m_Handle);
    }

    template <typename T>
    void RemoveComponent()
    {
        ValidatePublicComponent<T>();
        if constexpr (std::is_same_v<std::remove_cv_t<T>, Transform>)
        {
            Log::Fatal("Every entity requires a Transform; it cannot be removed.");
        }
        else
        {
            GetRegistryForMutation().remove<T>(m_Handle);
        }
    }

    /// One instance per exact concrete type. Immediately queryable, but additions during Update begin their lifecycle next frame.
    /// The returned reference survives container growth, but not script/entity cleanup or Scene shutdown.
    template <typename T, typename... Args>
    T& AddScript(Args&&... args)
    {
        static_assert(std::is_base_of_v<ScriptComponent, T>, "T must derive from ScriptComponent.");
        auto instance = std::make_unique<T>(std::forward<Args>(args)...);
        auto& result = *instance;
        AddScriptInstance(std::move(instance), typeid(T));
        return result;
    }

    /// Exact-type lookup; scripts pending destruction are hidden.
    template <typename T>
    T* GetScript() const
    {
        static_assert(std::is_base_of_v<ScriptComponent, T>, "T must derive from ScriptComponent.");
        return static_cast<T*>(FindScript(typeid(T)));
    }

    template <typename T>
    bool HasScript() const
    {
        return GetScript<T>() != nullptr;
    }

    template <typename T>
    void RemoveScript()
    {
        static_assert(std::is_base_of_v<ScriptComponent, T>, "T must derive from ScriptComponent.");
        RemoveScriptInstance(typeid(T));
    }

    void SetActive(bool active);
    bool IsActiveSelf() const;

    /// True only when this entity and every ancestor are active and not pending destruction.
    bool IsActiveInHierarchy() const;
    bool IsValid() const;
    bool IsDestroyRequested() const;

    entt::entity GetHandle() const
    {
        return m_Handle;
    }

    Scene* GetScene() const
    {
        return m_Scene;
    }

    bool operator==(const Entity&) const = default;

private:
    entt::registry& GetRegistryForRead() const;
    entt::registry& GetRegistryForMutation() const;
    void BindComponent(Component& component) const;
    void AddScriptInstance(std::unique_ptr<ScriptComponent> instance, std::type_index type);
    ScriptComponent* FindScript(std::type_index type) const;
    void RemoveScriptInstance(std::type_index type);

    template <typename T>
    static void ValidatePublicComponent()
    {
        static_assert(!std::is_base_of_v<ScriptComponent, T>, "Use the script API for ScriptComponent.");
        static_assert(!std::is_same_v<std::remove_cv_t<T>, ComponentInfo> && !std::is_same_v<std::remove_cv_t<T>, ScriptComponentInfo>, "Component metadata is internal.");
        static_assert(!std::is_same_v<std::remove_cv_t<T>, EntityInfo> && !std::is_same_v<std::remove_cv_t<T>, ScriptContainer>, "Scene owns internal components.");
    }
};

/// Scene-owned entity properties; accessed through Entity's property API.
struct EntityInfo
{
    friend class Entity;
    friend class Scene;
    friend class ScriptSystem;

private:
    std::string m_Name;
    // Reserved metadata; no tag lookup or layer filtering is implemented yet.
    std::string m_Tag;
    uint32_t m_LayerMask = 1u;
    bool m_ActiveSelf = true;
    bool m_DestroyRequested = false;
    Entity m_Parent;
    std::vector<Entity> m_Children;
};

}
