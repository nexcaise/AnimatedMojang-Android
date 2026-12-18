#include "mod/ModMenuValues.h"

#include <cerrno>
#include <cstdio>
#include <cstdlib>

namespace animated_mojang::modmenu {
namespace {

bool parseBool(std::string_view v) { return v == "true" || v == "1" || v == "on" || v == "yes"; }

bool parseNumber(std::string_view v, double& out) {
    const std::string text(v);
    char* end = nullptr;
    errno = 0;
    const double parsed = std::strtod(text.c_str(), &end);
    if (end == text.c_str() || errno != 0) return false;
    out = parsed;
    return true;
}

std::vector<std::string> splitListImpl(std::string_view v) {
    std::vector<std::string> out;
    std::string current;
    auto flush = [&] {
        const auto first = current.find_first_not_of(" \t");
        if (first != std::string::npos) out.push_back(current.substr(first, current.find_last_not_of(" \t") - first + 1));
        current.clear();
    };
    for (char c : v) {
        if (c == ',' || c == ';' || c == '\n') flush();
        else current.push_back(c);
    }
    flush();
    return out;
}

std::string joinListImpl(std::vector<std::string> const& list) {
    std::string out;
    for (auto const& item : list) out += (out.empty() ? "" : ", ") + item;
    return out;
}

std::string boolTextImpl(bool v) { return v ? "true" : "false"; }

std::string numberTextImpl(double v) {
    char buffer[32];
    std::snprintf(buffer, sizeof(buffer), "%g", v);
    return buffer;
}


} // namespace

std::vector<std::string> splitList(std::string_view text) { return splitListImpl(text); }
std::string joinList(std::vector<std::string> const& list) { return joinListImpl(list); }
std::string boolText(bool value) { return boolTextImpl(value); }
std::string numberText(double value) { return numberTextImpl(value); }

bool applyValue(Config& c, std::string_view key, std::string_view value) {
    double number = 0;
    if (key == "preferJsonMainMenu") c.preferJsonMainMenu = parseBool(value);
    else if (key == "minecraftTitleAnimation") c.minecraftTitleAnimation = parseBool(value);
    else if (key == "mojangLogoAnimation") c.mojangLogoAnimation = parseBool(value);
    else if (key == "mojangFadeIn") c.mojangFadeIn = parseBool(value);
    else if (key == "mojangCardDive") c.mojangCardDive = parseBool(value);
    else if (key == "holdMenuMusic") c.holdMenuMusic = parseBool(value);
    else if (key == "caveBackground") c.caveBackground = parseBool(value);
    else if (key == "replayOnReturnToMenu") c.replayOnReturnToMenu = parseBool(value);
    else if (key == "blockMenuInputDuringIntro") c.blockMenuInputDuringIntro = parseBool(value);
    else if (key == "debugScreens") c.debugScreens = parseBool(value);
    else if (key == "startupSound") c.startupSound = parseBool(value);
    else if (key == "startupSoundFile") c.startupSoundFile = std::string(value);
    else if (key == "startupSoundVolume") { if (parseNumber(value, number)) c.startupSoundVolume = number; }
    else if (key == "startupSoundDelayMs") { if (parseNumber(value, number)) c.startupSoundDelayMs = number; }
    else if (key == "introFlightStartMs") { if (parseNumber(value, number)) c.introFlightStartMs = number; }
    else if (key == "maxPresentationSeconds") { if (parseNumber(value, number)) c.maxPresentationSeconds = number; }
    else if (key == "renderer") c.renderer = std::string(value);
    else if (key == "menuScreenNames") c.menuScreenNames = splitList(value);
    else return false;
    return true;
}


} // namespace animated_mojang::modmenu
