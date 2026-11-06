#include <cmath>
#include <limits>

#include <TestRunner.h>
#include <glm/ext/matrix_transform.hpp>
#include <glm/vec4.hpp>

#include <Editor/UI/EditorCamera.h>
#include <Runtime/Rendering/RenderTransforms.h>

namespace SnowyArk
{
void TestRunner::RunEditorCameraChecks()
{
    EditorCamera camera;
    const auto initial = camera.GetRenderView({ 800, 400 });
    const auto expected = glm::lookAtRH(glm::vec3(2.0f), glm::vec3(0.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    bool initialMatches = true;
    for (int column = 0; column < 4; ++column)
    {
        for (int row = 0; row < 4; ++row)
        {
            initialMatches = initialMatches && std::abs(initial.view[column][row] - expected[column][row]) < 0.0001f;
        }
    }
    Require(initialMatches, "Editor camera starts at the default Z-up view");
    Require(std::abs(initial.projection[1][1] / initial.projection[0][0] - 2.0f) < 0.0001f, "Editor projection uses the viewport aspect without Y flip");
    const auto nearPoint = initial.projection * glm::vec4(0.0f, 0.0f, -0.01f, 1.0f);
    const auto farPoint = initial.projection * glm::vec4(0.0f, 0.0f, -10000.0f, 1.0f);
    Require(std::abs(nearPoint.z / nearPoint.w) < 0.0001f && std::abs(farPoint.z / farPoint.w - 1.0f) < 0.0001f, "Editor projection uses right-handed zero-to-one depth");

    camera.Orbit({ 100.0f, 50.0f });
    Require(camera.GetRenderView({ 800, 400 }).view != initial.view && camera.m_Yaw < 0.785398163f && camera.m_Pitch > 0.615479709f, "Orbit changes the view in the requested directions");
    camera = EditorCamera {};
    camera.Pan({ 100.0f, 50.0f }, 400.0f);
    Require(camera.GetRenderView({ 800, 400 }).view != initial.view && camera.m_Pivot.x > 0.0f && camera.m_Pivot.y < 0.0f && camera.m_Pivot.z > 0.0f,
            "Pan moves the focus with natural screen-space drag");
    camera = EditorCamera {};
    camera.Zoom(1.0f);
    Require(camera.m_Distance < 3.464101615f && camera.GetRenderView({ 800, 400 }).view != initial.view, "Positive zoom moves the camera closer");
    camera.Zoom(10000.0f);
    Require(camera.m_Distance == 0.1f, "Zoom clamps the minimum distance");
    camera.Zoom(-10000.0f);
    Require(camera.m_Distance == 1000.0f, "Zoom clamps the maximum distance");
    camera.Zoom(10000.0f);
    Require(camera.m_Distance == 0.1f, "Zoom reaches the minimum from the maximum distance");
    camera.Orbit({ 0.0f, 10000.0f });
    camera.GetRenderView({ 800, 400 }).Validate();
    camera.Orbit({ 0.0f, -10000.0f });
    camera.GetRenderView({ 800, 400 }).Validate();
    Require(std::abs(camera.m_Pitch) < 1.570796327f, "Pitch remains finite and avoids both Z-up poles");
    camera = EditorCamera {};
    Require(camera.GetRenderView({ 800, 400 }).view == initial.view, "Reset restores the initial view");

    RequireThrows([&] { camera.GetRenderView({ 0, 400 }); }, "Editor camera rejects zero width");
    RequireThrows([&] { camera.GetRenderView({ 400, 0 }); }, "Editor camera rejects zero height");
    const float invalid = std::numeric_limits<float>::quiet_NaN();
    RequireThrows([&] { camera.Orbit({ invalid, 0.0f }); }, "Orbit rejects non-finite input");
    RequireThrows([&] { camera.Pan({ 1.0f, 1.0f }, 0.0f); }, "Pan rejects zero viewport height");
    RequireThrows([&] { camera.Pan({ 1.0f, invalid }, 400.0f); }, "Pan rejects non-finite input");
    RequireThrows([&] { camera.Zoom(invalid); }, "Zoom rejects non-finite input");
    const auto transforms = RenderTransforms::CreateWithView(glm::mat4(1.0f), initial);
    Require(transforms.view == initial.view && transforms.projection == initial.projection, "Render transforms retain the supplied view and projection");
    auto invalidView = initial;
    invalidView.projection[0][0] = invalid;
    RequireThrows([&] { RenderTransforms::CreateWithView(glm::mat4(1.0f), invalidView); }, "Render transforms reject non-finite camera matrices");
}
}
