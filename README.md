# Animated Mojang — Minsa Edition

Native Android ARM64 port of Animated Mojang, using **Minsa** for inline and GOT hooks. Targets Minecraft Bedrock **1.26.70**.

## Features

- OpenGL ES 3 cave scene and animated Minecraft title.
- Camera transitions for Start Menu sub-pages.
- Main-menu-only cave rendering (paused in-world); the replacement logo also shows on pause_screen and the world saving/loading progress screens.
- Progressive title texture upload and GPU resource eviction.
- EGL context-loss recovery and render-thread GL resource cleanup.
- Minsa signature-scanned inline hooks and Minsa GOT hooks for graphics entry points.
- No resource pack required.

## Compatibility

| Item | Supported configuration |
|---|---|
| Minecraft Bedrock | 1.26.70 (no exact-version gate; each native hook requires a matching signature) |
| Android | API 28 or newer |
| ABI | `arm64-v8a` |
| Graphics | OpenGL ES 3.x / EGL |
| Hook framework | Minsa (headers and link-time stub bundled; the runtime is provided by the launcher/loader) |
| Package | LeviPack |

The runtime does not compare a Minecraft version string or GNU Build ID, and it has no RVA allowlist. All 23 engine targets use one fixed byte signature each; there are no fallback candidates and no vtable (symbol + slot index) targets. The RTTI names of the hooked classes are stripped from `libminecraftpe.so` 1.26.70, so Minsa's RTTI-based vtable lookup cannot find them; the eleven virtual functions are matched by the prologue of their own implementation instead. Minsa's `resolveSignature()` is called once per declared pattern and searches the executable region of `libminecraftpe.so`. If a pattern does not resolve, that individual hook is skipped (the reason is logged) while the remaining hooks are still attempted. No version gate rejects another build, but the fixed values target 1.26.70 only.

The patterns wildcard every position-dependent instruction (`bl`/`b`/`cbz`/`tbz`, `adrp` and the `add`/`ldr` that use its page offset), so they survive a relink of the same game version. To verify them against a game binary (or to see what breaks after an update), run `python3 tools/check_signatures.py path/to/libminecraftpe.so`; it reports each signature as found, missing or ambiguous.

The Play button handler has a second, independent pattern (`PlayButtonFallback`) that ignores the function prologue and is tried only when the primary one does not resolve; the startup log then shows `(signature (fallback))` for that hook.

All 23 patterns were checked against the 1.26.70 `libminecraftpe.so` (static analysis only, not an on-device run): each one matches exactly once and at the intended function entry. 22 of them were derived from, and cross-checked against, the 1.26.66 build as well. Compatibility remains **signature-dependent, not version-guaranteed**. When Mojang changes a function, replace that function's pattern in `src/client/Signatures.h`; no per-version RVA table or edit in `Client.cpp` is needed.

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
├── resources/           # Cave data and title textures
├── config/              # Default mod configuration
├── tests/host/          # Host-side renderer and mesh tests
└── tools/               # LeviPack and title-atlas tools
```

## Build

Requirements: Android NDK with CMake toolchain, CMake 3.22+, Ninja, Python 3. The supplied Minsa binary is arm64-v8a, so other ABIs are rejected.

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

The host suite validates CPU-side mesh/atlas processing and renderer robustness. It does **not** emulate Minecraft, validate the game's function signatures, test Minsa trampolines, or replace an on-device test.

```bash
tests/host/run.sh
```

## Runtime configuration

The active configuration is `config/config.json`:

| Key | Default | Description |
|---|---:|---|
| `enabled` | `true` | Master toggle |
| `minecraftTitleAnimation` | `true` | Enable the animated title |
| `caveBackground` | `true` | Enable the 3D cave scene |
| `replayOnReturnToMenu` | `false` | Replay the intro after leaving a world |
| `blockMenuInputDuringIntro` | `true` | Prevent menu input during the intro |
| `maxPresentationSeconds` | `15.0` | Maximum intro presentation duration |
| `menuScreenNames` | Start-screen names | Additional menu route names |
| `renderer` | `"vulkan"` | Cave renderer: `"vulkan"` (falls back to OpenGL ES automatically) or `"opengles"` (never try Vulkan) |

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
