#include "runtime/StartupSound.h"

#include "mod/MyMod.h"

#include "minsa/api/memory/Hook.h"
#include "minsa/api/memory/Symbol.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace animated_mojang::audio {
namespace {

auto& logger() { return my_mod::MyMod::getInstance().getLogger(); }

// FMOD 2.03 (the libfmod.so shipped with the game reports "0x00020315"). The header version is only compared by
// product/major/minor; the game's own System::getVersion value is preferred once its system has been captured.
constexpr std::uint32_t kFallbackHeaderVersion = 0x00020315;
constexpr std::uint32_t kModeSample2D = 0x1 /*LOOP_OFF*/ | 0x8 /*2D*/ | 0x100 /*CREATESAMPLE*/;

using FmodResult = int; // FMOD_RESULT, 0 = FMOD_OK

// FMOD's C++ API is a set of non-virtual member functions; on AArch64 they are called like free functions that take
// `this` first, so they can be used through plain function pointers resolved from libfmod.so.
struct Fmod {
    FmodResult (*systemCreate)(void** system, std::uint32_t headerVersion) = nullptr; // FMOD_System_Create (C API)
    FmodResult (*init)(void* system, int maxChannels, std::uint32_t flags, void* extra) = nullptr;
    FmodResult (*update)(void* system) = nullptr;
    FmodResult (*systemRelease)(void* system) = nullptr;
    FmodResult (*createSound)(void* system, char const* path, std::uint32_t mode, void* exinfo, void** sound) = nullptr;
    FmodResult (*playSound)(void* system, void* sound, void* group, bool paused, void** channel) = nullptr;
    FmodResult (*soundRelease)(void* sound) = nullptr;
    FmodResult (*setVolume)(void* control, float volume) = nullptr;
    FmodResult (*getVolume)(void* control, float* volume) = nullptr;
    FmodResult (*isPlaying)(void* control, bool* playing) = nullptr;
    FmodResult (*stop)(void* control) = nullptr;
    FmodResult (*setPaused)(void* control, bool paused) = nullptr;
    FmodResult (*getMasterChannelGroup)(void* system, void** group) = nullptr;
    FmodResult (*getVersion)(void* system, std::uint32_t* version, std::uint32_t* build) = nullptr;
    bool resolved = false;
};

Fmod sFmod;

template <typename Fn>
bool resolve(Fn& out, char const* name) {
    out = reinterpret_cast<Fn>(minsa::memory::resolveSymbol("libfmod.so", name));
    if (!out) logger().warn("[AnimatedMojang] FMOD symbol missing: ", name);
    return out != nullptr;
}

bool resolveFmod() {
    if (sFmod.resolved) return true;
    Fmod f;
    const bool ok = resolve(f.systemCreate, "FMOD_System_Create") && resolve(f.init, "_ZN4FMOD6System4initEijPv")
        && resolve(f.update, "_ZN4FMOD6System6updateEv") && resolve(f.systemRelease, "_ZN4FMOD6System7releaseEv")
        && resolve(f.createSound, "_ZN4FMOD6System11createSoundEPKcjP22FMOD_CREATESOUNDEXINFOPPNS_5SoundE")
        && resolve(f.playSound, "_ZN4FMOD6System9playSoundEPNS_5SoundEPNS_12ChannelGroupEbPPNS_7ChannelE")
        && resolve(f.soundRelease, "_ZN4FMOD5Sound7releaseEv")
        && resolve(f.setVolume, "_ZN4FMOD14ChannelControl9setVolumeEf")
        && resolve(f.getVolume, "_ZN4FMOD14ChannelControl9getVolumeEPf")
        && resolve(f.isPlaying, "_ZN4FMOD14ChannelControl9isPlayingEPb")
        && resolve(f.stop, "_ZN4FMOD14ChannelControl4stopEv")
        && resolve(f.setPaused, "_ZN4FMOD14ChannelControl9setPausedEb")
        && resolve(f.getMasterChannelGroup, "_ZN4FMOD6System21getMasterChannelGroupEPPNS_12ChannelGroupE")
        && resolve(f.getVersion, "_ZN4FMOD6System10getVersionEPjS1_");
    if (!ok) return false;
    f.resolved = true;
    sFmod = f;
    return true;
}

// ---- the game's FMOD system and channel groups, captured by GOT hooks in libminecraftpe.so --------------------------
std::atomic<void*> sGameSystem{nullptr};
std::mutex sGroupsMutex;
std::vector<std::pair<std::string, void*>> sGroups;

using UpdateFn = FmodResult (*)(void*);
using CreateGroupFn = FmodResult (*)(void*, char const*, void**);
UpdateFn sOriginalUpdate = nullptr;
CreateGroupFn sOriginalCreateGroup = nullptr;

FmodResult Hooked_SystemUpdate(void* system) {
    if (system && sGameSystem.load(std::memory_order_relaxed) != system) sGameSystem.store(system);
    return sOriginalUpdate ? sOriginalUpdate(system) : 0;
}

FmodResult Hooked_CreateChannelGroup(void* system, char const* name, void** group) {
    const FmodResult result = sOriginalCreateGroup ? sOriginalCreateGroup(system, name, group) : -1;
    if (result == 0 && group && *group && name) {
        if (system) sGameSystem.store(system);
        std::lock_guard lock(sGroupsMutex);
        sGroups.emplace_back(name, *group);
    }
    return result;
}

bool isMusicGroup(std::string const& name) {
    std::string lower = name;
    std::transform(lower.begin(), lower.end(), lower.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return lower.find("music") != std::string::npos;
}

// ---- our own FMOD system ------------------------------------------------------------------------------------------
void* sSystem = nullptr;
void* sSound = nullptr;
void* sChannel = nullptr;
std::string sLoadedFile;
bool sFailed = false;
// fade-out
double sFadeStartMs = -1, sFadeDurationMs = 0;
float sFadeFromVolume = 1;
double sNowMs = 0;
// music hold
bool sHolding = false;
bool sWarnedNoMusic = false;

bool channelPlaying() {
    if (!sChannel || !sFmod.resolved) return false;
    bool playing = false;
    if (sFmod.isPlaying(sChannel, &playing) != 0) {
        sChannel = nullptr; // invalid handle: the sound ended and FMOD recycled the channel
        return false;
    }
    return playing;
}

} // namespace

void installGameAudioHooks() {
    static bool installed = false;
    if (installed) return;
    installed = true;
    using minsa::memory::Address;
    const bool update = minsa::memory::hookGOT("libminecraftpe.so", "_ZN4FMOD6System6updateEv",
        reinterpret_cast<Address>(&Hooked_SystemUpdate), reinterpret_cast<Address*>(&sOriginalUpdate));
    const bool groups = minsa::memory::hookGOT("libminecraftpe.so", "_ZN4FMOD6System18createChannelGroupEPKcPPNS_12ChannelGroupE",
        reinterpret_cast<Address>(&Hooked_CreateChannelGroup), reinterpret_cast<Address*>(&sOriginalCreateGroup));
    logger().info("[AnimatedMojang] Game audio hooks: System::update ", update ? "ok" : "unavailable",
                  ", System::createChannelGroup ", groups ? "ok" : "unavailable",
                  " (volume follows the game; menu music hold needs both).");
}

bool prepare(std::filesystem::path const& file) {
    if (sFailed) return false;
    if (sSystem && sSound && sLoadedFile == file.string()) return true;
    if (!resolveFmod()) { sFailed = true; return false; }
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error)) {
        logger().warn("[AnimatedMojang] Startup sound file not found: ", file.string());
        sFailed = true;
        return false;
    }
    shutdown();
    std::uint32_t version = kFallbackHeaderVersion, build = 0;
    if (void* game = sGameSystem.load()) sFmod.getVersion(game, &version, &build);
    FmodResult r = sFmod.systemCreate(&sSystem, version);
    if (r != 0 || !sSystem) {
        logger().warn("[AnimatedMojang] FMOD_System_Create failed (", r, ", header 0x", std::hex, version, std::dec, "); no startup sound.");
        sSystem = nullptr;
        sFailed = true;
        return false;
    }
    r = sFmod.init(sSystem, 4, 0, nullptr);
    if (r == 0) r = sFmod.createSound(sSystem, file.string().c_str(), kModeSample2D, nullptr, &sSound);
    if (r != 0 || !sSound) {
        logger().warn("[AnimatedMojang] Startup sound could not be prepared (FMOD result ", r, "); continuing silently.");
        sFmod.systemRelease(sSystem);
        sSystem = nullptr;
        sSound = nullptr;
        sFailed = true;
        return false;
    }
    sLoadedFile = file.string();
    logger().info("[AnimatedMojang] Startup sound ready: ", file.filename().string());
    return true;
}

bool start(float volume) {
    if (!sSystem || !sSound) return false;
    void* channel = nullptr;
    if (sFmod.playSound(sSystem, sSound, nullptr, true, &channel) != 0 || !channel) return false;
    float gameVolume = 1.f;
    if (void* game = sGameSystem.load()) {
        void* master = nullptr;
        if (sFmod.getMasterChannelGroup(game, &master) == 0 && master) sFmod.getVolume(master, &gameVolume);
    }
    const float finalVolume = std::clamp(volume, 0.f, 1.f) * std::clamp(gameVolume, 0.f, 1.f);
    sFmod.setVolume(channel, finalVolume);
    sFmod.setPaused(channel, false);
    sChannel = channel;
    sFadeStartMs = -1;
    sFadeFromVolume = finalVolume;
    return true;
}

bool playing() { return channelPlaying() && sFadeStartMs < 0; }

void fadeOut(double durationMs) {
    if (!channelPlaying() || sFadeStartMs >= 0) return;
    float current = sFadeFromVolume;
    sFmod.getVolume(sChannel, &current);
    sFadeFromVolume = current;
    sFadeDurationMs = std::max(1.0, durationMs);
    sFadeStartMs = sNowMs;
}

void update(double nowMs) {
    sNowMs = nowMs;
    if (sSystem && sFmod.resolved) sFmod.update(sSystem);
    if (sFadeStartMs >= 0 && sChannel) {
        const double t = std::clamp((nowMs - sFadeStartMs) / sFadeDurationMs, 0.0, 1.0);
        if (t >= 1.0) {
            sFmod.stop(sChannel);
            sChannel = nullptr;
            sFadeStartMs = -1;
        } else {
            sFmod.setVolume(sChannel, sFadeFromVolume * static_cast<float>(1.0 - t));
        }
    }
}

void holdMenuMusic(bool hold) {
    if (hold == sHolding) return;
    if (!sFmod.resolved && !resolveFmod()) return;
    std::vector<void*> targets;
    {
        std::lock_guard lock(sGroupsMutex);
        for (auto const& [name, group] : sGroups)
            if (isMusicGroup(name)) targets.push_back(group);
    }
    if (targets.empty() && hold && !sWarnedNoMusic) {
        sWarnedNoMusic = true;
        std::string names;
        {
            std::lock_guard lock(sGroupsMutex);
            for (auto const& entry : sGroups) names += (names.empty() ? "" : ", ") + entry.first;
        }
        logger().warn("[AnimatedMojang] holdMenuMusic: no FMOD channel group named like \"music\" was seen (groups: ",
                      names.empty() ? "none" : names, "); the menu music is not held.");
    }
    for (void* group : targets) sFmod.setPaused(group, hold);
    sHolding = hold;
}

void shutdown() {
    if (sHolding) holdMenuMusic(false);
    if (sFmod.resolved) {
        if (sChannel && channelPlaying()) sFmod.stop(sChannel);
        if (sSound) sFmod.soundRelease(sSound);
        if (sSystem) sFmod.systemRelease(sSystem);
    }
    sChannel = nullptr;
    sSound = nullptr;
    sSystem = nullptr;
    sLoadedFile.clear();
    sFadeStartMs = -1;
}

} // namespace animated_mojang::audio
