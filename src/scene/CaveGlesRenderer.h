#pragma once

#include "scene/CaveMeshBuilder.h"
#include "scene/CaveVulkan.h"
#include "scene/ImageDecode.h"
#include "scene/TitleAtlas.h"

#include <GLES3/gl3.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <glm/glm.hpp>

#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

namespace animated_mojang::scene {

// OpenGL ES 3.0 renderer for the cave background, the animated title and the UI fade-in.
//
// Cave backend: Vulkan first, OpenGL ES as the fallback.
//   Minecraft presents through EGL, so the window cannot also be used by Vulkan. The cave is therefore
//   rendered by Vulkan (CaveVulkan) into an AHardwareBuffer, imported here as an EGLImage and composited
//   into the game's frame with one textured quad. If Vulkan (1.1 + AHardwareBuffer interop) is missing,
//   fails to initialize, or fails while rendering, the cave is drawn by the OpenGL ES pass instead; the
//   title, the fade overlay and all lifecycle handling are always OpenGL ES.
//
// Threading model
//   * beginLoad / configure / requestTitleReplay / requestGlRelease / failed / ready: any thread
//   * everything else: the render thread that owns the current EGL context (i.e. inside the glClear hook)
// All file IO, PNG decoding, mesh de-duplication and alpha classification run on background threads;
// the render thread only issues GL calls and never decodes an image.
// Where the visible (outlined) logo sits on screen, as fractions of the screen. The values were measured
// from screenshots of the original logo on each screen (2400x1080), so the replacement lands on top of it.
struct TitleLayout {
    float widthFrac; // visible logo width / screen width
    float centerX;   // visible logo centre X / screen width
    float centerY;   // visible logo centre Y / screen height
};
inline constexpr TitleLayout kTitleLayoutStart{0.5475f, 0.4992f, 0.2458f};    // start_screen

class CaveGlesRenderer {
public:
    struct FrameParams {
        float width = 0, height = 0;
        glm::mat4 view{1.f};
        double timeMs = 0;
        int titleFrame = -1;     // < 0: no title
        float titleAlpha = 1.f;
        TitleLayout titleLayout = kTitleLayoutStart;
        bool captureBackground = false; // copy the finished cave+title into the fade texture
        // Flame/smoke quads for this frame (triangle list; rgb = gray, a = opacity), built by CaveParticles.
        std::span<const CaveGpuVertex> particles;
        // The picture shown in front of the cave while the game loads / the finished Mojang card. While one is
        // visible the cave is drawn by the OpenGL ES pass (it needs the shared depth buffer).
        enum class Backdrop { None, Loading, Card };
        Backdrop backdrop = Backdrop::None;
        float backdropAlpha = 0.f;
        // The Mojang Studios overlay (dark fill, logo frame, STUDIOS text), drawn over everything.
        struct Intro {
            bool active = false;
            float overlayAlpha = 0.f, logoAlpha = 0.f, studiosAlpha = 0.f;
            int logoFrame = 0;
        } intro;
    };

    CaveGlesRenderer();
    ~CaveGlesRenderer();
    CaveGlesRenderer(CaveGlesRenderer const&) = delete;
    CaveGlesRenderer& operator=(CaveGlesRenderer const&) = delete;

    // ---- any thread -----------------------------------------------------------------------
    void beginLoad(std::filesystem::path const& modDirectory); // idempotent
    void configure(bool titleEnabled, bool keepTitleResident);
    // false = never try Vulkan (config "renderer": "opengles"). Takes effect the next time GPU resources are built.
    void setPreferVulkan(bool prefer) { mPreferVulkan.store(prefer); }
    bool usingVulkan() const { return mUsingVulkan.load(); }
    void requestTitleReplay();
    void requestGlRelease() { mReleaseRequested.store(true); }
    // Render thread: frees GL objects if a release was requested from another thread (mod disable).
    void serviceRelease();
    bool failed() const { return mStatus.load() == Status::Failed; }
    // True once the intro pictures (loading picture, logo pages, STUDIOS, card) decoded; false when a file is
    // missing, in which case the Mojang intro is skipped. Valid after the CPU load finished.
    bool introAvailable() const { return mIntroAvailable.load(); }
    // Render thread: the intro textures are uploaded and can be drawn.
    bool introReady() const { return mIntroUploaded; }
    // Render thread: the finished Mojang card is still resident (it is freed by retireIntro()).
    bool cardReady() const { return mCardTex != 0; }
    // Render thread: frees the logo, STUDIOS and card textures once the intro is over (the loading picture stays).
    void retireIntro();
    bool ready() const { return mGlReady.load(); }

    // ---- render thread ----------------------------------------------------------------------
    // Creates GL resources once the background load finished and streams title pages.
    // Returns true when the presentation may start (renderer is drawable, or has permanently failed).
    bool prepare();
    bool drawFrame(FrameParams const& params);
    bool renderFadeOverlay(float screenWidth, float screenHeight, float overlayAlpha);
    void destroy(bool contextLost);

private:
    enum class Status : int { Idle, Loading, Ready, Failed };

    struct IntroCpu {
        Rgba8Image loading, card, studios;
        std::array<Rgba8Image, 2> logo;
        bool complete() const { return loading && card && studios && logo[0] && logo[1]; }
    };
    struct LoadResult {
        bool ok = false;
        std::string error;
        CaveMeshCpu mesh;
        Rgba8Image atlas;
        std::optional<TitleAtlasInfo> title;
        std::string titleError;
        IntroCpu intro;
        std::string introError;
    };
    static LoadResult loadAll(std::filesystem::path modDirectory);

    struct TitlePage {
        enum class State { Absent, Decoding, Decoded, Resident, Failed };
        State state = State::Absent;
        GLuint tex = 0;
        std::future<Rgba8Image> pending;
        Rgba8Image image;
        int rowsUploaded = 0;
    };

    // --- GL setup
    bool pollCpuLoad();
    bool initGl();
    GLuint buildProgram(const char* vs, const char* fs, const char* defines, const char* name);
    void releaseGl(bool contextLost);

    // --- Vulkan cave backend (render thread)
    void initVulkan();
    bool drawCaveVulkan(FrameParams const& p, glm::mat4 const& mvp, float lavaOffset);
    bool bindVulkanTexture(std::string& error);
    void releaseVulkan(bool contextLost);
    void disableVulkan(char const* why);

    // --- drawing
    void drawCave(FrameParams const& p);
    void drawCaveGl(FrameParams const& p, glm::mat4 const& mvp, float lavaOffset);
    void drawTitle(FrameParams const& p);
    void drawBackdrop(FrameParams const& p, glm::mat4 const& mvp);
    void drawParticles(std::span<const CaveGpuVertex> particles, glm::mat4 const& mvp);
    void drawDynamic(std::span<const CaveGpuVertex> vertices);
    void drawIntro(FrameParams const& p);
    void drawQuad(float x, float y, float w, float h, float u, float v, float du, float dv, GLuint tex, float alpha,
                  float r, float g, float b, float screenW, float screenH);
    GLuint uploadTexture(Rgba8Image const& image, GLenum filter, GLenum wrap);
    void captureFade(float w, float h);
    void drawFullscreenFade(float alpha);

    // --- title streaming
    void pumpTitleStreaming();
    void requestTitlePage(int page);
    void evictTitlePagesExcept(int keepPage);
    void releaseTitlePage(TitlePage& page, bool contextLost);
    bool titlePagesWanted(int page) const;

    // lifecycle
    std::atomic<Status> mStatus{Status::Idle};
    std::atomic<bool> mGlReady{false};
    std::atomic<bool> mReleaseRequested{false};
    std::atomic<bool> mReplayRequested{false};
    std::atomic<bool> mTitleEnabled{true};
    std::atomic<bool> mKeepTitleResident{false};
    std::atomic<bool> mPreferVulkan{true};
    std::atomic<bool> mUsingVulkan{false};
    std::mutex mLoadMutex;
    std::future<LoadResult> mLoadFuture;
    std::filesystem::path mModDirectory;
    bool mLoadStarted = false;

    // CPU copies (kept so a lost EGL context can be rebuilt without touching the disk)
    CaveMeshCpu mMesh;
    Rgba8Image mAtlasImage;
    std::optional<TitleAtlasInfo> mTitleInfo;
    bool mCpuReady = false;

    // GL objects: cave
    EGLContext mContext = EGL_NO_CONTEXT;
    GLuint mProgOpaque = 0, mProgCutout = 0;
    GLint mLocMvpOpaque = -1, mLocLavaOpaque = -1, mLocMvpCutout = -1, mLocLavaCutout = -1;
    GLuint mCaveVao = 0, mCaveVbo = 0, mCaveIbo = 0, mAtlasTex = 0;
    GLenum mIndexType = GL_UNSIGNED_SHORT;
    // GL objects: title + fade (shared quad program)
    GLuint mQuadProg = 0, mQuadVao = 0, mQuadVbo = 0;
    GLint mLocRect = -1, mLocUv = -1, mLocAlpha = -1, mLocOpaque = -1;
    GLuint mFadeTex = 0;
    int mFadeW = 0, mFadeH = 0;
    GLint mLocTint = -1;
    // GL objects: particles + backdrop plane (same vertex format as the cave, alpha taken from the vertex)
    GLuint mProgParticle = 0;
    GLint mLocMvpParticle = -1;
    GLuint mDynVao = 0, mDynVbo = 0;
    GLuint mWhiteTex = 0;
    // GL objects: intro
    IntroCpu mIntroCpu;
    std::atomic<bool> mIntroAvailable{false};
    bool mIntroUploaded = false, mIntroRetired = false;
    GLuint mLoadingTex = 0, mCardTex = 0, mStudiosTex = 0;
    std::array<GLuint, 2> mLogoTex{};

    // Vulkan backend state
    struct EglInterop {
        PFNEGLGETNATIVECLIENTBUFFERANDROIDPROC getNativeClientBuffer = nullptr;
        PFNEGLCREATEIMAGEKHRPROC createImage = nullptr;
        PFNEGLDESTROYIMAGEKHRPROC destroyImage = nullptr;
        void (*imageTargetTexture2D)(GLenum target, void* image) = nullptr; // glEGLImageTargetTexture2DOES
    };
    std::unique_ptr<CaveVulkan> mVulkan;
    EglInterop mEgl;
    EGLDisplay mVkDisplay = EGL_NO_DISPLAY;
    EGLImageKHR mVkImage = EGL_NO_IMAGE_KHR;
    GLuint mVkTex = 0;
    std::uint64_t mVkGeneration = 0;
    bool mVulkanDisabled = false; // sticky for the process: a Vulkan failure is not retried every context rebuild

    // title streaming state
    std::vector<TitlePage> mPages;
    bool mTitleSettled = false;
    int mPriorityPage = -1;
    bool mWarnedTitle = false;

    // GL init retry policy
    int mInitAttempts = 0;
    std::chrono::steady_clock::time_point mNextInitAttempt{};
};

} // namespace animated_mojang::scene
