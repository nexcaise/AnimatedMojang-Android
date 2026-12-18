#pragma once

#include "mod/Config.h"
#include <filesystem>

namespace animated_mojang::client {
void prepareCave(std::filesystem::path const& modDirectory);
void start(Config const& config, std::filesystem::path const& modDirectory);
void stop();
// Applies a changed configuration while the mod runs (Mod Menu). Options that only matter when the intro or the
// opening starts take effect the next time it plays.
void applyConfig(Config const& config);
// Plays the Mojang intro and the opening again the next time the start screen is shown (Mod Menu "Replay").
void replayIntro();
} // namespace animated_mojang::client
