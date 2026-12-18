#pragma once
// Text <-> Config conversion used by the Mod Menu (it stores every value as a string). No Minsa dependency.
#include "mod/Config.h"

#include <string>
#include <string_view>

namespace animated_mojang::modmenu {

// Applies one Mod Menu value to `config`. Returns false for an unknown key. Numbers that do not parse are ignored.
bool applyValue(Config& config, std::string_view key, std::string_view value);

std::string boolText(bool value);
std::string numberText(double value);
std::string joinList(std::vector<std::string> const& list);
std::vector<std::string> splitList(std::string_view text);

} // namespace animated_mojang::modmenu
