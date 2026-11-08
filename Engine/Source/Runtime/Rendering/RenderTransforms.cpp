#include <Runtime/Rendering/RenderTransforms.h>

#include <Runtime/Core/Log.h>
#include <Runtime/Core/Math.h>

namespace SnowyArk
{
RenderTransforms RenderTransforms::Create(const glm::mat4& model, const Extent2D extent)
{
    return CreateWithView(model, RenderView::CreateDefault(extent));
}

RenderTransforms RenderTransforms::CreateWithView(const glm::mat4& model, const RenderView& renderView)
{
    renderView.Validate();
    RenderTransforms transforms;
    transforms.SetModel(model);
    transforms.view = renderView.view;
    transforms.projection = renderView.projection;
    return transforms;
}

void RenderTransforms::SetModel(const glm::mat4& modelMatrix)
{
    if (!Math::IsFinite(modelMatrix))
    {
        Log::Fatal("Transforms require a finite model matrix.");
    }
    model = modelMatrix;
}
}
