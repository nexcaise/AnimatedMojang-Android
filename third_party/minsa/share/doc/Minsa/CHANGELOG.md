# Changelog

## Unreleased (Minsa UI integration)

### Changed: optimization, smaller build, minimal logging

- Removed every internal log statement. The only log output left is a logcat line (tag `Minsa`, English):
  `Minsa loaded successfully`, or `Minsa failed to load: <reason>` when `JNI_OnLoad` fails.
  The reasons are: JNI environment unavailable, launcher class `ModManager` not found, launcher class
  loader unavailable. `core::logger()`, `core::modMenuLogger()` and `core::logMissingSignature()` are gone;
  the public `minsa::io::Logger` API for mods is unchanged.
- Per-frame work trimmed: no swap counter in the `eglSwapBuffers` detour, no hook-call counters, and the
  Preloader input bridge is probed every 30 frames while detached (it used to run the full attach sequence on
  every frame) and skips the event drain when the queue is empty.
- Build size: non-Debug builds use `-Os`, ThinLTO, `-ffunction-sections`/`-fdata-sections`,
  `--gc-sections`, `--icf=safe` (Android/lld), `--strip-all`, `--build-id=none` and packed dynamic
  relocations. `CMAKE_BUILD_TYPE` defaults to `Release` when unset.

### Fixed: Preloader constructor-time crash

- Removed Preloader Mod Menu registry attachment from Minsa's ELF/DSO load constructor. The
  Preloader loader can load Minsa while it is still running `libpreloader.so` constructors, so
  registry globals are not guaranteed to be initialized yet.
- Mod Menu hook installation and existing-module migration are now deferred to the first host
  `renderFrame()` call; public `refreshPreloaderModMenu()` is gated until that safe point.
- This addresses the observed SIGSEGV in `PreloaderModMenuBridge::refresh()` during
  `initializeOnLibraryLoad()`.

### Android CI follow-up (#29)

- Propagated Android's `log` system library from the `minsa_internal` static test archive to its
  executable consumers. `ConsoleSink` calls `__android_log_write`; unlike `libminsa.so`, a static
  archive does not carry its own `DT_NEEDED` dependencies. The dependency is scoped to Android
  test consumers and does not change the public shared-library link interface.
- Fixed the Android NDK JNI compile error in CustomFeaturedServers by calling the C++
  `JavaVM::AttachCurrentThread(JNIEnv**, ...)` wrapper on Android. The desktop JNI path retains
  the `void**` invocation-interface signature.

### Added: Ore UI Utilities built-in module

- Ore UI Utilities remains a built-in Minsa module. Its standalone Horizon SMP featured-server patch has been
  removed and replaced by the supplied CustomFeaturedServers implementation.
- CustomFeaturedServers reads `root_project/config.json` at build time, injects the configured entries into the
  discovery response, and creates the `NexCaise <sectionTitle>` group in the Featured Servers page. Membership is
  matched against every configured server name instead of a hard-coded `7togk` prefix.
- The supplied interceptor is integrated with Minsa's JNI load path. Its logging is silent; Minsa's internal
  loggers are disabled, leaving only Minsa load status and missing-signature names visible.
- Updated for the 26.7x Ore UI bundle (`index-4c060fc963e210aab9bc.js`): the Export World gate is now `T(e=>WO(e),..)`
  instead of `e.platform`; the old matcher missed it.
- CustomFeaturedServers and the Ore UI patcher no longer emit diagnostic logs.
- Android and both Linux builds upload their packaged outputs as GitHub Actions artifacts on normal workflow runs;
  tag builds additionally attach those packages to the GitHub Release.
- Added `minsa_customfeatured` coverage for config-based server matching and bundle/discovery patches.
- The bundle is patched through the AssetsAPI instead of hooking `OreUI::HybridResourceHandler::onResourceRequest`
  (as NoAdServers does): new `assets::patchMatching(match, patch)` rewrites the APK's own bytes of every matching
  path when the game opens it through `AAssetManager`. Removed `ResourceHook.*`, `Gameface.h` and the
  `onResourceRequest.sig` override; no signature or Gameface ABI is needed any more.

### Added

- Integrated the declarative JSON UI subsystem into `libminsa.so` under the `minsa::ui` namespace.
- Added process-wide UI runtime bootstrap on library load, JSON document access, OpenGL ES / Vulkan
  backend selection, host-context attachment, and input forwarding through `captureInput()` overloads.
- Bundled the supplied Android arm64-v8a FMOD Core runtime; Minsa initializes FMOD during library
  load and exposes sound registration through `minsa::ui::loadSound()`.
- Restricted Android build and release artifacts to `arm64-v8a`. Linux remains a host-only test target.

### Important lifecycle detail

The selected renderer object is created when Minsa loads. GLES resources require a current host EGL
context; Vulkan resources require host-owned device/render-pass/frame objects. The matching attach
call therefore occurs once those host objects exist. The supplied FMOD binary reports runtime
version `0x00020315` (2.03.21), which is used as the default FMOD header version and checked at init.

---

## 2.0.0

### Renamed

The project is now **Minsa** (was nmdk): library `libminsa.so`, CMake package `Minsa` / target
`minsa::minsa`, options `MINSA_BUILD_TESTS` / `MINSA_BUILD_EXAMPLES`, environment variable
`MINSA_PRELOADER_BRIDGE`, macros `MINSA_*`.

### Restructured like LeviLamina

- Public headers are in `include/minsa/api/` (one folder per area); sources and every private header
  are in `src/minsa/` (`api/` mirrors the public tree, `core/` is internal). Only `include/` is installed.
- The game class headers (`mc/`) and the game signature resolver were removed.
- The libpreloader.so bridge is now internal (`minsa::core::preloader`, not exported, not installed);
  it still attaches automatically and `MINSA_PRELOADER_BRIDGE=0` still disables it.
- Extension `.h` for headers, `.clang-format` taken from LeviLamina (with LF line endings).
- Tests moved to `src-test/`, one executable per area.
- The version script (`cmake/nmdk.map`) is replaced by `-fvisibility=hidden` plus `MINSA_API`.

### API changes

| nmdk | Minsa |
|---|---|
| `#include <nmdk/NMDK.hpp>` | `#include "minsa/api/Minsa.h"` |
| `nmdk::hook::hook/unhook/unhookAll/hookPLT/...` | `minsa::memory::hook/unhook/unhookAll/hookPLT/...` |
| `nmdk::hook::remove` | `minsa::memory::removeHook` |
| `nmdk::memory::Priority` | `minsa::memory::HookPriority` (hooks), `minsa::event::EventPriority` (events) |
| `nmdk::patch::write(addr, bytes, size)` | `minsa::memory::writeBytes` |
| `nmdk::patch::write(addr, value)` | `minsa::memory::writeValue` |
| `nmdk::patch::nop / unpatch` | `minsa::memory::nop / revertPatch` |
| `nmdk::signature::*` | `minsa::memory::resolveSignature(s)`, `resolveSignatureWithFallbacks` |
| `nmdk::library::symbol / base / path` | `minsa::memory::resolveSymbol / moduleBase / modulePath` |
| `nmdk::vtable::findVtable` | `minsa::memory::findVtable` |
| `nmdk::vtable::resolveFunction(sym, index, module)` | `minsa::memory::resolveVtableFunction(module, sym, index)` |
| `nmdk::preloader::*` | internal, no public equivalent |
| `nmdk::version()` returned `const char*` | `minsa::version()` returns `minsa::data::Version` |
| hook macros took a `MODULE` argument | the module comes from the identifier: `symbol("x").in("lib.so")`, default `defaultModule()` |
| `NMDK_TYPED_*_HOOK` | `MINSA_TYPE_*_HOOK` (LeviLamina's name) |

### Added (from LeviLamina)

- Hook macros with LeviLamina's names and argument order: `LL_STATIC_HOOK`, `LL_AUTO_STATIC_HOOK`,
  `LL_TYPE_STATIC_HOOK`, `LL_AUTO_TYPE_STATIC_HOOK`, `LL_INSTANCE_HOOK`, `LL_AUTO_INSTANCE_HOOK`,
  `LL_TYPE_INSTANCE_HOOK`, `LL_AUTO_TYPE_INSTANCE_HOOK` (and `MINSA_*` twins), reference-counted
  `HookRegistrar`, `signature()` / `signatures()` / `symbol()` / `vtableSlot()` identifiers.
- `minsa::memory::isVirtualMember` / `virtualSlot`: virtual member pointers are rejected as hook
  targets instead of silently hooking a garbage address.
- `minsa::io::Logger` with levels and console (logcat on Android) / file sinks.
- `minsa::data::Version`: semantic versions.
- `minsa::thread::ThreadPoolExecutor`, `InterruptableSleep`, `setThreadName` / `getThreadName`.
- `minsa::utils`: `StringUtils`, `HashUtils`, `Base64Utils`.
- `minsa::memory::dAccess`, `virtualCall`, `CLASS_FIELD`.

### Changed internally

- Event bus: listener lists are immutable snapshots, so `emit` no longer allocates or copies a vector
  per call, and uses a shared lock.
- Signature scanning: the cache key no longer needs a `stat()` per lookup, entries store only the
  image offset, and a cached hit is verified against memory (and readability) before it is returned.
- Module lookup: no allocations while matching names; `/proc/self/exe` is resolved once.
- The 760-line `Hook.cpp` is split into an x86 length decoder, inline hook, PLT/GOT relocation,
  hook record and hook registry; duplicated chain bookkeeping is now shared.
- `NMDKH.hpp` (about 80 standard headers, plus unused global aliases) became a small `Global.h`.
- Hook, patch and signature state no longer share one mutex.

### Fixed

- `src/nmdk/preloader/Preloader.cpp` did not include its own header, and several internal headers were
  only reachable through an include path the tests did not have: the snapshot did not build.
- `NMDKH.hpp` was Android-only (`#error`), which broke the Linux build the CI and tests rely on.
- CI built with GCC, which does not know `-fdeclspec`; it now uses clang and runs the tests.
- `CMakeLists.txt` installed a `README.md` that did not exist.
- On AArch64 the virtual-member flag lives in the adjustment field (ARM ABI variant), not in the
  pointer: relevant for `isVirtualMember`.
- A cached signature address is no longer dereferenced without checking that it is still mapped.

- Module lookup no longer fails to build with the NDK, where the ELF field types (`unsigned long long`)
  differ from `uintptr_t`.
- The signature tests and example no longer assume where the linker puts the ELF header and read-only
  data (GNU ld on aarch64 merges them into the executable segment); they scan writable data instead.

### Removed

- `HookHandle.hpp`: unused internal RAII helper.
- Unused global helpers from `NMDKH.hpp` (`Clock`, `fs`, `byte`, `SECTION_SIGN`, `nmdk_sformat`, ...).


## Unreleased

- Connected Minsa UI input to Preloader's `GetPreloaderInput()` C callback interface when
  `libpreloader.so` is present. Touch, key, text and mouse events are hit-tested against a published
  UI snapshot, queued safely across JNI/UI and render threads, and drained from `renderFrame()`.
- Added `isPreloaderInputAttached()`, `refreshPreloaderInput()`, `showKeyboard()` and
  `hideKeyboard()` to the public UI runtime API.
- Added a host fake-Preloader integration test for callback registration, hitbox-based consumption,
  queued delivery, text field focus/editing and soft-keyboard forwarding.
