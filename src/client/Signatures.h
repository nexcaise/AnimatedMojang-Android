#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "minsa/api/memory/Memory.h"
#include "minsa/api/memory/Signature.h"

namespace animated_mojang::client::signatures {

inline constexpr std::string_view MinecraftLibrary = "libminecraftpe.so";
inline constexpr std::string_view GlClear = "glClear";
inline constexpr std::string_view GlColorMask = "glColorMask";
inline constexpr std::string_view EglSwapBuffers = "eglSwapBuffers";

// ---------------------------------------------------------------------------
// FIXED targets for Minecraft Bedrock Android arm64-v8a 1.26.70 and 1.26.71 (every pattern below matches exactly one
// place in both builds, and in both it is the same function).
// Every function has exactly ONE byte signature; there are no fallback
// candidates. When a game update moves something, that hook is skipped and
// the reason is written to the log; edit the value here.
//
// How the patterns are built (so they can be regenerated for the next build):
//   * Each pattern is the first instructions of the function, taken from
//     libminecraftpe.so 1.26.70 and verified to match EXACTLY ONE place in it
//     (Minsa returns the first hit, so a non-unique pattern would hook the
//     wrong function).
//   * Every instruction whose encoding depends on where the code or the data
//     lives is wildcarded: bl / b / b.cond / cbz / cbnz / tbz / tbnz, adr / adrp,
//     literal loads, and the add / ldr / str that use an adrp result (the page
//     offset of a global). These bytes change on every relink even when the
//     source code is identical, which is what made the previous patterns fragile.
//   * Register numbers, frame sizes and struct offsets are kept: they identify
//     the function.
//   * Check the file against a libminecraftpe.so with:
//       python3 tools/check_signatures.py path/to/libminecraftpe.so
//
// Why no vtable (class symbol + slot index) targets: the RTTI names of the hooked
// classes are stripped from libminecraftpe.so 1.26.70, so Minsa's RTTI-based vtable
// lookup (minsa::memory::findVtable / vtableSlot()) cannot find them. The eleven
// virtual functions are therefore matched by the byte pattern of their own prologue.
// ---------------------------------------------------------------------------

// ---- Lambda bodies / free functions ---------------------------------------

inline constexpr std::string_view GetTechStack =
    R"sig(FD 7B BD A9 F5 0B 00 F9 F4 4F 02 A9 FD 03 00 91 F4 03 01 AA F5 03 00 AA ?? ?? ?? ?? ?? ?? ?? ?? F3 03 00 AA 00 1C 40 F9 ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? 1F 04 00 71 ?? ?? ?? ?? E0 03 1F 2A F4 4F 42 A9 F5 0B 40 F9 FD 7B C3 A8 C0 03 5F D6)sig";

inline constexpr std::string_view PlayButton =
    R"sig(FF C3 02 D1 FD 7B 07 A9 F7 43 00 F9 F6 57 09 A9 F4 4F 0A A9 FD C3 01 91 56 D0 3B D5 ?? ?? ?? ?? ?? ?? ?? ?? C8 16 40 F9 02 04 80 52 A8 83 1F F8 13 04 40 F9 E0 23 00 91 74 6E 44 F9 ?? ?? ?? ?? 00 E4 00 6F)sig";

// Fallback for PlayButton, tried only when the pattern above does not resolve. The prologue (frame size,
// saved registers, adrp/add of the button-name string) is wildcarded entirely, so it still matches when the
// build allocates the frame differently or the first instructions of the function were already patched by
// another hook. It is anchored on the body instead: the "mov w2, #0x20" (length of the 32-character
// button name "MainMenuScreen_PlayButton_JSONUI") and the telemetry call set-up that follow. It matches
// the Play handler at exactly one address in 1.26.70 and also in 1.26.66.
inline constexpr std::string_view PlayButtonFallback =
    R"sig(?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? C8 16 40 F9 02 04 80 52 A8 83 1F F8 13 04 40 F9 E0 23 00 91 74 6E 44 F9 ?? ?? ?? ?? 00 E4 00 6F 08 F0 A7 52 E8 43 00 B9 E0 03 01 AD E1 23 00 91 E2 83 00 91)sig";

inline constexpr std::string_view SettingsButton =
    R"sig(FF 43 02 D1 FD 7B 06 A9 F6 57 07 A9 F4 4F 08 A9 FD 83 01 91 56 D0 3B D5 ?? ?? ?? ?? ?? ?? ?? ?? C8 16 40 F9 82 04 80 52 A8 83 1F F8 13 04 40 F9 E0 23 00 91 74 6E 44 F9 ?? ?? ?? ?? 00 E4 00 6F 08 F0 A7 52)sig";

inline constexpr std::string_view RealmsButton =
    R"sig(FF 43 02 D1 FD 7B 06 A9 F6 57 07 A9 F4 4F 08 A9 FD 83 01 91 56 D0 3B D5 C8 16 40 F9 A8 83 1F F8 13 04 40 F9 E0 03 13 AA ?? ?? ?? ?? ?? ?? ?? ?? 74 6E 44 F9 ?? ?? ?? ?? ?? ?? ?? ?? E0 23 00 91 42 04 80 52 ?? ?? ?? ?? 00 E4 00 6F)sig";

inline constexpr std::string_view DressingRoomButton =
    R"sig(FF 43 02 D1 FD 7B 06 A9 F6 57 07 A9 F4 4F 08 A9 FD 83 01 91 56 D0 3B D5 ?? ?? ?? ?? ?? ?? ?? ?? C8 16 40 F9 02 05 80 52 A8 83 1F F8 13 04 40 F9 E0 23 00 91 74 6E 44 F9 ?? ?? ?? ?? 00 E4 00 6F 08 F0 A7 52 E8 43 00 B9 E0 03 01 AD E1 23 00 91 E2 83 00 91 E0 03 14 AA ?? ?? ?? ?? F4 1B 40 F9 ?? ?? ?? ?? E0 13 40 F9 FF 13 00 F9 ?? ?? ?? ?? ?? ?? ?? ?? E8 23 40 39 ?? ?? ?? ?? E0 0F 40 F9 ?? ?? ?? ?? 60 6E 44 F9)sig";

inline constexpr std::string_view SkinsMenuButton =
    R"sig(FF 83 03 D1 FD 7B 0B A9 F6 57 0C A9 F4 4F 0D A9 FD C3 02 91 56 D0 3B D5 ?? ?? ?? ?? ?? ?? ?? ?? C8 16 40 F9 A2 04 80 52 A8 83 1F F8 13 04 40 F9 E0 03 01 91 74 6E 44 F9 ?? ?? ?? ?? 00 E4 00 6F 08 F0 A7 52)sig";

inline constexpr std::string_view MarketplaceButton =
    R"sig(FF C3 03 D1 FD 7B 0B A9 F7 63 00 F9 F6 57 0D A9 F4 4F 0E A9 FD C3 02 91 56 D0 3B D5 ?? ?? ?? ?? ?? ?? ?? ?? C8 16 40 F9 E2 04 80 52 A8 83 1F F8 13 04 40 F9 E0 03 01 91 74 6E 44 F9 ?? ?? ?? ?? 00 E4 00 6F)sig";

inline constexpr std::string_view AchievementsButton =
    R"sig(FF 43 02 D1 FD 7B 06 A9 F6 57 07 A9 F4 4F 08 A9 FD 83 01 91 56 D0 3B D5 ?? ?? ?? ?? ?? ?? ?? ?? C8 16 40 F9 02 05 80 52 A8 83 1F F8 13 04 40 F9 E0 23 00 91 74 6E 44 F9 ?? ?? ?? ?? 00 E4 00 6F 08 F0 A7 52 E8 43 00 B9 E0 03 01 AD E1 23 00 91 E2 83 00 91 E0 03 14 AA ?? ?? ?? ?? F4 1B 40 F9 ?? ?? ?? ?? E0 13 40 F9 FF 13 00 F9 ?? ?? ?? ?? ?? ?? ?? ?? E8 23 40 39 ?? ?? ?? ?? E0 0F 40 F9 ?? ?? ?? ?? 60 F2 44 F9)sig";

inline constexpr std::string_view FeedbackButton =
    R"sig(FF 43 07 D1 FD 7B 17 A9 FC 6F 18 A9 FA 67 19 A9 F8 5F 1A A9 F6 57 1B A9 F4 4F 1C A9 FD C3 05 91 57 D0 3B D5 ?? ?? ?? ?? ?? ?? ?? ?? E8 16 40 F9 82 04 80 52 F5 43 02 91 A8 83 1F F8 14 04 40 F9)sig";

inline constexpr std::string_view SignInButton =
    R"sig(FF 43 02 D1 FD 7B 06 A9 F6 57 07 A9 F4 4F 08 A9 FD 83 01 91 55 D0 3B D5 ?? ?? ?? ?? ?? ?? ?? ?? A8 16 40 F9 42 04 80 52 A8 83 1F F8 13 04 40 F9 E0 23 00 91 74 6E 44 F9 ?? ?? ?? ?? 00 E4 00 6F 08 F0 A7 52)sig";

inline constexpr std::string_view MenuExit =
    R"sig(FD 7B BE A9 F3 0B 00 F9 FD 03 00 91 09 04 40 F9 F3 03 08 AA 20 6D 44 F9 ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? 1F 00 00 72 0A 02 80 52 4B 03 80 52 21 11 88 9A 62 11 8A 9A E0 03 13 AA F3 0B 40 F9 FD 7B C2 A8)sig";

// OreUI router: navigate(Router* self, std::string const& route, RouteHistoryAction action).
// Every OreUI page push funnels through here (Profile, Inbox, Social drawer, Achievements, ...),
// including pages that have no dedicated StartMenu button handler. The first argument after
// `this` is the route string ("/inbox", "/profile", "/friends-drawer", ...).
// 1.26.70 changed the register allocation of the prologue (tpidr_el0 now lives in x22).

inline constexpr std::string_view RouteNavigate =
    R"sig(FF 83 06 D1 FD 7B 16 A9 FC 5F 17 A9 F6 57 18 A9 F4 4F 19 A9 FD 83 05 91 56 D0 3B D5 F4 03 00 AA F5 03 02 2A C8 16 40 F9 A8 83 1F F8 00 38 40 F9 08 00 40 F9 09 0D 40 F9)sig";

// ---- Virtual functions (matched by the prologue of their implementation) -----

// StartMenuScreenController::onOpen
inline constexpr std::string_view StartMenuOnOpen =
    R"sig(FF 03 03 D1 FD 7B 07 A9 F9 43 00 F9 F8 5F 09 A9 F6 57 0A A9 F4 4F 0B A9 FD C3 01 91 56 D0 3B D5 ?? ?? ?? ?? ?? ?? ?? ?? C8 16 40 F9 F3 03 00 AA E0 03 15 AA A8 83 1F F8 ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? E8 02 40 39 ?? ?? ?? ?? ?? ?? ?? ?? 38 00 80 52)sig";

// StartMenuScreenController::tick
inline constexpr std::string_view StartMenuTick =
    R"sig(FD 7B BA A9 FC 6F 01 A9 FA 67 02 A9 F8 5F 03 A9 F6 57 04 A9 F4 4F 05 A9 FD 03 00 91 FF 43 16 D1 57 D0 3B D5 F3 03 00 AA E8 16 40 F9 A8 83 1E F8 08 84 6B 39 ?? ?? ?? ?? 60 F2 44 F9)sig";

// ProgressBarRenderer::render
inline constexpr std::string_view ProgressBar =
    R"sig(FF 03 05 D1 EF 3B 0A 6D ED 33 0B 6D EB 2B 0C 6D E9 23 0D 6D FD 7B 0E A9 FC 6F 0F A9 FA 67 10 A9 F8 5F 11 A9 F6 57 12 A9 F4 4F 13 A9 FD 83 03 91 55 D0 3B D5 F8 03 00 AA)sig";

// InGamePlayScreen::render
inline constexpr std::string_view InGameHud =
    R"sig(FF C3 01 D1 FD 7B 03 A9 F8 5F 04 A9 F6 57 05 A9 F4 4F 06 A9 FD C3 00 91 58 D0 3B D5 F4 03 02 AA F3 03 01 AA 08 17 40 F9 F5 03 00 AA A8 83 1F F8 ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? ?? D7 1B 98 52 ?? ?? ?? ?? ?? ?? ?? ?? E0 23 00 91)sig";

// ClientInstance::requestLeaveGame(bool, bool)
inline constexpr std::string_view LeaveGame =
    R"sig(FF C3 04 D1 FD 7B 0E A9 FC 67 0F A9 F8 5F 10 A9 F6 57 11 A9 F4 4F 12 A9 FD 83 03 91 58 D0 3B D5 F7 03 02 2A F5 03 00 AA 08 17 40 F9 F4 03 01 2A A8 83 1F F8 08 B0 40 F9)sig";

// ClientInstance::update(bool, bool) -> bool
inline constexpr std::string_view ClientUpdate =
    R"sig(E8 0F 19 FC FD 7B 01 A9 FC 6F 02 A9 FA 67 03 A9 F8 5F 04 A9 F6 57 05 A9 F4 4F 06 A9 FD 43 00 91 FF 03 13 D1 59 D0 3B D5 DA 1B 98 52 F5 03 02 2A 28 17 40 F9 F4 03 01 2A)sig";

// ClientInstance::getScreenName() const -> std::string (only resolved, called through the saved instance)
inline constexpr std::string_view ClientGetScreenName =
    R"sig(FF 03 01 D1 FD 7B 02 A9 F4 4F 03 A9 FD 83 00 91 54 D0 3B D5 F3 03 08 AA E8 03 00 91 89 16 40 F9 A9 83 1F F8 09 00 40 F9 29 4D 43 F9 20 01 3F D6 E8 03 40 F9 ?? ?? ?? ?? 08 01 40 39 ?? ?? ?? ?? E0 0B 40 F9 08 00 40 F9 09 B5 40 F9)sig";

// PanoramaRenderer::render
inline constexpr std::string_view Panorama =
    R"sig(ED 33 B7 6D EB 2B 01 6D E9 23 02 6D FD 7B 03 A9 FC 23 00 F9 FA 67 05 A9 F8 5F 06 A9 F6 57 07 A9 F4 4F 08 A9 FD C3 00 91 FF 83 13 D1 59 D0 3B D5 F3 03 00 AA E0 03 03 AA)sig";

// CubemapBackgroundScreen::render
inline constexpr std::string_view Cubemap =
    R"sig(FF 83 03 D1 FD 7B 08 A9 FC 6F 09 A9 FA 67 0A A9 F8 5F 0B A9 F6 57 0C A9 F4 4F 0D A9 FD 03 02 91 5B D0 3B D5 ?? ?? ?? ?? ?? ?? ?? ?? 68 17 40 F9 F4 03 00 AA DC 1B 98 52 E0 03 16 AA F3 03 01 AA)sig";

// DirectoryPackAccessStrategy::getAsset
inline constexpr std::string_view DirectoryPack =
    R"sig(FD 7B BB A9 FC 67 01 A9 F8 5F 02 A9 F6 57 03 A9 F4 4F 04 A9 FD 03 00 91 FF 07 40 D1 FF 43 02 D1 58 D0 3B D5 F3 03 02 AA F5 03 01 AA 08 17 40 F9 F4 03 00 AA A8 83 1F F8)sig";

// ZipPackAccessStrategy::getAsset
inline constexpr std::string_view ZipPack =
    R"sig(FD 7B BC A9 FC 5F 01 A9 F6 57 02 A9 F4 4F 03 A9 FD 03 00 91 FF C3 10 D1 57 D0 3B D5 F4 03 02 AA F5 03 01 AA E8 16 40 F9 F3 03 00 AA A8 83 1F F8 48 00 40 39 ?? ?? ?? ?? 9F 02 00 79)sig";

// Result of resolving one hook target. On failure `address` is 0 and `failure`
// holds a human readable reason that Client.cpp writes to the log.
struct Resolution {
    minsa::memory::Address address = 0;
    std::string source;   // how it was found (for the success log)
    std::string failure;  // why it was not found (for the failure log)
    explicit operator bool() const noexcept { return address != 0; }
};

struct Resolved {

    Resolution getTechStack;
    Resolution playButton;
    Resolution settingsButton;
    Resolution realmsButton;
    Resolution dressingRoomButton;
    Resolution skinsMenuButton;
    Resolution marketplaceButton;
    Resolution achievementsButton;
    Resolution feedbackButton;
    Resolution signInButton;
    Resolution menuExit;
    Resolution routeNavigate;
    Resolution startMenuOnOpen;
    Resolution startMenuTick;
    Resolution progressBar;
    Resolution inGameHud;
    Resolution leaveGame;
    Resolution clientUpdate;
    Resolution clientGetScreenName;
    Resolution panorama;
    Resolution cubemap;
    Resolution directoryPack;
    Resolution zipPack;

    std::size_t matchedCount() const noexcept {
        std::size_t count = 0;
        for (const auto* r : {

            &getTechStack,
            &playButton,
            &settingsButton,
            &realmsButton,
            &dressingRoomButton,
            &skinsMenuButton,
            &marketplaceButton,
            &achievementsButton,
            &feedbackButton,
            &signInButton,
            &menuExit,
            &routeNavigate,
            &startMenuOnOpen,
            &startMenuTick,
            &progressBar,
            &inGameHud,
            &leaveGame,
            &clientUpdate,
            &clientGetScreenName,
            &panorama,
            &cubemap,
            &directoryPack,
            &zipPack}) {
            if (r->address != 0) ++count;
        }
        return count;
    }
};

// Resolves ONE pattern with minsa::memory::resolveSignature() (first match in the executable
// segments of `library`; 0 when nothing matches).
inline Resolution resolveOne(std::string_view library, std::string_view pattern) {
    Resolution r;
    const minsa::memory::Address address =
        minsa::memory::resolveSignature(library, pattern, minsa::memory::Scan::Executable);
    if (address != 0) {
        r.address = address;
        r.source = "signature";
        return r;
    }
    r.failure = "signature not found in the executable region of " + std::string(MinecraftLibrary)
        + " (this is not the 1.26.70 / 1.26.71 build these patterns were made for, or the code changed; run tools/check_signatures.py against the exact libminecraftpe.so). Pattern: " + std::string(pattern);
    return r;
}

// Same as resolveOne(), but tries `fallback` when `primary` does not resolve.
inline Resolution resolveOneWithFallback(std::string_view library, std::string_view primary, std::string_view fallback) {
    Resolution r = resolveOne(library, primary);
    if (r) return r;
    const minsa::memory::Address address =
        minsa::memory::resolveSignature(library, fallback, minsa::memory::Scan::Executable);
    if (address != 0) {
        r.address = address;
        r.source = "signature (fallback)";
        r.failure.clear();
        return r;
    }
    r.failure += " | fallback pattern also not found: " + std::string(fallback);
    return r;
}

inline Resolved resolveAll(std::string_view library) {
    Resolved result;

    result.getTechStack = resolveOne(library, GetTechStack);
    result.playButton = resolveOneWithFallback(library, PlayButton, PlayButtonFallback);
    result.settingsButton = resolveOne(library, SettingsButton);
    result.realmsButton = resolveOne(library, RealmsButton);
    result.dressingRoomButton = resolveOne(library, DressingRoomButton);
    result.skinsMenuButton = resolveOne(library, SkinsMenuButton);
    result.marketplaceButton = resolveOne(library, MarketplaceButton);
    result.achievementsButton = resolveOne(library, AchievementsButton);
    result.feedbackButton = resolveOne(library, FeedbackButton);
    result.signInButton = resolveOne(library, SignInButton);
    result.menuExit = resolveOne(library, MenuExit);
    result.routeNavigate = resolveOne(library, RouteNavigate);
    result.startMenuOnOpen = resolveOne(library, StartMenuOnOpen);
    result.startMenuTick = resolveOne(library, StartMenuTick);
    result.progressBar = resolveOne(library, ProgressBar);
    result.inGameHud = resolveOne(library, InGameHud);
    result.leaveGame = resolveOne(library, LeaveGame);
    result.clientUpdate = resolveOne(library, ClientUpdate);
    result.clientGetScreenName = resolveOne(library, ClientGetScreenName);
    result.panorama = resolveOne(library, Panorama);
    result.cubemap = resolveOne(library, Cubemap);
    result.directoryPack = resolveOne(library, DirectoryPack);
    result.zipPack = resolveOne(library, ZipPack);
    return result;
}

} // namespace animated_mojang::client::signatures
