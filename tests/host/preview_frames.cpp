// Developer tool (not part of run.sh): renders the opening backdrop, the Mojang intro overlay and the particles through
// the real renderer into /tmp/preview/*.ppm so they can be looked at. AM_ROOT = project root.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

#include "animation/MojangIntro.h"
#include "mod/MyMod.h"
#include "scene/CaveCamera.h"
#include "scene/CaveGlesRenderer.h"
#include "scene/CaveParticles.h"

namespace my_mod { MyMod& MyMod::getInstance() { static MyMod m; return m; } }
using namespace animated_mojang;
using namespace animated_mojang::scene;

int main() {
    const int W = 960, H = 540;
    auto gp = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay d = gp(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    eglInitialize(d, nullptr, nullptr);
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                   EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig cfg; EGLint n;
    eglChooseConfig(d, ca, &cfg, 1, &n);
    EGLint pb[] = {EGL_WIDTH, W, EGL_HEIGHT, H, EGL_NONE}, cx[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLSurface s = eglCreatePbufferSurface(d, cfg, pb);
    EGLContext c = eglCreateContext(d, cfg, EGL_NO_CONTEXT, cx);
    eglMakeCurrent(d, s, s, c);

    CaveGlesRenderer r;
    r.setPreferVulkan(false);
    r.configure(true, false);
    r.beginLoad(std::getenv("AM_ROOT"));
    while (!r.prepare()) std::this_thread::sleep_for(std::chrono::milliseconds(2));

    CaveParticles sim;
    sim.load(std::filesystem::path(std::getenv("AM_ROOT")) / "resources/data/normal_cave.particles");

    auto shot = [&](char const* name, CaveGlesRenderer::FrameParams p) {
        glViewport(0, 0, W, H);
        glClearColor(.03f, .03f, .05f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        r.drawFrame(p);
        glFinish();
        std::vector<unsigned char> px(size_t(W) * H * 4);
        glReadPixels(0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        char path[96];
        std::snprintf(path, sizeof(path), "/tmp/preview/%s.ppm", name);
        FILE* f = std::fopen(path, "wb");
        std::fprintf(f, "P6\n%d %d\n255\n", W, H);
        for (int y = H - 1; y >= 0; --y)
            for (int x = 0; x < W; ++x) std::fwrite(&px[(size_t(y) * W + x) * 4], 1, 3, f);
        std::fclose(f);
    };
    auto base = [&](CavePose pose, double motion) {
        CaveGlesRenderer::FrameParams p;
        p.width = W; p.height = H; p.timeMs = 900; p.view = caveView(pose, motion);
        return p;
    };

    // 1. loading picture hanging in front of the cave at the start of the flight
    { auto p = base(caveOpeningStart, 0); p.backdrop = CaveGlesRenderer::FrameParams::Backdrop::Loading; p.backdropAlpha = 1; shot("1_loading_backdrop", p); }
    // 2. the Mojang intro: dark overlay over the loading picture, logo frame 40 and the STUDIOS text
    { auto p = base(caveOpeningStart, 0); p.backdrop = CaveGlesRenderer::FrameParams::Backdrop::Loading; p.backdropAlpha = 1;
      p.intro = {true, 1.f, 1.f, 1.f, 78}; shot("2_intro_final_frame", p); }
    { auto p = base(caveOpeningStart, 0); p.backdrop = CaveGlesRenderer::FrameParams::Backdrop::Loading; p.backdropAlpha = 1;
      p.intro = {true, 1.f, 1.f, 0.f, 30}; shot("3_intro_mid_frame", p); }
    // 3. the finished card, half faded, mid flight
    { auto p = base(caveOpeningStart, 700); p.backdrop = CaveGlesRenderer::FrameParams::Backdrop::Card; p.backdropAlpha = 0.6f; shot("4_card_dive", p); }
    // 4. the cave with flames and smoke
    {
        auto p = base(caveTitle, 5000);
        std::vector<CaveGpuVertex> v;
        const glm::vec3 eye{glm::inverse(p.view)[3]};
        for (double t = 1000; t < 6000; t += 50) sim.update(t, eye);
        sim.build(p.view, v);
        p.particles = v;
        shot("5_cave_with_particles", p);
        p.particles = {};
        shot("5b_cave_without_particles", p);
        std::printf("particle vertices: %zu\n", v.size());
    }
    return 0;
}
