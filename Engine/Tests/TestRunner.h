#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <stdexcept>

namespace SnowyArk
{

class GALDevice;
class GALBuffer;
class GALPipelineState;
class GALResourceSet;
enum class Format;
class GALSwapChain;
class GALTexture;
class GALSampler;
class ShaderLibrary;
class RenderPipeline;
class Window;
struct ShaderProbeDir
{
    std::filesystem::path directory;

    /// Deletes only this exclusively created probe directory under Shaders/.
    ~ShaderProbeDir();
};

struct GpuCleanupWait
{
    GALDevice& device;

    /// Drains submitted work before test resources unwind, including on failed checks.
    ~GpuCleanupWait();
};

class TestRunner
{
private:
    static int s_Failures;
    static int s_ProbeSerial;

public:
    /// Records a failed check without aborting the remaining tests.
    static void Require(bool condition, const char* name);

    /// Returns how many Require checks have failed.
    static int FailureCount();

    /// Writes `byteCount` zero bytes to `path`. Returns false when the file cannot be written.
    static bool WriteShaderFile(const std::filesystem::path& path, std::size_t byteCount);

    /// Creates a new directory under executable `Shaders/` that did not already exist.
    static bool CreateUniqueProbeDir(ShaderProbeDir& probe);

    /// Runs opt-in Vulkan checks through GAL, including uploads, invalid input, frame-slot reuse, and swapchain recreation.
    static void RunGpuChecks();

    static void RunUIChecks(Window& window, GALDevice& device, GALSwapChain& swapChain, RenderPipeline& renderPipeline);
    static void RunUIColorChecks(Window& window, GALDevice& device, GALSwapChain& swapChain, ShaderLibrary& shaders);
    static void RunSceneImageChecks(Window& window, GALDevice& device, GALSwapChain& swapChain, RenderPipeline& renderPipeline);

    /// Measures actual fragment visibility, including strict Less, disabled writes, and clearing on reuse.
    static void RunDepthChecks(GALDevice& device, GALSwapChain& swapChain, ShaderLibrary& shaders, const GALTexture& texture, const GALSampler& sampler);

    /// Checks the pass's column-major transform convention, camera, aspect ratio, and zero-to-one depth.
    static void RunTransformChecks();

    static void RunOffscreenChecks(GALDevice& device, GALSwapChain& swapChain, ShaderLibrary& shaders);
    static void RunDrawingStateChecks(GALDevice& device, GALSwapChain& swapChain, ShaderLibrary& shaders);
    static void RunResourceReplacementChecks(GALDevice& device, GALSwapChain& swapChain, ShaderLibrary& shaders);
    static void RunSceneRenderingChecks(GALDevice& device, GALSwapChain& swapChain, ShaderLibrary& shaders, RenderPipeline& renderPipeline);

    static void RunImageChecks();
    static void RunMeshChecks();
    static void RunSceneChecks();
    static void RunHierarchyChecks();
    static void RunMathChecks();
    static void RunSceneRenderChecks();
    static void RunSceneEditorChecks();
    static void RunEditorCameraChecks();
    static void RunSceneViewportChecks();
    static void RunLogChecks();
    static void RunLogHistoryChecks();
    static void ResizeTestWindow(Window& window, uint32_t width, uint32_t height);
    static void CheckValidationLayerModule();

    /// Checks that a rejected operation reports a runtime error instead of recording invalid GPU work.
    template <typename Operation>
    static void RequireThrows(Operation operation, const char* const name)
    {
        try
        {
            operation();
            Require(false, name);
        }
        catch (const std::runtime_error&)
        {
        }
    }

private:
    static std::unique_ptr<GALPipelineState> CreateColorProbePipeline(GALDevice& device, ShaderLibrary& shaders, Format colorFormat);
    static std::unique_ptr<GALResourceSet> CreateColorProbeResources(GALDevice& device, const GALPipelineState& pipeline, const GALBuffer& expected, const GALTexture& texture,
                                                                     const GALSampler& sampler);

    /// Releases the original GPU fixture before Application creates another swapchain for the same window.
    static void RunGpuResourceChecks(Window& window);
    static void RunApplicationUIChecks(Window& window);
};

}
