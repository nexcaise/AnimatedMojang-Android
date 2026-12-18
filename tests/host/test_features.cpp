// Host tests for the pieces ported from the Windows build: timeline, Mojang intro, camera, particles, config schema,
// Mod Menu value handling and the baked intro assets. No GPU or Minsa needed.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>

#include "animation/MojangIntro.h"
#include "animation/Timeline.h"
#include "mod/Config.h"
#include "mod/ConfigIO.h"
#include "mod/ModMenuValues.h"
#include "scene/CaveBackdrop.h"
#include "scene/CaveCamera.h"
#include "scene/CaveParticles.h"
#include "scene/ImageDecode.h"

using namespace animated_mojang;
using namespace animated_mojang::scene;

static int fails = 0;
#define CHECK(c, m) do { std::printf("%-78s %s\n", m, (c) ? "PASS" : "FAIL"); if (!(c)) ++fails; } while (0)
static bool near(double a, double b, double eps = 1e-3) { return std::fabs(a - b) <= eps; }

int main() {
    const char* rootEnv = std::getenv("AM_ROOT");
    const std::filesystem::path root = rootEnv ? rootEnv : ".";

    // ---- Timeline: Windows timings --------------------------------------------------------------------------------
    {
        Timing t;
        CHECK(near(t.titleDelayMs, 1880) && near(t.menuRevealMs, 2700) && near(t.menuFadeMs, 500), "timing: title 1.88 s, reveal 2.7 s, fade 0.5 s");
        Timeline tl{t};
        // The timeline advances by at most 100 ms per update (a stalled frame must not skip the animation): feed 16 ms frames.
        auto run = [&](double from, double to) { Frame f; for (double now = from; now <= to; now += 16) f = tl.update(now, true, true, true); return f; };
        auto f = run(0, 1000);
        CHECK(f.phase == Phase::MenuOpening && f.titleFrame < 0 && f.menuAlpha == 0, "1.0 s: opening runs, title not started, UI hidden");
        f = run(1008, 1880 + 40 * 10 + 8);
        CHECK(f.titleFrame >= 9 && f.titleFrame <= 11, "title frame advances every 40 ms from 1.88 s (frame ~10 at 2.28 s)");
        f = run(2288, 2950);
        CHECK(near(f.menuAlpha, (f.elapsedMs - 2700) / 500.0, 0.02) && f.menuAlpha > 0.3 && f.menuAlpha < 0.7, "UI fades in linearly between 2.7 s and 3.2 s");
        f = run(2966, 5200);
        CHECK(f.phase == Phase::MenuIdle, "timeline ends in MenuIdle after the 69 title frames (4.64 s)");
        Timeline stalled{t};
        stalled.update(0, true, true, true);
        const auto jump = stalled.update(5000, true, true, true);
        CHECK(jump.elapsedMs <= 100.5, "a 5 s stall advances the opening by at most 100 ms");
    }

    // ---- Mojang intro ----------------------------------------------------------------------------------------------
    {
        MojangIntro intro{true, 350, 4866, true};
        auto f = intro.update(0);
        CHECK(!f.active && !f.released, "intro idle before start()");
        intro.start(1000);
        f = intro.update(1250);
        CHECK(f.active && !f.released && near(f.overlayAlpha, 0.5, 0.01), "lead-in: dark overlay fades in over 500 ms");
        bool sawSound = false; int lastFrame = -1; bool monotonic = true; bool released = false;
        for (double now = 1500; now < 12000; now += 8) {
            f = intro.update(now);
            if (f.requestSound) { sawSound = true; intro.soundResult(now, true); }
            if (f.logoFrame < lastFrame) monotonic = false;
            lastFrame = f.logoFrame;
            if (f.released) { released = true; break; }
        }
        CHECK(sawSound, "intro requests the startup sound once");
        CHECK(monotonic && lastFrame >= 70, "logo frames advance monotonically to the last frame");
        CHECK(released, "intro releases the opening (introFlightStartMs)");
        MojangIntro silent{false, 350, 4866, false};
        silent.start(0);
        auto g = silent.update(10);
        CHECK(g.active && near(g.overlayAlpha, 1), "fadeIn=false: overlay is opaque immediately");
    }
    {
        CHECK(IntroAtlas::pageCount == 2 && IntroAtlas::framesPerPage == 69, "baked atlas: 79 frames in 2 pages of 3 x 23");
        const auto first = introLogoRegion(0), mid = introLogoRegion(68), second = introLogoRegion(69), last = introLogoRegion(78);
        bool inside = true;
        for (auto r : {first, mid, second, last})
            inside &= r.u >= 0 && r.v >= 0 && r.u + r.width <= 1.0001f && r.v + r.height <= 1.0001f;
        CHECK(first.page == 0 && mid.page == 0 && second.page == 1 && last.page == 1, "frames 0..68 on page 0, 69..78 on page 1");
        CHECK(inside, "every logo region lies inside its page");
        CHECK(IntroAtlas::pageHeight(0) == 2001 && IntroAtlas::pageHeight(1) == 348, "page heights match the baked PNGs");
    }

    // ---- baked intro assets ------------------------------------------------------------------------------------------
    {
        const auto dir = root / "resources/textures/animated_mojang/intro/baked";
        std::string error;
        auto p0 = decodeImageRgba(dir / "mojang_logo_0.png", &error), p1 = decodeImageRgba(dir / "mojang_logo_1.png", &error);
        auto studios = decodeImageRgba(dir / "studios.png", &error), loading = decodeImageRgba(dir / "loading_screen.png", &error);
        auto card = decodeImageRgba(dir / "mojang_card.png", &error);
        CHECK(p0 && p0.width == IntroAtlas::pageWidth && p0.height == IntroAtlas::pageHeight(0), "mojang_logo_0.png has the layout the code expects");
        CHECK(p1 && p1.width == IntroAtlas::pageWidth && p1.height == IntroAtlas::pageHeight(1), "mojang_logo_1.png has the layout the code expects");
        CHECK(studios && studios.width == 506 && studios.height == 56, "studios.png is the cropped 506 x 56 text");
        CHECK(loading && loading.width == 1920 && loading.height == 1080, "loading_screen.png fits every GPU (1920 x 1080)");
        CHECK(card && card.width == 1920 && card.height == 1080, "mojang_card.png fits every GPU (1920 x 1080)");
        bool premultiplied = static_cast<bool>(p0);
        for (std::size_t i = 0; premultiplied && i + 3 < p0.byteSize(); i += 4 * 97)
            premultiplied &= p0.data()[i] <= p0.data()[i + 3] && p0.data()[i + 1] <= p0.data()[i + 3] && p0.data()[i + 2] <= p0.data()[i + 3];
        CHECK(premultiplied, "logo pages store premultiplied alpha");
        // the frame the animation shows first must not be empty
        const auto r = introLogoRegion(78);
        long long visible = 0;
        for (int y = int(r.v * p1.height); y < int((r.v + r.height) * p1.height); ++y)
            for (int x = int(r.u * p1.width); x < int((r.u + r.width) * p1.width); ++x)
                visible += p1.data()[(size_t(y) * p1.width + x) * 4 + 3] > 0;
        CHECK(visible > 2000, "the final logo frame has visible pixels");
    }

    // ---- camera: Windows poses, transitions, routes ------------------------------------------------------------------
    {
        CHECK(caveWorlds[0] == 23 && caveWorlds[1] == 17 && caveWorlds[2] == 15 && caveWorlds[3] == -31, "Worlds pose = Windows pose");
        CHECK(caveSettings[0] == 23 && caveSettings[3] == -15 && caveRealms[0] == 18 && caveRealms[3] == 10, "Settings / Realms poses = Windows poses");
        CHECK(cavePageForRoute("/play") == CavePage::Worlds && cavePageForRoute("/oreui-settings") == CavePage::Settings, "routes: /play -> Worlds, /oreui-settings -> Settings");
        CHECK(cavePageForRoute("/realms-pdp") == CavePage::Realms && cavePageForRoute("/dressing-room") == CavePage::DressingRoom, "routes: Realms and Dressing Room");
        CHECK(!cavePageForRoute("/profile") && !cavePageForRoute("/inbox") && !cavePageForRoute("/friends-drawer"),
              "no Android-only routes: profile / inbox / social drawer keep their parent camera");

        CaveCameraController cam;
        Frame idle; idle.phase = Phase::MenuIdle;
        cam.update(0, CavePage::Main, idle);
        for (double t = 16; t < 6000; t += 16) cam.update(t, CavePage::Main, idle);
        const auto start = cam.update(6000, CavePage::Main, idle);
        CaveCameraFrame halfway, done;
        for (double t = 6016; t <= 6016 + 250; t += 16) halfway = cam.update(t, CavePage::Worlds, idle);
        for (double t = 6016 + 266; t <= 6016 + 620; t += 16) done = cam.update(t, CavePage::Worlds, idle);
        CHECK(!done.moving && near(done.pose[0], caveWorlds[0], 0.01) && near(done.pose[3], caveWorlds[3], 0.01), "page transition lands on the pose after 500 ms");
        CHECK(halfway.moving && halfway.pose[0] != start.pose[0] && halfway.pose[0] != caveWorlds[0], "transition is in progress at 250 ms");
        CHECK(near(done.titleAlpha, 0), "title is hidden on a sub page");
    }
    {
        const auto plane = caveBackdropVertices(16.f / 9.f, 0.5f);
        bool ok = plane[0].lava == 128 && plane[0].r == 255;
        for (auto const& v : plane) ok &= v.u >= 0 && v.u <= 1 && v.v >= 0 && v.v <= 1 && std::isfinite(v.x);
        CHECK(ok, "backdrop plane: 6 vertices, alpha byte carries the opacity, UVs in [0,1]");
    }

    // ---- particles ---------------------------------------------------------------------------------------------------
    {
        CaveParticles sim, again;
        bool loaded = true;
        try { sim.load(root / "resources/data/normal_cave.particles"); again.load(root / "resources/data/normal_cave.particles"); }
        catch (std::exception const& e) { std::printf("    load error: %s\n", e.what()); loaded = false; }
        CHECK(loaded && sim.sources().size() == 10, "normal_cave.particles loads: 9 soul torches + 1 furnace");
        if (loaded) {
            const glm::mat4 view = caveView(caveTitle, 0);
            const glm::vec3 eye{glm::inverse(view)[3]};
            for (double t = 1000; t < 4000; t += 50) { sim.update(t, eye); again.update(t, eye); }
            CHECK(sim.particles().size() > 0 && sim.particles().size() <= CaveParticles::limit, "particles spawn and stay under the 256 limit");
            std::vector<CaveGpuVertex> a, b;
            const auto added = sim.build(view, a);
            again.build(view, b);
            bool same = a.size() == b.size() && added == a.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(CaveGpuVertex)) == 0;
            CHECK(same && added % 6 == 0, "simulation is deterministic; output is whole quads (6 vertices)");
            bool valid = true;
            for (auto const& v : a)
                valid &= std::isfinite(v.x) && v.lava > 0 && v.u >= 32.f / 256 && v.u <= 96.f / 256 && v.v >= 256.f / 768 && v.v <= 1.f;
            CHECK(valid && !a.empty(), "particle vertices: visible, finite, sampling the atlas particle area");
            sim.update(0, eye);
            CHECK(sim.particles().size() <= 20, "going back in time resets the simulation");
        }
    }

    // ---- config schema -----------------------------------------------------------------------------------------------
    {
        const auto dir = std::filesystem::temp_directory_path() / "am_cfg_test";
        std::filesystem::create_directories(dir);
        Config c;
        c.startupSoundVolume = 0.25; c.mojangCardDive = false; c.renderer = "opengles"; c.menuScreenNames = {"start_screen", "x"};
        std::string error;
        CHECK(saveConfigFile(dir / "config.json", c, error), "config saves");
        Config d;
        CHECK(loadConfigFile(dir / "config.json", d, error) == ConfigLoad::Loaded && near(d.startupSoundVolume, 0.25) && !d.mojangCardDive
              && d.renderer == "opengles" && d.menuScreenNames.size() == 2, "config round-trips (schema 5)");
        { std::ofstream(dir / "old.json") << R"({"enabled": true, "minecraftTitleAnimation": false, "maxPresentationSeconds": 3})"; }
        Config old;
        const auto result = loadConfigFile(dir / "old.json", old, error);
        CHECK(result == ConfigLoad::Migrated && !old.minecraftTitleAnimation && near(old.maxPresentationSeconds, 5) && old.mojangLogoAnimation,
              "older config migrates: user values kept, new options default, limits applied");
        { std::ofstream(dir / "bad.json") << R"({"startupSoundVolume": 9, "introFlightStartMs": 1, "startupSoundDelayMs": 99999, "startupSoundFile": "../../x.ogg"})"; }
        Config bad;
        loadConfigFile(dir / "bad.json", bad, error);
        CHECK(near(bad.startupSoundVolume, 1) && near(bad.introFlightStartMs, 3560) && near(bad.startupSoundDelayMs, 3000) && bad.startupSoundFile == "startup.ogg",
              "Windows limits: volume 0..1, flight >= 3560, delay <= 3000, no path traversal in the sound file");
        { std::ofstream(dir / "broken.json") << "{ not json"; }
        Config broken;
        CHECK(loadConfigFile(dir / "broken.json", broken, error) == ConfigLoad::Invalid, "unparsable config is reported");
        CHECK(loadConfigFile(dir / "missing.json", broken, error) == ConfigLoad::Missing, "missing config is reported");
        std::filesystem::remove_all(dir);
    }

    // ---- Mod Menu values ---------------------------------------------------------------------------------------------
    {
        Config c;
        using namespace animated_mojang::modmenu;
        CHECK(applyValue(c, "mojangCardDive", "false") && !c.mojangCardDive && applyValue(c, "mojangCardDive", "true") && c.mojangCardDive, "Mod Menu toggles map to config booleans");
        CHECK(applyValue(c, "startupSoundVolume", "0.4") && near(c.startupSoundVolume, 0.4), "Mod Menu slider -> number");
        CHECK(applyValue(c, "startupSoundDelayMs", "1200") && near(c.startupSoundDelayMs, 1200), "Mod Menu int slider -> number");
        applyValue(c, "introFlightStartMs", "garbage");
        CHECK(near(c.introFlightStartMs, 4866), "an unparsable number is ignored");
        CHECK(applyValue(c, "renderer", "opengles") && !c.preferVulkan(), "renderer radio");
        CHECK(applyValue(c, "menuScreenNames", " start_screen , /main-menu;x") && c.menuScreenNames.size() == 3 && c.menuScreenNames[1] == "/main-menu",
              "screen-name list: comma/semicolon separated, trimmed");
        CHECK(!applyValue(c, "doesNotExist", "1"), "unknown keys are rejected");
        CHECK(boolText(true) == "true" && numberText(0.25) == "0.25" && numberText(4866) == "4866", "value formatting");
    }

    std::printf("\n%s (%d failures)\n", fails ? "SOME FEATURE TESTS FAILED" : "ALL FEATURE TESTS PASSED", fails);
    return fails ? 1 : 0;
}
