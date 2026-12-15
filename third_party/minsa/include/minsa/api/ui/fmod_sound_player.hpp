#pragma once

#include "minsa/api/Global.h"

#include "minsa/api/ui/ui.hpp"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#if !defined(MINSA_HAS_FMOD)
#  error "FmodSoundPlayer is available only when Minsa is built with -DMINSA_ENABLE_FMOD=ON."
#endif

namespace minsa::ui {

// FMOD Core API adapter. The app must pass FMOD_VERSION from the official
// FMOD header version that matches the linked libfmod.so. This avoids guessing
// a header version from a stripped runtime binary.
class MINSA_API FmodSoundPlayer final : public SoundPlayer {
public:
    FmodSoundPlayer();
    ~FmodSoundPlayer() override;
    FmodSoundPlayer(const FmodSoundPlayer&) = delete;
    FmodSoundPlayer& operator=(const FmodSoundPlayer&) = delete;
    FmodSoundPlayer(FmodSoundPlayer&&) noexcept;
    FmodSoundPlayer& operator=(FmodSoundPlayer&&) noexcept;

    bool initialize(std::uint32_t fmodHeaderVersion,
                    int maxChannels = 64,
                    std::uint32_t initFlags = 0);
    bool loadSound(std::string_view soundId, std::string_view filePath);
    bool unloadSound(std::string_view soundId);
    void update();
    void shutdown() noexcept;

    void play(std::string_view soundId, float volume, float pitch) override;
    bool isInitialized() const noexcept;
    std::uint32_t runtimeVersion() const noexcept;
    std::string lastError() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace minsa::ui
