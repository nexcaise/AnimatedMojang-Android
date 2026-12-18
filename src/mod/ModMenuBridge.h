#pragma once
// Registers Animated Mojang's settings with the Minsa Mod Menu (minsa::modmenu). The menu itself is drawn by Minsa;
// this module only describes the options, applies changes live and hands them to the owner for saving.
#include "mod/Config.h"

#include <functional>

namespace animated_mojang::modmenu {

struct Hooks {
    std::function<Config()> get;                       // current configuration (copy)
    std::function<void(Config const&)> set;            // normalize, apply live and persist
    std::function<void(bool)> setEnabled;              // master switch (start / stop the mod)
    std::function<void()> replayOpening;               // "Replay opening" button
};

constexpr char kModuleId[] = "animated_mojang";

bool registerModule(Config const& current, Hooks hooks);
void unregisterModule();

} // namespace animated_mojang::modmenu
