#pragma once

#include <Runtime/World/Component.h>

namespace SnowyArk
{

// shortcut: All marked entities share the built-in model, texture and material; add asset references when multiple assets are supported.
struct MeshRenderer : public Component
{
    MeshRenderer() = default;
};

}
