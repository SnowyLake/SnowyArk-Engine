#pragma once

#include <filesystem>
#include <string>

#include <glm/gtc/quaternion.hpp>
#include <glm/vec3.hpp>

#include <Editor/UI/EditorConsole.h>
#include <Editor/UI/SceneViewport.h>
#include <Runtime/GAL/GraphicsTypes.h>
#include <Runtime/World/Entity.h>

struct ImGuiContext;
struct ImTextureData;

namespace SnowyArk
{
class Scene;

class SceneEditor
{
    friend class TestRunner;

private:
    Entity m_Selected;
    std::string m_Name;
    glm::vec3 m_RotationDegrees { 0.0f };
    glm::quat m_ObservedRotation { 1.0f, 0.0f, 0.0f, 0.0f };
    bool m_NameEditing = false;
    bool m_RotationEditing = false;
    EditorConsole m_Console;
    SceneViewport m_Viewport;
    ImGuiContext* m_Context = nullptr;
    std::filesystem::path m_LayoutPath;
    bool m_ShowHierarchy = true;
    bool m_ShowScene = true;
    bool m_ShowInspector = true;
    bool m_ShowConsole = true;
    bool m_ResetLayout = false;
    bool m_CloseRequested = false;

public:
    SceneEditor();
    SceneEditor(const SceneEditor&) = delete;
    SceneEditor& operator=(const SceneEditor&) = delete;
    ~SceneEditor();

    void LoadLayout(const std::filesystem::path& path);
    void SaveLayout();
    /// Draw before World::Update. Returns the Scene content rectangle in framebuffer pixels, including an explicit empty region.
    Rect2D Draw(Scene& scene, ImTextureData* sceneTexture = nullptr);
    const RenderView& GetRenderView() const;

    /// Clear before replacing or destroying the borrowed Scene.
    void ClearSelection();
    bool IsCloseRequested() const;

private:
    void DrawMenuBar();
    void Select(Entity entity);
    void DrawHierarchy(Scene& scene);
    void DrawInspector();

    template <typename T, typename UIFunction>
    static bool DrawComponent(const char* name, Entity entity, UIFunction drawFields);

    template <typename T>
    bool DrawAddComponentEntry(const char* name);

    static bool DrawVector3(const char* label, glm::vec3& value, float speed, float resetValue = 0.0f);
    static bool IsFinite(const glm::vec3& value);
};
}
