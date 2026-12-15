#pragma once

#include "minsa/api/Global.h"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

struct AAssetManager;

/// Serves the game's APK assets from somewhere else: the active resource packs, storage
/// or memory. Files the APK does not have are served too. When several rules match a
/// path, the newest one wins and older ones are tried if it has no replacement.
///
/// APK paths are written without the leading "assets/", e.g. "renderer/materials/".
namespace minsa::assets {

enum class Source : std::uint8_t {
    ResourcePack, ///< path inside the active resource-pack stack
    External,     ///< file system path; relative paths are under /storage/emulated/0
};
enum class BlockMode : std::uint8_t {
    Null,  ///< the game sees no such asset
    Empty, ///< the game sees an empty file
};
using RuleId = std::uint64_t; ///< 0 means the rule was rejected

/// Rewrites a replacement before the game reads it. nullopt keeps the bytes unchanged.
using Transform = std::function<std::optional<std::string>(AAssetManager* assets, std::string_view apkPath,
                                                           std::string_view data)>;

MINSA_API RuleId redirectFolder(std::string_view apkFolder, std::string_view target,
                                Source source = Source::ResourcePack, bool recursive = true,
                                Transform transform = {});
MINSA_API RuleId redirectFile(std::string_view apkPath, std::string_view target,
                              Source source = Source::ResourcePack, Transform transform = {});
MINSA_API RuleId addMemoryAsset(std::string_view apkPath, std::string data);
/// Hides a file, or everything below a folder.
MINSA_API RuleId block(std::string_view apkPath, BlockMode mode = BlockMode::Null, bool recursive = true);

/// Decides which APK paths a patch applies to (path without the leading "assets/").
using PathMatcher = std::function<bool(std::string_view apkPath)>;
/// Rewrites the bytes the game is about to read for every path `match` accepts: the APK's own copy, or the
/// replacement a redirect/memory rule supplies for it. `patch` gets the current bytes (the transform's
/// `assets` argument is the game's AAssetManager) and returns nullopt to keep them. Patches run after all
/// replacement rules, newest first. Use it for files whose name is not known in advance, e.g. `index-<hash>.js`.
MINSA_API RuleId patchMatching(PathMatcher match, Transform patch);
MINSA_API bool remove(RuleId rule);
MINSA_API void clear();

/// Hooks libminecraftpe.so. Call early: resource packs can only be read when this runs
/// before the game creates its ResourcePackManager.
MINSA_API bool install();
MINSA_NDAPI bool installed();

} // namespace minsa::assets
