#include <Runtime/Rendering/RenderTransforms.h>

#include <cmath>

#include <Runtime/Core/Log.h>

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
    for (int column = 0; column < 4; ++column)
    {
        for (int row = 0; row < 4; ++row)
        {
            if (!std::isfinite(modelMatrix[column][row]))
            {
                Log::Fatal("Transforms require a finite model matrix.");
            }
        }
    }
    model = modelMatrix;
}
}
