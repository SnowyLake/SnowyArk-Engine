#pragma once

#include <Editor/UI/EditorCamera.h>
#include <Runtime/GAL/GraphicsTypes.h>
#include <Runtime/World/Entity.h>

struct ImTextureData;

namespace SnowyArk
{
struct Transform;

class SceneViewport
{
    friend class TestRunner;

private:
    enum class Operation
    {
        Select,
        Translate,
        Rotate,
        Scale
    };
    EditorCamera m_Camera;
    RenderView m_RenderView;
    Operation m_Operation = Operation::Translate;
    int m_NavigationButton = -1;
    Entity m_GizmoEntity;
    bool m_TranslateFailed = false;

public:
    /// Selection must have been validated by the owning Scene for this frame. No component reference is retained.
    Rect2D Draw(Entity selected, ImTextureData* sceneTexture);
    const RenderView& GetRenderView() const;
    void CancelInteraction();

private:
    void DrawToolbar();
    void Navigate(bool hovered, float height);
    void DrawGizmo(Transform& transform, bool hovered, float x, float y, float width, float height);
    static bool ApplyGizmo(Transform& transform, Operation operation, const glm::mat4& matrix);
};
}
