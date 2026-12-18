# Animated Mojang — Minsa Edition

Native Android ARM64 port of Animated Mojang, using **Minsa** for inline and GOT hooks. Targets Minecraft Bedrock **1.26.70** and **1.26.71**.

## Features

Behaviour, timings, camera poses and configuration follow the Windows build (Animated-Mojang, config schema 5):

- **Mojang Studios intro** once loading has finished: the 79-frame animated logo and the STUDIOS text over the loading picture, startup sound, then the opening flight. The flight dives past the finished Mojang card (`mojangCardDive`); the loading picture hangs in the cave as a plane that the camera flies through.
- **Opening and title**: 3D cave flight from the loading picture, the 69-frame animated Minecraft title from 1.88 s, buttons revealed at 2.7 s and faded in until 3.2 s (linear), exactly like Windows.
- **Camera vistas** for the main menu, world list, settings, dressing room, Realms and Marketplace with the Windows poses and 500 ms transitions; routes are mapped with the Windows route table.
- **Cave particles**: flames and smoke of the soul torches and the lit furnace (`normal_cave.particles`), occluded by the cave like on Windows.
- **Startup sound** (`resources/sounds/animated_mojang/startup.ogg`) through FMOD, scaled by the game's volume, and **menu music hold** while the intro plays.
- **Skip**: the Android Back key skips the intro and the opening (the equivalent of Escape on Windows).
- **Mod Menu**: every option is registered with the Minsa Mod Menu and applied live; changes are written back to `config.json`.
- Cave rendering with **Vulkan, falling back to OpenGL ES** (see Renderer), main-menu only (paused in-world).
- Progressive title texture upload and GPU resource eviction, EGL context-loss recovery, render-thread GL cleanup.
- Minsa signature-scanned inline hooks and Minsa GOT hooks for graphics entry points. No resource pack required.

### Differences from the Windows build

| Windows | Android |
|---|---|
| Escape skips the intro | Back key (`MainActivity.nativeBackPressed` hook) |
| Native UI textures/controls draw the title and intro | The mod draws them itself with OpenGL ES inside the game's frame; the vanilla title is hidden by intercepting its texture |
| `restyleLoadingProgress`, `titleControlNames` | Not available: they act on the Windows build's native progress-bar and title controls. They are not part of the Android config |
| Game volume from the sound options | Multiplied by the game's FMOD master volume |
| Menu music paused through the sound engine | The game's FMOD channel groups whose name contains "music" are paused; the log lists the groups if none matched |
| `renderer` (does not exist) | Android only: `"vulkan"` / `"opengles"` |
| Intro pictures 3840x2160 / 6000x1032 | Re-baked by `tools/bake_mojang_intro.py` (1920x1080, 2 logo pages) so every GPU can hold them |

Removed from the previous Android version because the Windows build does not have it: the replacement logo on `pause_screen` and on the world saving/loading progress screens, the Profile/Inbox camera vistas, the 900 ms shortest-yaw camera transitions, the 6 s title/button timeline and its smoothstep fade.

## Compatibility

| Item | Supported configuration |
|---|---|
| Minecraft Bedrock | 1.26.70 and 1.26.71 (no exact-version gate; each native hook requires a matching signature) |
| Android | API 28 or newer |
| ABI | `arm64-v8a` |
| Graphics | OpenGL ES 3.x / EGL |
| Hook framework | Minsa (headers and link-time stub bundled; the runtime is provided by the launcher/loader) |
| Package | LeviPack |

The runtime does not compare a Minecraft version string or GNU Build ID, and it has no RVA allowlist. All 23 engine targets use one fixed byte signature each; there are no fallback candidates and no vtable (symbol + slot index) targets. The RTTI names of the hooked classes are stripped from `libminecraftpe.so` 1.26.70, so Minsa's RTTI-based vtable lookup cannot find them; the eleven virtual functions are matched by the prologue of their own implementation instead. Minsa's `resolveSignature()` is called once per declared pattern and searches the executable region of `libminecraftpe.so`. If a pattern does not resolve, that individual hook is skipped (the reason is logged) while the remaining hooks are still attempted. No version gate rejects another build, but the fixed values target 1.26.70 and 1.26.71.

The patterns wildcard every position-dependent instruction (`bl`/`b`/`cbz`/`tbz`, `adrp` and the `add`/`ldr` that use its page offset), so they survive a relink of the same game version. To verify them against a game binary (or to see what breaks after an update), run `python3 tools/check_signatures.py path/to/libminecraftpe.so`; it reports each signature as found, missing or ambiguous.

The Play button handler has a second, independent pattern (`PlayButtonFallback`) that ignores the function prologue and is tried only when the primary one does not resolve; the startup log then shows `(signature (fallback))` for that hook.

All 23 patterns were checked against the 1.26.70 and the 1.26.71 `libminecraftpe.so` (static analysis only, not an on-device run): each one matches exactly once, and in 1.26.71 every hit is the same function as in 1.26.70 (body similarity 60-64 of 64 instructions, no pattern had to change). The hook targets' entry instructions are safe to relocate and the imports/exports the mod uses (`glClear`, `glColorMask`, `eglSwapBuffers`, FMOD `System::update` / `createChannelGroup`, `MainActivity.nativeBackPressed`) exist in both. Compatibility remains **signature-dependent, not version-guaranteed**. When Mojang changes a function, replace that function's pattern in `src/client/Signatures.h`; no per-version RVA table or edit in `Client.cpp` is needed.

## Project layout

```text
.
├── src/
│   ├── animation/       # Presentation timeline
│   ├── client/          # Lifecycle, hooks and centralized signatures
│   │   └── Signatures.h # All inline patterns and GOT symbol names
│   ├── mod/             # Mod configuration and loader registration
│   ├── runtime/         # Minimal Android/host logger
│   └── scene/           # Cave camera, mesh, atlas and GLES renderer
├── include/             # Used header-only dependencies and GLES/EGL headers
├── third_party/minsa/       # Minsa headers and arm64-v8a link-time libraries
├── resources/           # Cave data, particles, title/intro textures, startup sound
├── config/              # Default mod configuration
├── tests/host/          # Host-side renderer and mesh tests
└── tools/               # LeviPack, title-atlas, Mojang-intro and Vulkan-shader tools
```

## Build

Requirements: Android NDK with CMake toolchain, CMake 3.22+, Ninja, Python 3 (Pillow for `tools/bake_mojang_intro.py`; the baked intro textures are committed). The supplied Minsa binary is arm64-v8a, so other ABIs are rejected.

```bash
cmake -S . -B build -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$ANDROID_NDK_HOME/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a \
  -DANDROID_PLATFORM=android-28 \
  -DANDROID_STL=c++_shared \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
tools/make_levipack.sh build/libAnimatedMojang.so dist/animated_mojang.levipack
```

Or run `./package_mod.sh` in an Android NDK environment. The package contains `libAnimatedMojang.so`, `manifest.json`, `config/`, `resources/`, and `icon.png`. It does **not** contain `libminsa.so` or `libfmod.so`: the mod links against Minsa at build time only, and the runtime (launcher/loader) must already provide `libminsa.so`.

## Host tests

The host suite validates CPU-side mesh/atlas processing, renderer robustness, the Vulkan pass against the OpenGL ES pass (lavapipe + validation layer), and the ported features (timeline, intro, camera, particles, config schema, Mod Menu values, baked assets). It does **not** emulate Minecraft, validate the game's function signatures, test Minsa trampolines, or replace an on-device test.

```bash
tests/host/run.sh
```

## Runtime configuration

The active configuration is `config/config.json`:

Edit the file or use the **Minsa Mod Menu** (module "Animated Mojang"): every value except `enabled`'s start/stop is applied live, and the menu writes the file for you. A file from an older version is migrated to schema 5 on first load (your values are kept).

| Key | Default | Description |
|---|---:|---|
| `version` | `5` | Config schema |
| `enabled` | `true` | Master toggle |
| `preferJsonMainMenu` | `true` | Force the JSON main menu (the replacement title and camera live on it) |
| `minecraftTitleAnimation` | `true` | Opening flight and animated Minecraft title |
| `mojangLogoAnimation` | `true` | Mojang Studios intro before the first opening |
| `mojangFadeIn` | `true` | Fade the intro's dark overlay in over the loading picture |
| `mojangCardDive` | `true` | The opening flight dives past the finished Mojang card |
| `holdMenuMusic` | `true` | Pause the game's menu music during the intro |
| `caveBackground` | `true` | The 3D cave scene |
| `replayOnReturnToMenu` | `false` | Replay the opening after leaving a world |
| `blockMenuInputDuringIntro` | `true` | Ignore menu buttons until the reveal |
| `debugScreens` | `false` | Log every screen name the game asks for |
| `startupSound` | `true` | Play the startup sound |
| `startupSoundFile` | `"startup.ogg"` | File in `resources/sounds/animated_mojang/` |
| `startupSoundVolume` | `1.0` | 0..1, multiplied by the game's volume |
| `startupSoundDelayMs` | `350` | 0..3000: logo time at which the sound starts |
| `introFlightStartMs` | `4866` | 3560..20000: logo time at which the opening starts |
| `maxPresentationSeconds` | `15` | 5..60: real-time limit before the menu is released |
| `renderer` | `"vulkan"` | Android only: `"vulkan"` (falls back to OpenGL ES automatically) or `"opengles"` |
| `menuScreenNames` | `["start_screen"]` | Screen names treated as the start screen |

Options that only matter when the intro starts (`startupSound*`, `introFlightStartMs`, `mojangFadeIn`) apply the next time it plays; "Replay opening now" in the Mod Menu replays the opening flight.

### Renderer
The cave is rendered with Vulkan 1.1 into an `AHardwareBuffer`, imported into the game's OpenGL ES context as an EGLImage and composited into the frame (the game owns the window surface, so Vulkan cannot present by itself). The title and the fade overlay stay OpenGL ES. If the device lacks Vulkan 1.1, `VK_ANDROID_external_memory_android_hardware_buffer`, `VK_EXT_queue_family_foreign` or the EGL/GL interop extensions, or if anything fails while rendering, the OpenGL ES cave pass is used instead. The log line `cave renderer = ...` says which one is active and why. Shaders live in `shaders/vulkan/`; run `tools/compile_vk_shaders.py` after editing them.

## Hook policy

- `minsa::memory::moduleBase()` obtains the loaded `libminecraftpe.so` base address.
- `minsa::memory::resolveSignature()` resolves each pattern declared in `src/client/Signatures.h` (one call per function).
- `minsa::memory::hook()` installs resolved inline hooks.
- `minsa::memory::hookGOT()` installs the `glClear`, `glColorMask`, and `eglSwapBuffers` relocation hooks.
- AArch64 and module-loaded checks remain mandatory. There is no exact Minecraft version or Build ID gate.
- A missing signature skips only that hook; other hooks are still attempted.
- Hook installation is one-shot per process. Disable/enable does not chain duplicate trampolines.

### Adding a newer Minecraft version

1. Test the existing patterns against that version's `libminecraftpe.so`.
2. For each function whose pattern no longer resolves, derive and verify a new AArch64 pattern from that exact binary.
3. Replace the signature or virtual functions index in `src/client/Signatures.h` with the value verified for that binary. Check the log for `Hook FAILED [...]` lines to see exactly which targets failed and why.
4. Run the host tests, build for Android, and validate every resolved hook on the target device.

Do not add guessed patterns or reuse stale RVAs. The resolver returning an address is not, by itself, proof that the match is semantically correct; verify matches are unique and begin at the intended function before publishing.

## Attribution and licences

- Android ARM64 port and integration: NexCaise Team.
- Original Windows x64 Animated Mojang project: MRUIAW.
- Original Java Edition concept/assets: chara2015.
- See `LICENSE`, `COPYING.txt`, `COPYING.LESSER`, and `NOTICE.md` for licence and attribution details.

## Loading detection, Play camera and Social drawer

- **No guessed start.** The opening now starts from `ClientInstance::update(bool isInitFinished, bool allowGameUpdate)`:
  the first call with `isInitFinished == true` means the game finished loading, and only then are the Mojang intro,
  opening flight and title started. The old heuristics (first menu tick, `onOpen`, "no loading bar") are used only when
  that hook cannot be installed (the log then says `falling back to the old loading heuristics`).
- **Play / any screen moves the camera.** Besides the button and OreUI route hooks, every change of the top screen
  reported by `ClientInstance::getScreenName()` moves the camera to that screen's vista (and back to Main when
  `start_screen` returns), so a button whose hook does not fire still behaves like the others.
- **Social drawer keeps the title.** The friends / social drawer is recognised by its screen name (including OreUI
  `<shell> - <route>` names) and by its route; it neither moves the camera nor hides the Minecraft title. Set
  `"debugScreens": true` to log every top-screen name if a new drawer name needs to be added.
