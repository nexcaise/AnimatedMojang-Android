#pragma once

#include "mod/Config.h"

#include <filesystem>
#include <string>

namespace animated_mojang {

enum class ConfigLoad { Missing, Loaded, Migrated, Invalid };

// Reads config.json into `config` (unknown/missing keys keep their defaults, values are clamped like on Windows).
// `Migrated` means the file was older than schema 5 or had to be corrected: the caller should save it again.
ConfigLoad loadConfigFile(std::filesystem::path const& file, Config& config, std::string& error);
bool saveConfigFile(std::filesystem::path const& file, Config const& config, std::string& error);

} // namespace animated_mojang
