#pragma once
// The picture hung in front of the cave while the game loads and at the start of the opening flight (the loading
// screen picture, then the finished Mojang card). Ported from the Windows build's CaveOpeningBackdrop.h: a 16:9
// plane at a fixed distance in front of the opening camera, in cave coordinates, so the flight moves through it.
#include "scene/CaveCamera.h"
#include "scene/CaveMeshBuilder.h"

#include <array>
#include <cmath>

namespace animated_mojang::scene {

// The old 2-block distance made the 76-block camera retreat reduce the picture to a tiny tile almost immediately.
// The plane's size and distance are scaled together: identical initial framing, gradual perspective afterwards.
inline constexpr float caveOpeningBackdropDistance = 64.f;

// Two triangles; vertex colour is white, the alpha byte carries the opacity (particle-style shader).
inline std::array<CaveGpuVertex, 6> caveBackdropVertices(float viewportAspect, float opacity) {
    constexpr float imageAspect = 16.f / 9.f;
    const float h = caveOpeningBackdropDistance * std::tan(glm::radians(25.f)) * std::min(1.f, viewportAspect / imageAspect);
    const float w = h * imageAspect;
    const auto initialWorld = glm::inverse(caveView(caveOpeningStart, 0));
    constexpr std::array<glm::vec2, 4> corners{{{-1, 1}, {-1, -1}, {1, -1}, {1, 1}}};
    constexpr std::array<glm::vec2, 4> uv{{{0, 0}, {0, 1}, {1, 1}, {1, 0}}};
    constexpr std::array<int, 6> indices{{0, 1, 2, 0, 2, 3}};
    const auto alpha = static_cast<std::uint8_t>(std::lround(std::clamp(opacity, 0.f, 1.f) * 255.f));
    std::array<CaveGpuVertex, 6> vertices{};
    for (std::size_t i = 0; i < indices.size(); ++i) {
        const auto j = indices[i];
        const auto p = initialWorld * glm::vec4{corners[j].x * w, corners[j].y * h, -caveOpeningBackdropDistance, 1};
        vertices[i] = {p.x, p.y, p.z, 255, 255, 255, alpha, uv[j].x, uv[j].y};
    }
    return vertices;
}

} // namespace animated_mojang::scene
