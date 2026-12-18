#pragma once

#include <string>
#include <vector>

namespace animated_mojang {

// Same options, names, defaults and limits as the Windows build's config.json (schema version 5). Two Windows options
// act on that build's native UI controls and have no Android counterpart, so they are not part of this schema:
// "restyleLoadingProgress" and "titleControlNames". "renderer" is Android only (see CaveVulkan).
struct Config {
    int version = 5;
    bool enabled = true;
    bool preferJsonMainMenu = true;          // force the JSON main menu (the replacement title and camera live on it)
    bool minecraftTitleAnimation = true;     // opening flight + animated Minecraft title
    bool mojangLogoAnimation = true;         // Mojang Studios intro before the first opening
    bool mojangFadeIn = true;                // fade the intro's dark overlay in over the loading picture
    bool mojangCardDive = true;              // the opening flight dives past the finished Mojang card
    bool holdMenuMusic = true;               // pause the game's menu music while the intro plays
    bool caveBackground = true;              // the 3D cave behind the menu
    bool replayOnReturnToMenu = false;
    bool blockMenuInputDuringIntro = true;
    bool debugScreens = false;               // log every screen name the game asks for
    bool startupSound = true;
    std::string startupSoundFile = "startup.ogg"; // in resources/sounds/animated_mojang/
    double startupSoundVolume = 1.0;         // 0..1, multiplied by the game's volume
    double startupSoundDelayMs = 350;        // 0..3000: logo time at which the sound starts
    double introFlightStartMs = 4866;        // 3560..20000: logo time at which the menu opening starts
    double maxPresentationSeconds = 15.0;    // 5..60: real-time limit for loading/intro/opening before the menu is released
    // Android only. Cave renderer: "vulkan" (default; falls back to OpenGL ES automatically when the device or driver
    // cannot do it) or "opengles" (never try Vulkan).
    std::string renderer = "vulkan";
    std::vector<std::string> menuScreenNames = {"start_screen"};

    bool preferVulkan() const { return renderer != "opengles" && renderer != "gles" && renderer != "opengl"; }
    // Windows limits; also repairs NaN/inf. Returns true when something had to be corrected.
    bool normalize();
};

} // namespace animated_mojang
