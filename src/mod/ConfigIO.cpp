#include "mod/ConfigIO.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <nlohmann/json.hpp>
#include <system_error>

namespace animated_mojang {

bool Config::normalize() {
    bool corrected = false;
    auto fix = [&](double& value, double fallback, double lo, double hi) {
        const double before = value;
        if (!std::isfinite(value)) value = fallback;
        value = std::clamp(value, lo, hi);
        corrected |= value != before;
    };
    fix(maxPresentationSeconds, 15.0, 5.0, 60.0);
    fix(startupSoundVolume, 1.0, 0.0, 1.0);
    fix(startupSoundDelayMs, 350.0, 0.0, 3000.0);
    fix(introFlightStartMs, 4866.0, 3560.0, 20000.0);
    std::transform(renderer.begin(), renderer.end(), renderer.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (renderer.empty()) { renderer = "vulkan"; corrected = true; }
    if (startupSoundFile.empty() || startupSoundFile.find("..") != std::string::npos || startupSoundFile.find('/') != std::string::npos
        || startupSoundFile.find('\\') != std::string::npos) {
        startupSoundFile = "startup.ogg"; // plain file names inside resources/sounds/animated_mojang/ only
        corrected = true;
    }
    return corrected;
}

ConfigLoad loadConfigFile(std::filesystem::path const& file, Config& config, std::string& error) {
    std::error_code ec;
    if (!std::filesystem::is_regular_file(file, ec)) return ConfigLoad::Missing;
    try {
        std::ifstream input(file);
        const auto json = nlohmann::json::parse(input);
        const int fileVersion = json.value("version", 0);
        auto get = [&](char const* key, auto& field) { field = json.value(key, field); };
        get("enabled", config.enabled);
        get("preferJsonMainMenu", config.preferJsonMainMenu);
        get("minecraftTitleAnimation", config.minecraftTitleAnimation);
        get("mojangLogoAnimation", config.mojangLogoAnimation);
        get("mojangFadeIn", config.mojangFadeIn);
        get("mojangCardDive", config.mojangCardDive);
        get("holdMenuMusic", config.holdMenuMusic);
        get("caveBackground", config.caveBackground);
        get("replayOnReturnToMenu", config.replayOnReturnToMenu);
        get("blockMenuInputDuringIntro", config.blockMenuInputDuringIntro);
        get("debugScreens", config.debugScreens);
        get("startupSound", config.startupSound);
        get("startupSoundFile", config.startupSoundFile);
        get("startupSoundVolume", config.startupSoundVolume);
        get("startupSoundDelayMs", config.startupSoundDelayMs);
        get("introFlightStartMs", config.introFlightStartMs);
        get("maxPresentationSeconds", config.maxPresentationSeconds);
        get("renderer", config.renderer);
        if (json.contains("menuScreenNames")) config.menuScreenNames = json.at("menuScreenNames").get<std::vector<std::string>>();
        const bool corrected = config.normalize();
        config.version = 5;
        return fileVersion < 5 || corrected ? ConfigLoad::Migrated : ConfigLoad::Loaded;
    } catch (std::exception const& e) {
        error = e.what();
        return ConfigLoad::Invalid;
    }
}

bool saveConfigFile(std::filesystem::path const& file, Config const& config, std::string& error) {
    try {
        nlohmann::json json = {
            {"version", 5},
            {"enabled", config.enabled},
            {"preferJsonMainMenu", config.preferJsonMainMenu},
            {"minecraftTitleAnimation", config.minecraftTitleAnimation},
            {"mojangLogoAnimation", config.mojangLogoAnimation},
            {"mojangFadeIn", config.mojangFadeIn},
            {"mojangCardDive", config.mojangCardDive},
            {"holdMenuMusic", config.holdMenuMusic},
            {"caveBackground", config.caveBackground},
            {"replayOnReturnToMenu", config.replayOnReturnToMenu},
            {"blockMenuInputDuringIntro", config.blockMenuInputDuringIntro},
            {"debugScreens", config.debugScreens},
            {"startupSound", config.startupSound},
            {"startupSoundFile", config.startupSoundFile},
            {"startupSoundVolume", config.startupSoundVolume},
            {"startupSoundDelayMs", config.startupSoundDelayMs},
            {"introFlightStartMs", config.introFlightStartMs},
            {"maxPresentationSeconds", config.maxPresentationSeconds},
            {"renderer", config.renderer},
            {"menuScreenNames", config.menuScreenNames},
        };
        std::error_code ec;
        std::filesystem::create_directories(file.parent_path(), ec);
        const auto temporary = std::filesystem::path(file).concat(".tmp");
        {
            std::ofstream output(temporary, std::ios::trunc);
            output << json.dump(2) << '\n';
            if (!output) { error = "cannot write " + temporary.string(); return false; }
        }
        std::filesystem::rename(temporary, file, ec); // atomic replace: a crash never leaves a half-written config
        if (ec) { error = ec.message(); return false; }
        return true;
    } catch (std::exception const& e) {
        error = e.what();
        return false;
    }
}

} // namespace animated_mojang
