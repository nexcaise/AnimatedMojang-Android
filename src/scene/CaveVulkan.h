#pragma once
// Vulkan renderer for the cave (the 3D part of the intro).
//
// Minecraft owns the window surface and presents through EGL/OpenGL ES, and a window can only be
// connected to one graphics API, so this class never presents. It renders the cave offscreen into an
// AHardwareBuffer; CaveGlesRenderer imports that buffer as an EGLImage and composites it into the game's
// frame. Anything that does not work on the device (no Vulkan, no AHardwareBuffer interop, device lost)
// is reported through `reason` / `error` and the caller falls back to its OpenGL ES cave pass.
//
// Threading: every call comes from the GL render thread. No logging here; failures are returned as text.
#include "scene/CaveMeshBuilder.h"
#include "scene/ImageDecode.h"

#include <glm/glm.hpp>

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

struct AHardwareBuffer;

namespace animated_mojang::scene {

class CaveVulkan {
public:
    CaveVulkan();
    ~CaveVulkan();
    CaveVulkan(CaveVulkan const&) = delete;
    CaveVulkan& operator=(CaveVulkan const&) = delete;

    // Creates instance, device, pipelines and uploads the mesh and the atlas. On failure everything is
    // released again and `reason` says why Vulkan cannot be used on this device.
    bool initialize(CaveMeshCpu const& mesh, Rgba8Image const& atlas, std::string& reason);

    // Renders one frame into the shared target (recreated when the size changes) and waits until the GPU
    // has finished, so the OpenGL side can sample it right away. `mvp` must use OpenGL clip conventions
    // (as glm::perspective produces); the conversion to Vulkan happens in the shader pipeline setup.
    // `particles` is a triangle list in the cave vertex format (rgb = gray, a = opacity) drawn last, alpha blended and
    // without depth test; at most kMaxParticleVertices are used.
    static constexpr std::size_t kMaxParticleVertices = 8192;
    bool render(int width, int height, glm::mat4 const& mvp, float lavaOffsetV, std::span<const CaveGpuVertex> particles,
                std::string& error);

    // RGBA8 premultiplied-alpha image of the last render(); row 0 is the top of the picture.
    // Changes (together with targetGeneration()) whenever the target is recreated.
    AHardwareBuffer* sharedBuffer() const;
    std::uint64_t targetGeneration() const;

    std::string const& deviceName() const;
    bool valid() const;
    void shutdown();

#ifdef AM_VK_HOST_TEST
    // Test builds render into a plain image and read it back instead of using an AHardwareBuffer.
    bool readLastFrame(std::vector<std::uint8_t>& rgba, int& width, int& height) const;
#endif

private:
    struct Impl;
    std::unique_ptr<Impl> mImpl;
};

} // namespace animated_mojang::scene
