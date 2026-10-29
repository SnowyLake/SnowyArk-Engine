#pragma once

#include <cstdint>
#include <memory>
#include <span>

#include <Runtime/GAL/GraphicsTypes.h>

namespace SnowyArk
{

class GALBuffer;
class GALCommandBuffer;
class GALPipelineState;
class GALResourceSet;
class GALSampler;
class GALSwapChain;
class GALTexture;
class Window;
struct BufferDesc;
struct TextureDesc;
struct GraphicsPipelineDesc;
struct WindowNativeHandle;
struct UniformBufferBinding;
struct SamplerDesc;
struct SampledTextureBinding;

class GALDevice
{
public:
    GALDevice(const GALDevice&) = delete;
    GALDevice& operator=(const GALDevice&) = delete;
    virtual ~GALDevice() = default;

protected:
    GALDevice() = default;

public:
    /// Creates a graphics device for the requested backend. Returns null when the backend is unsupported.
    [[nodiscard]] static std::unique_ptr<GALDevice> Create(GraphicsBackend backend);

    /// Creates the instance, debug messenger, surface, and logical device. Returns false on recoverable failure; unrecoverable setup errors throw.
    [[nodiscard]] virtual bool Initialize(const WindowNativeHandle& nativeHandle, std::span<const char* const> instanceExtensions) = 0;

    /// Creates a swapchain for the given window. `window` must remain alive for the lifetime of the returned swapchain.
    virtual std::unique_ptr<GALSwapChain> CreateSwapChain(const Window& window) = 0;

    /// Creates a graphics pipeline. Shader code and all vertex/resource layout spans are borrowed only for this call.
    /// Invalid layouts or winding, missing shader code or entry names, and backend failures throw; shader/layout agreement remains the caller's responsibility.
    virtual std::unique_ptr<GALPipelineState> CreateGraphicsPipeline(const GraphicsPipelineDesc& desc) = 0;

    /// Creates a device-local Vertex/Index buffer with a synchronous upload, or a host-visible coherent Uniform buffer.
    /// Synchronous initialization API; may block on earlier GPU work. `desc.initialData` is borrowed only for this call.
    /// Empty Vertex/Index data returns null. Uniform size must be nonzero; optional initial data must fit and unwritten bytes start at zero.
    /// The buffer must be destroyed before this device, after any GPU use has finished.
    /// Invalid usage and backend failures throw. An upload failure requires application cleanup before any further rendering.
    virtual std::unique_ptr<GALBuffer> CreateBuffer(const BufferDesc& desc) = 0;

    /// Selects a supported depth-only attachment format, preferring D32Sfloat over D16Unorm. Stable for the initialized device.
    virtual Format GetDepthFormat() const = 0;

    /// Creates a single-mip, single-layer, single-sample 2D texture. Sampled RGBA8 sRGB/UNorm uploads synchronously for fragment reads.
    /// Empty ColorAttachment (optionally Sampled) and D32/D16 DepthAttachment allocate without GPU waits and start Undefined.
    /// Sampled uploads may block on earlier GPU work. Borrows initialData only for this call; invalid descriptions and backend failures throw.
    /// Destroy the texture after GPU completion and before this device. Upload failure requires application cleanup before further rendering.
    virtual std::unique_ptr<GALTexture> CreateTexture(const TextureDesc& desc) = 0;

    /// Creates reusable normalized-coordinate sampling state for single-mip 2D textures. Invalid descriptions throw.
    /// Anisotropy is clamped to hardware support; GetDesc reports the effective value. Destroy after GPU completion and before this device.
    virtual std::unique_ptr<GALSampler> CreateSampler(const SamplerDesc& desc) = 0;

    /// Creates immutable set 0 bindings matching every declared binding and type of `pipeline` exactly once.
    /// Requires same-device resources, nonzero in-range Uniform sizes and device-aligned offsets. Invalid descriptions throw.
    /// Pipeline, buffers, textures and samplers are borrowed until set destruction; destroy the set after GPU completion and before those objects/device.
    virtual std::unique_ptr<GALResourceSet> CreateResourceSet(const GALPipelineState& pipeline, std::span<const UniformBufferBinding> uniforms,
                                                              std::span<const SampledTextureBinding> textures = {}) = 0;

    /// Returns the fixed number of in-flight slots for allocating independently writable per-frame resources.
    virtual uint32_t GetFrameCount() const = 0;

    /// Acquires the next swapchain image and begins recording.
    /// Returns a borrowed command buffer valid until EndFrame, the next BeginFrame on this device, swapchain recreation, or Shutdown. Returns null when this frame must be skipped.
    /// May wait for the in-flight fence of the current frame slot.
    /// Abandoning recording after successful acquisition requires application cleanup before any further rendering.
    virtual GALCommandBuffer* BeginFrame(GALSwapChain& swapChain) = 0;

    /// Submits the recorded command buffer and presents the image.
    virtual void EndFrame(GALSwapChain& swapChain) = 0;

    /// Waits until submitted GPU work is idle. Throws on failure, including device lost.
    /// Replace shared resources between EndFrame and the next BeginFrame, releasing old sets before their borrowed resources.
    /// Does not submit or protect references in a currently recording command buffer.
    virtual void WaitIdle() = 0;

    /// Releases device-owned GPU objects without throwing. A failed cleanup wait is logged and remaining objects are still released.
    virtual void Shutdown() noexcept = 0;
};

}
