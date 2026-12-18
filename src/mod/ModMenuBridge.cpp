#include "mod/ModMenuBridge.h"

#include "mod/ModMenuValues.h"

#include "minsa/api/modmenu/ModMenu.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <string>
#include <utility>

namespace animated_mojang::modmenu {
namespace {

Hooks sHooks;
bool sRegistered = false;

using minsa::modmenu::ConfigEntry;
using minsa::modmenu::ConfigType;

ConfigEntry toggle(char const* key, char const* name, bool value, char const* dependsOn = "") {
    ConfigEntry e;
    e.key = key; e.displayName = name; e.type = ConfigType::Toggle;
    e.defaultValue = boolText(value); e.currentValue = e.defaultValue; e.dependsOn = dependsOn;
    return e;
}

ConfigEntry slider(char const* key, char const* name, ConfigType type, double value, double lo, double hi, char const* dependsOn = "") {
    ConfigEntry e;
    e.key = key; e.displayName = name; e.type = type;
    e.defaultValue = numberText(value); e.currentValue = e.defaultValue;
    e.minValue = numberText(lo); e.maxValue = numberText(hi); e.dependsOn = dependsOn;
    return e;
}

ConfigEntry text(char const* key, char const* name, std::string value, char const* dependsOn = "") {
    ConfigEntry e;
    e.key = key; e.displayName = name; e.type = ConfigType::Text;
    e.defaultValue = value; e.currentValue = std::move(value); e.dependsOn = dependsOn;
    return e;
}

} // namespace

bool registerModule(Config const& current, Hooks hooks) {
    if (sRegistered) return true;
    sHooks = std::move(hooks);

    minsa::modmenu::ModuleInfo info;
    info.moduleId = kModuleId;
    info.modId = kModuleId;
    info.displayName = "Animated Mojang";
    info.description = "Mojang Studios intro, cave background and animated Minecraft title for the start screen.";
    info.defaultEnabled = current.enabled;

    // Same order and names as the Windows build's config.json.
    auto& c = info.configs;
    c.push_back(toggle("preferJsonMainMenu", "Prefer JSON main menu", current.preferJsonMainMenu));
    c.push_back(toggle("minecraftTitleAnimation", "Minecraft title animation + opening flight", current.minecraftTitleAnimation));
    c.push_back(toggle("mojangLogoAnimation", "Mojang Studios intro", current.mojangLogoAnimation));
    c.push_back(toggle("mojangFadeIn", "Fade the intro in", current.mojangFadeIn, "mojangLogoAnimation"));
    c.push_back(toggle("mojangCardDive", "Dive past the Mojang card", current.mojangCardDive, "mojangLogoAnimation"));
    c.push_back(toggle("holdMenuMusic", "Hold menu music during the intro", current.holdMenuMusic, "mojangLogoAnimation"));
    c.push_back(toggle("caveBackground", "Cave background", current.caveBackground));
    c.push_back(toggle("replayOnReturnToMenu", "Replay opening when returning to the menu", current.replayOnReturnToMenu));
    c.push_back(toggle("blockMenuInputDuringIntro", "Block menu input during the intro", current.blockMenuInputDuringIntro));
    c.push_back(toggle("debugScreens", "Log screen names (debug)", current.debugScreens));
    c.push_back(toggle("startupSound", "Startup sound", current.startupSound, "mojangLogoAnimation"));
    c.push_back(text("startupSoundFile", "Startup sound file (resources/sounds/animated_mojang)", current.startupSoundFile, "startupSound"));
    c.push_back(slider("startupSoundVolume", "Startup sound volume", ConfigType::SliderFloat, current.startupSoundVolume, 0.0, 1.0, "startupSound"));
    c.push_back(slider("startupSoundDelayMs", "Startup sound delay (ms)", ConfigType::SliderInt, current.startupSoundDelayMs, 0, 3000, "startupSound"));
    c.push_back(slider("introFlightStartMs", "Opening flight starts at (ms)", ConfigType::SliderInt, current.introFlightStartMs, 3560, 20000, "mojangLogoAnimation"));
    c.push_back(slider("maxPresentationSeconds", "Max loading/intro/opening time (s)", ConfigType::SliderInt, current.maxPresentationSeconds, 5, 60));
    {
        ConfigEntry renderer;
        renderer.key = "renderer";
        renderer.displayName = "Cave renderer";
        renderer.type = ConfigType::Radio;
        renderer.choices = {"vulkan", "opengles"};
        renderer.defaultValue = current.preferVulkan() ? "vulkan" : "opengles";
        renderer.currentValue = renderer.defaultValue;
        c.push_back(std::move(renderer));
    }
    c.push_back(text("menuScreenNames", "Start screen names (comma separated)", joinList(current.menuScreenNames)));
    {
        ConfigEntry replay;
        replay.key = "replayOpening";
        replay.displayName = "Replay opening now";
        replay.type = ConfigType::Button;
        c.push_back(std::move(replay));
    }

    info.onToggle = [](std::string_view, bool enabled) {
        if (sHooks.setEnabled) sHooks.setEnabled(enabled);
    };
    info.onConfigChanged = [](std::string_view, std::string_view key, std::string_view value) {
        if (key == "replayOpening") {
            if (sHooks.replayOpening) sHooks.replayOpening();
            return;
        }
        if (!sHooks.get || !sHooks.set) return;
        Config next = sHooks.get();
        if (applyValue(next, key, value)) sHooks.set(next);
    };
    sRegistered = minsa::modmenu::registerModule(std::move(info));
    return sRegistered;
}

void unregisterModule() {
    if (!sRegistered) return;
    minsa::modmenu::unregisterModule(kModuleId);
    sRegistered = false;
}

} // namespace animated_mojang::modmenu
