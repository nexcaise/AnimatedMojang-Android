# Minsa

Minsa is a native SDK for Minecraft Bedrock mods on Android (and Linux, for development and tests). It
gives a mod inline / PLT / GOT hooks, memory patches, signature scanning, symbol and vtable
resolution, a typed event bus, a logger and a few utilities, behind a layout and API style borrowed
from [LeviLamina](https://github.com/LiteLDev/LeviLamina).

Minsa was previously called **nmdk**; see [CHANGELOG.md](CHANGELOG.md) for the rename and the API
changes that came with it.

| Platform | Architectures |
|----------|---------------|
| Android  | **arm64-v8a only** |
| Linux    | host-only development and tests; not an Android release ABI |

## UI API (`minsa::ui`)

The UI system is now part of `libminsa.so`; there is no separate `libuikit.so` and no `uikit`
namespace. Public headers live in `include/minsa/api/ui/` and are included by
`minsa/api/Minsa.h`.

Minsa creates the UI runtime automatically when the shared library is loaded. FMOD Core is also
initialized at load when the Android build enables FMOD and the configured header version matches
the linked `libfmod.so`.

```cpp
#include "minsa/api/Minsa.h"

using namespace minsa::ui;

auto* screen = document();
screen->loadJson(R"({
  "type": "stack_panel",
  "children": [
    {"type": "text", "text": "Minsa UI"},
    {"type": "button", "id": "play", "text": "Play",
     "sound_name": "ui.click", "sound_volume": 0.8, "sound_pitch": 1.0}
  ]
})");

// If libpreloader.so is present, Preloader input is connected automatically.
// This also detects a Preloader loaded after Minsa.
refreshPreloaderInput();
if (isPreloaderInputAttached()) showKeyboard();

// Manual route for hosts without Preloader (call on the UI/render thread).
setPointerPosition(mouseX, mouseY);
captureInput(MouseEvent{0, true});
captureInput(TextInputEvent{"typed text"});
captureInput(KeyEvent{androidKeyCode, unicodeCodePoint, true});
captureInput(TouchEvent{0, pointerId, x, y});
captureInput(ScrollEvent{x, y, deltaX, deltaY});

loadSound("ui.click", "/path/to/click.ogg");

// Call from the host render hook while its GLES context is current.
if (attachOpenGL()) renderFrame(framebufferWidth, framebufferHeight);
```

For Vulkan, build with `-DMINSA_UI_GPU_BACKEND=VULKAN`, then call
`attachVulkan(VulkanInitInfo)` and `renderFrame(width, height, commandBuffer, frameIndex)` inside
the host's compatible render pass.

**GPU lifecycle:** Minsa creates the runtime and selected backend object when the library loads.
OpenGL resources can only be created while the host EGL/GLES context is current. The loader attempts
this automatically if a current context exists; otherwise call `attachOpenGL()` on the render
thread. Vulkan requires the host's `VkDevice`, render pass and frame information, so the host must
call `attachVulkan()` after creating those objects. The SDK cannot initialize compatible GPU
resources before the host supplies them.

**FMOD:** `third_party/fmod/lib/arm64-v8a/libfmod.so` is bundled. The matching official FMOD headers
are not included. The supplied binary reports runtime version `0x00020315` (FMOD 2.03.21); this
value is the default and is checked against `FMOD_System_GetVersion()` during initialization. If
you replace `libfmod.so`, also set `MINSA_FMOD_HEADER_VERSION` to the matching SDK header value.
FMOD is initialized from Minsa's load constructor; `loadSound()` maps a sound ID to an audio file, while
JSON `sound_name`, `sound_volume`, and `sound_pitch` drive widget playback.

**Preloader input integration:** when `libpreloader.so` is detected, Minsa resolves its C ABI
`GetPreloaderInput()` and registers touch, key, committed-text and mouse callbacks. It returns `true`
to Preloader only when an event matches a hitbox from the last completed UI frame or a text field is
focused; unrelated input remains available to the game. JNI callbacks can run on Android's UI thread,
so Minsa queues them in a thread-safe event queue and drains that queue from `renderFrame()` on the
UI/render thread. Hitbox and focus snapshots are published after each frame.

Use `isPreloaderInputAttached()` to query the connection and `refreshPreloaderInput()` to detect a
Preloader loaded after Minsa. `showKeyboard()` / `hideKeyboard()` use Preloader's Android soft-keyboard
bridge. The supplied Preloader interface has no scroll callback, so send `ScrollEvent` manually through
`captureInput()` on the UI/render thread. `MouseEvent` carries no pointer coordinates; the host must call
`setPointerPosition()` when mouse coordinates are available.

**Callback lifetime:** the supplied Preloader input API has no unregister operation. Once callbacks are
registered, Minsa keeps both libraries mapped for process lifetime; do not `dlclose()` Minsa while this
integration is active. Set `MINSA_PRELOADER_INPUT=0` to disable automatic input registration. This is
separate from `MINSA_PRELOADER_BRIDGE=0`, which only disables memory/hook API redirection.

## A first hook

```cpp
#include "minsa/api/Minsa.h"

using namespace minsa::memory;

// Hooks libc's open(); installed when this library loads, removed when it unloads.
LL_AUTO_STATIC_HOOK(OpenHook, HookPriority::Normal, symbol("open").in("libc.so"), int, const char* path, int flags) {
    return origin(path, flags); // calls the original (or the next hook in the chain)
}
```

More in [`examples/`](examples/README.md).

## What is in the box

| Header (`minsa/api/…`) | Namespace | Purpose |
|---|---|---|
| `memory/Hook.h` | `minsa::memory` | `hook`, `unhook`, `hookPLT`, `hookGOT`, hook macros, `HookRegistrar` |
| `memory/Patch.h` | `minsa::memory` | `writeBytes`, `writeValue`, `nop`, `revertPatch` |
| `memory/Signature.h` | `minsa::memory` | `resolveSignature(s)`, fallbacks, `signature()` / `signatures()` identifiers |
| `memory/Symbol.h` | `minsa::memory` | `resolveSymbol`, `moduleBase`, `modulePath`, default module, `symbol()` |
| `memory/VTable.h` | `minsa::memory` | `findVtable` (also through RTTI), `resolveVtableFunction`, `vtableSlot()` |
| `memory/Memory.h` | `minsa::memory` | `Address`, `Scan`, `dAccess`, `virtualCall`, `isVirtualMember`, `CLASS_FIELD` |
| `event/EventBus.h` | `minsa::event` | typed, prioritised, cancellable events shared by every mod |
| `io/Logger.h` | `minsa::io` | named loggers, levels, logcat / stderr / file sinks, `std::format` |
| `data/Version.h` | `minsa::data` | semantic versions: parse, print, compare |
| `thread/…` | `minsa::thread` | `ThreadPoolExecutor`, `InterruptableSleep`, `setThreadName` |
| `utils/…` | `minsa::utils` | string helpers, FNV hashing, base64 |

#
## Mod Menu and JSON UI button registry

Minsa exposes a module registry at `minsa::modmenu` and a JSON UI button registry at
`minsa::ui::JsonUIButtonRegistry`. Mods can register metadata and settings without constructing
their own screen:

```cpp
#include "minsa/api/Minsa.h"

minsa::modmenu::ModuleInfo module;
module.moduleId = "example.module";
module.modId = "example.mod";
module.displayName = "Example Mod";
module.description = "Example module settings";
module.configs.push_back({
    "enabled_feature", "Enabled Feature",
    minsa::modmenu::ConfigType::Toggle, "true"
});
module.onToggle = [](std::string_view, bool enabled) {
    // Apply the mod's enabled state.
};
minsa::modmenu::registerModule(std::move(module));
```

Minsa builds and renders the menu through its UI API. The registry also exposes
`setModuleEnabled`, `setConfigValue`, `dispatchKeybind`, `openMenu`, `closeMenu`,
`openModuleSettings`, and owner cleanup through `unregisterModulesForMod`.

When `libminsa.so` loads, Minsa registers `button.minsa_mods_open`. The only ScreenController hook
installed for this feature is `ScreenController::onOpen`, resolved with this exact signature:

```text
? ? BE A9 ? ? 01 A9 FD 03 00 91 ? ? 43 F9 ? ? 43 F9
7F 02 14 EB ? ? ? 54 60 06 41 F8 ? ? 40 F9 08 1D
```

After calling the original `onOpen`, Minsa applies every `JsonUIButtonRegistry` callback to the new
controller. Button handlers are installed through the `ScreenController::registerButtonEventHandler`
ABI and stateless trampolines matching the NMDK `brstd::move_only_function` ABI layout. The
`onOpen` pattern must match the target `libminecraftpe.so`; Minsa skips the hook if it cannot find
that signature.

Registering an additional JSON UI button:

```cpp
minsa::ui::JsonUIButtonRegistry::getInstance().registerButton(
    "button.example.open",
    minsa::ui::JsonButtonState::Down,
    minsa::ui::JsonButtonPreviousState::NotDown,
    [](void*) {
        minsa::modmenu::openMenu();
        return minsa::ui::JsonButtonViewRequest::ConsumeEvent;
    }
);
```

Add `button.example.open` to the resource pack element's `button_mappings`. Remove it with
`unregisterButton("button.example.open")` when the mod unloads.

The LL-ModMenu-style resource-pack button is in
`resources/minsa_modmenu/ui/start_screen_minsa.json`. Add that path to the `ui_defs` array in the
resource pack's `ui/_ui_defs.json` and merge
`resources/minsa_modmenu/texts/en_US.lang` into the language file. The button emits
`button.minsa_mods_open`.

**Preloader Mod Menu hook (Minsa-side only):** Minsa detects an already-loaded `libpreloader.so`
and installs inline hooks from inside `libminsa.so`; no Preloader source patch, rebuild, or replacement
binary is needed. Registration, unregistration, enable state, config schema, menu open/close, registry
queries, config/toggle updates, and mod-owner lifecycle cleanup are routed through Minsa's registry.
Existing Preloader modules are imported at attachment time. The original Preloader registration path is
retained as a backing compatibility layer for its separate floating-HUD-button registry and module
lifecycle, while Preloader's Mod Menu queries return Minsa's registry. The integration uses public
mangled API exports plus internal registry symbols in the supplied Preloader ELF `.symtab`. Because the
internal structure mirror is build-specific, Minsa checks the supplied binary's GNU Build ID
`082a08c06a6f12c4c446a67cf6d79740a1055404` before installing hooks. A different/stripped Preloader
build is rejected safely rather than risking an ABI mismatch.
Use `isPreloaderModMenuAttached()`, `refreshPreloaderModMenu()`, and `preloaderModMenuStatus()` to
inspect/retry the bridge. The hook is installed and removed by Minsa; the Preloader source is untouched.

## Ore UI Utilities (built-in module)

`libminsa.so` registers the **Ore UI Utilities** module (`minsa:ore_ui_utilities`, Mod Menu). It patches the Ore UI
bundle through the [AssetsAPI](include/minsa/api/assets/AssetsAPI.hpp): a patch rule (`assets::patchMatching`) matches
`gui/dist/hbui/index-<hash>.js`, and when the game opens it through `AAssetManager` the rule reads the APK's own copy,
patches it and the game reads the patched bytes. No Ore UI function is hooked, so there is no signature to maintain
(the same approach as NoAdServers). The Ore UI utility options are toggles; **restart the game after changing one**.

| Config key | Default | What it does |
|---|---|---|
| `friends_lan_tabs` | on | Play Screen tabs `Worlds \| Friends \| LAN \| Realms \| Servers`, counts in the labels (`Friends (3)`), no *Create New World* on Friends/LAN |
| `world_generator` | on | *World Generator* dropdown (Legacy, Overworld, Flat, Void) in Create New World; locked when editing; Flat settings only for Flat; Flat toggles `useFlatWorld` |
| `exact_ping` | on | `45 ms` from `networkDetails.ping`; empty/`-1` falls back to Low/Medium/High |
| `max_player_count` | on | `5/10` from `networkDetails.capacity`; empty/`0` shows the player count only |
| `export_world_button` | on | *Export World* always shown in Edit World > File management (Import is left alone) |
| `debug_tab` | **off** | *Debug* tab in Create New World / Edit World (dev builds only in the stock bundle) |

The **CustomFeaturedServers** panel is supplied by `root_project/config.json`. Every server listed there is displayed
under **NexCaise Partners** in the Servers tab; matching uses the configured server names rather than a hard-coded
`7togk` prefix. `settings.sectionTitle` controls the group suffix and `settings.serversPage` enables the panel. The
configured discovery entries are injected through Minsa's Android interceptor, while the Ore UI bundle patch adds
the partner group and routes *Play* through the game's normal external-server join flow. Changes to `config.json`
are embedded at build time, so rebuild Minsa after editing it.

Minsa and CustomFeaturedServers diagnostic logging is disabled. Logcat is limited to the Minsa load status and the
name of a signature that could not be found. A bundle that comes from a resource pack instead of the APK is not patched.
Tests: `minsa_customfeatured` covers config-based server matching, the NexCaise Partners section, tab selection,
and discovery injection. `-DMINSA_OREUI_BUNDLE=/path/to/hbui/index-*.js` makes `minsa_oreui` check a real bundle.

## Hook macros

The macros follow LeviLamina's naming (`LL_*` aliases are provided, `MINSA_*` is the native spelling):

| Macro | Hooks | Installed |
|---|---|---|
| `MINSA_STATIC_HOOK` / `MINSA_AUTO_STATIC_HOOK` | a free function | by hand / automatically |
| `MINSA_TYPE_STATIC_HOOK` / `MINSA_AUTO_TYPE_STATIC_HOOK` | a static member of a class | by hand / automatically |
| `MINSA_INSTANCE_HOOK` / `MINSA_AUTO_INSTANCE_HOOK` | a member function, class unknown | by hand / automatically |
| `MINSA_TYPE_INSTANCE_HOOK` / `MINSA_AUTO_TYPE_INSTANCE_HOOK` | a member function of a known class | by hand / automatically |

All of them are used as `MACRO(Name, priority, identifier, ReturnType, Args...) { body }`. The
identifier is a function pointer, `signature(...)`, `signatures(a, b)` (first match wins),
`symbol(...)`, `vtableSlot(...)` or an address; `.in("lib.so")` selects the module, otherwise
`defaultModule()` (the game library) is used. Inside the body `origin(...)` continues the chain.
Virtual member pointers (`&Class::virtualFn`) are rejected with a log message; use `vtableSlot()`.

## Building

Minsa needs **Clang** (the Android NDK toolchain, or clang on Linux), C++20 and CMake 3.22.

```sh
# Linux: library + tests + examples
CC=clang CXX=clang++ cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DMINSA_BUILD_TESTS=ON -DMINSA_BUILD_EXAMPLES=ON
cmake --build build
ctest --test-dir build --output-on-failure

# Android arm64-v8a only (OpenGL ES default)
ANDROID_NDK_HOME=/path/to/ndk scripts/build-android.sh

# Vulkan backend (requires glslc from Vulkan SDK)
MINSA_UI_GPU_BACKEND=VULKAN ANDROID_NDK_HOME=/path/to/ndk scripts/build-android.sh
```

See [docs/contributing/building.md](docs/contributing/building.md) for details.

## Layout

```
include/minsa/api/   public headers, one directory per area (memory, event, io, ...); installed
src/minsa/api/       sources of the public API, mirroring include/
src/minsa/core/      private headers and sources: never installed, never exported
src-test/            tests
examples/            small runnable programs
cmake/ scripts/ docs/
```

Only what is under `include/` is public. Android builds reject every ABI except `arm64-v8a`; Linux is retained for host-side development/testing only. Everything in `src/minsa/core/` is hidden: the library is built
with `-fvisibility=hidden` and only `MINSA_API` symbols are exported.

### libpreloader.so bridge (internal)

When libminsa.so loads and `libpreloader.so` is already in the process, Minsa redirects the
preloader's hook / patch / signature / vtable API to its own implementation, and registers the UI
input callbacks described above. Both bridges live in `src/minsa/core/preloader/` and are not public
APIs. Set `MINSA_PRELOADER_BRIDGE=0` to disable memory API redirection, or
`MINSA_PRELOADER_INPUT=0` to disable input callbacks.

## Limitations

- Minsa does not suspend other threads while it patches code. Install hooks and patches while the
  target is idle, or from a thread that owns the target.
- The inline-hook relocator is deliberately conservative: it refuses targets whose first instructions
  are PC-relative (`adr`, `bl`, `call`, RIP-relative operands, …) instead of corrupting them.
- Thumb-mode ARM targets are not supported, only ARM state.
- Game offsets and signatures (`src/minsa/core/game/Offsets.h`) are for one game version and have to be
  updated for others.
