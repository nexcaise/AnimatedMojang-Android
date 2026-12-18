// Host test for the Vulkan cave renderer. Runs CaveVulkan (lavapipe, AM_VK_HOST_TEST read-back mode) and the
// OpenGL ES cave pass (Mesa surfaceless EGL) on the same shipped cave, then compares the two images.
// What it proves: the Vulkan pipeline is valid (run with the Khronos validation layer), upright, uses the same
// camera/lava animation, and composites like the OpenGL ES pass. It cannot prove the AHardwareBuffer/EGLImage
// hand-off, which only exists on a device.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <glm/ext/matrix_clip_space.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>

#include "mod/MyMod.h"
#include "scene/CaveCamera.h"
#include "scene/CaveGlesRenderer.h"
#include "scene/CaveModel.h"
#include "scene/CaveParticles.h"
#include "scene/CaveVulkan.h"

namespace my_mod { MyMod& MyMod::getInstance() { static MyMod m; return m; } }
using namespace animated_mojang::scene;

#define CHECK(c, m) do { std::printf("%-70s %s\n", m, (c) ? "PASS" : "FAIL"); if (!(c)) ++fails; } while (0)

static const float kBg[3] = {0.03f, 0.03f, 0.05f};

static void writePpm(char const* path, std::vector<std::uint8_t> const& rgba, int w, int h) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return;
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (int i = 0; i < w * h; ++i) std::fwrite(&rgba[i * 4], 1, 3, f);
    std::fclose(f);
}

struct Diff { double mean = 0; double badFrac = 0; int maxDiff = 0; };
static Diff compare(std::vector<std::uint8_t> const& a, std::vector<std::uint8_t> const& b, int w, int h) {
    Diff d; long long sum = 0; long long bad = 0;
    for (int i = 0; i < w * h; ++i) {
        int worst = 0;
        for (int c = 0; c < 3; ++c) {
            int e = std::abs(int(a[i * 4 + c]) - int(b[i * 4 + c]));
            sum += e; worst = std::max(worst, e);
        }
        if (worst > 16) ++bad;
        d.maxDiff = std::max(d.maxDiff, worst);
    }
    d.mean = double(sum) / (3.0 * w * h);
    d.badFrac = double(bad) / (double(w) * h);
    return d;
}

int main() {
    int fails = 0;
    const char* rootEnv = std::getenv("AM_ROOT");
    std::filesystem::path root = rootEnv ? rootEnv : ".";

    // ---- shared CPU data, prepared exactly like CaveGlesRenderer::loadAll ----
    auto raw = loadCaveModel(root / "resources/data/normal_cave.mesh");
    std::string err;
    Rgba8Image atlas = decodeImageRgba(root / "resources/textures/animated_mojang/cave/atlas.png", &err);
    CaveMeshCpu mesh = buildCaveMesh(raw, &atlas);
    std::printf("mesh: %zu vertices, %u opaque + %u cutout indices\n", mesh.vertices.size(), mesh.opaqueIndexCount, mesh.cutoutIndexCount);

    CaveParticles particleSim;
    particleSim.load(root / "resources/data/normal_cave.particles");

    // ---- Vulkan ----
    CaveVulkan vk;
    std::string reason;
    const bool vkOk = vk.initialize(mesh, atlas, reason);
    if (!vkOk) std::printf("Vulkan init failed: %s\n", reason.c_str());
    // A host with the Vulkan loader but no driver (typical CI runner) cannot run this test: skip, do not fail.
    // Any other init failure on a host that does have a device is a real bug and still fails.
    if (!vkOk && (reason.find("libvulkan") != std::string::npos || reason.find("no Vulkan physical device") != std::string::npos
                  || reason.find("vkCreateInstance failed") != std::string::npos)) {
        std::printf("SKIPPED: no usable Vulkan driver on this host (%s)\n", reason.c_str());
        return 0;
    }
    CHECK(vkOk, "Vulkan initializes (instance, device, pipelines, mesh+atlas upload)");
    if (!vkOk) return 1;
    std::printf("Vulkan device: %s\n", vk.deviceName().c_str());

    // ---- OpenGL ES reference ----
    auto gp = (PFNEGLGETPLATFORMDISPLAYEXTPROC)eglGetProcAddress("eglGetPlatformDisplayEXT");
    EGLDisplay d = gp(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr);
    eglInitialize(d, nullptr, nullptr);
    eglBindAPI(EGL_OPENGL_ES_API);
    EGLint ca[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8,
                   EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_NONE};
    EGLConfig cfg; EGLint n;
    eglChooseConfig(d, ca, &cfg, 1, &n);
    EGLint pb[] = {EGL_WIDTH, 64, EGL_HEIGHT, 64, EGL_NONE};
    EGLint cx[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLSurface surf = eglCreatePbufferSurface(d, cfg, pb);
    EGLContext ctx = eglCreateContext(d, cfg, EGL_NO_CONTEXT, cx);
    eglMakeCurrent(d, surf, surf, ctx);

    CaveGlesRenderer gl;
    gl.setPreferVulkan(false); // reference = the OpenGL ES pass
    gl.configure(false, false);
    gl.beginLoad(root);
    while (!gl.prepare()) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    CHECK(gl.ready() && !gl.usingVulkan(), "OpenGL ES reference renderer ready (Vulkan disabled on it)");

    struct Case { int w, h; CavePose pose; double motionMs; double timeMs; const char* name; };
    const Case cases[] = {
        {640, 360, caveTitle, 5000.0, 900.0, "title view 640x360, lava frame 3"},
        {801, 457, caveDressingRoom, 4000.0, 7000.0, "dressing-room view 801x457 (odd size -> target recreated)"},
        {640, 360, caveTitle, 5000.0, 3100.0, "title view again 640x360 (lava animation advanced)"},
    };
    int index = 0;
    for (auto const& c : cases) {
        // reference
        GLuint fbo, color, depth;
        glGenFramebuffers(1, &fbo); glGenRenderbuffers(1, &color); glGenRenderbuffers(1, &depth);
        glBindRenderbuffer(GL_RENDERBUFFER, color); glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, c.w, c.h);
        glBindRenderbuffer(GL_RENDERBUFFER, depth); glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, c.w, c.h);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, color);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        glViewport(0, 0, c.w, c.h);
        glClearColor(kBg[0], kBg[1], kBg[2], 1.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        CaveGlesRenderer::FrameParams p;
        p.width = float(c.w); p.height = float(c.h); p.timeMs = c.timeMs; p.view = caveView(c.pose, c.motionMs);
        particleSim.update(c.timeMs, glm::vec3{glm::inverse(p.view)[3]});
        std::vector<CaveGpuVertex> particles;
        particleSim.build(p.view, particles);
        p.particles = particles;
        gl.drawFrame(p);
        glFinish();
        std::vector<std::uint8_t> glRaw(size_t(c.w) * c.h * 4), glImg(glRaw.size());
        glReadPixels(0, 0, c.w, c.h, GL_RGBA, GL_UNSIGNED_BYTE, glRaw.data());
        for (int y = 0; y < c.h; ++y) // GL reads bottom row first
            std::memcpy(&glImg[size_t(y) * c.w * 4], &glRaw[size_t(c.h - 1 - y) * c.w * 4], size_t(c.w) * 4);

        // Vulkan
        glm::mat4 mvp = glm::perspective(glm::radians(50.0f), float(c.w) / float(c.h), 0.1f, 150.0f) * p.view;
        std::string e;
        const bool rendered = vk.render(c.w, c.h, mvp, lavaOffsetV(c.timeMs), particles, e);
        if (!rendered) std::printf("render error: %s\n", e.c_str());
        std::vector<std::uint8_t> v; int vw = 0, vh = 0;
        const bool read = vk.readLastFrame(v, vw, vh);
        char label[160];
        std::snprintf(label, sizeof(label), "[%d] Vulkan frame rendered + read back: %s", index, c.name);
        CHECK(rendered && read && vw == c.w && vh == c.h, label);
        if (!(rendered && read)) return 1;

        // composite the premultiplied Vulkan image over the same clear color, like the GL quad does
        std::vector<std::uint8_t> vkImg(v.size());
        long long covered = 0;
        for (int i = 0; i < c.w * c.h; ++i) {
            float a = v[i * 4 + 3] / 255.f;
            if (v[i * 4 + 3] > 0) ++covered;
            for (int ch = 0; ch < 3; ++ch) {
                float out = v[i * 4 + ch] / 255.f + kBg[ch] * (1.f - a);
                vkImg[i * 4 + ch] = std::uint8_t(std::lround(std::fmin(1.f, out) * 255.f));
            }
            vkImg[i * 4 + 3] = 255;
        }
        // sensitivity: the same comparison against a vertically flipped Vulkan image must be much worse
        std::vector<std::uint8_t> flipped(vkImg.size());
        for (int y = 0; y < c.h; ++y)
            std::memcpy(&flipped[size_t(y) * c.w * 4], &vkImg[size_t(c.h - 1 - y) * c.w * 4], size_t(c.w) * 4);

        Diff good = compare(glImg, vkImg, c.w, c.h), bad = compare(glImg, flipped, c.w, c.h);
        std::printf("    particle vertices: %zu\n", particles.size());
        std::printf("    coverage %.1f%%  mean|diff| %.3f  >16: %.3f%%  max %d   (flipped would be mean %.2f)\n",
                    100.0 * double(covered) / (double(c.w) * c.h), good.mean, 100.0 * good.badFrac, good.maxDiff, bad.mean);
        std::snprintf(label, sizeof(label), "[%d] matches the OpenGL ES pass (mean < 1.0, <1%% of pixels off)", index);
        CHECK(good.mean < 1.0 && good.badFrac < 0.01, label);
        std::snprintf(label, sizeof(label), "[%d] orientation is upright (flipped copy is clearly worse)", index);
        CHECK(bad.mean > 4.0 * std::max(good.mean, 0.25), label);

        char path[64];
        std::snprintf(path, sizeof(path), "/tmp/vk_out/gl%d.ppm", index); writePpm(path, glImg, c.w, c.h);
        std::snprintf(path, sizeof(path), "/tmp/vk_out/vk%d.ppm", index); writePpm(path, vkImg, c.w, c.h);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &fbo); glDeleteRenderbuffers(1, &color); glDeleteRenderbuffers(1, &depth);
        ++index;
    }
    CHECK(vk.targetGeneration() >= 2, "target was recreated when the size changed");
    vk.shutdown();
    CHECK(!vk.valid(), "shutdown releases the Vulkan device");
    std::printf("\n%s (%d failures)\n", fails ? "SOME VULKAN TESTS FAILED" : "ALL VULKAN TESTS PASSED", fails);
    return fails ? 1 : 0;
}
