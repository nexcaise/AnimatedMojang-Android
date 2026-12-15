#pragma once

#include "minsa/api/Global.h"
#include "minsa/api/ui/document.hpp"
#include "minsa/api/ui/ui.hpp"

#include <string>
#include <string_view>

namespace minsa::ui {

/// Runtime state owned by libminsa.so. initialize() is called automatically
/// from Minsa's shared-library load constructor; calling it manually is safe.
MINSA_NDAPI bool initialize() noexcept;
MINSA_API void shutdown() noexcept;
MINSA_NDAPI bool isInitialized() noexcept;
MINSA_NDAPI bool isGraphicsInitialized() noexcept;
MINSA_NDAPI bool isAudioInitialized() noexcept;
MINSA_API const std::string& lastError() noexcept;

/// Process-wide UI objects. They are created by initialize() and remain owned
/// by Minsa. UI calls and input dispatch must run on the same UI/render thread.
MINSA_NDAPI Context* context() noexcept;
MINSA_NDAPI Document* document() noexcept;

/// Attach the selected GPU backend after the host graphics context exists.
/// OpenGL: call on a thread with the host GLES 3 context current.
/// Vulkan: pass the host-owned device, render pass and compatible frame info.
MINSA_NDAPI bool attachOpenGL() noexcept;
#if defined(MINSA_UI_RENDERER_VULKAN)
MINSA_NDAPI bool attachVulkan(const VulkanInitInfo& info) noexcept;
#endif
MINSA_API void detachGraphics() noexcept;
/// The graphics context was lost or replaced; the next attach creates new GPU objects.
MINSA_API void abandonGraphics() noexcept;

/// Assign a draw-command sink when the library is built with the EXTERNAL
/// backend (intended for host tests and custom integrations).
MINSA_NDAPI bool setDrawCommandSink(ExternalDrawCommandSink* sink) noexcept;

/// Render one frame: begin frame, evaluate the loaded JSON document, submit
/// draw commands and end the frame. The OpenGL call must run with its context
/// current; Vulkan records into the caller's active compatible render pass.
#if defined(MINSA_UI_RENDERER_VULKAN)
MINSA_NDAPI bool renderFrame(float width, float height,
                             VkCommandBuffer commandBuffer,
                             std::uint32_t frameIndex) noexcept;
#else
MINSA_NDAPI bool renderFrame(float width, float height) noexcept;
#endif

/// Set mouse position separately because MouseEvent intentionally contains
/// only button and pressed/released state.
MINSA_API void setPointerPosition(float x, float y) noexcept;

/// Forward platform input directly to the UI context. Use this manual path when
/// Preloader is absent; calls must run on the UI/render thread. The Preloader
/// bridge queues its callbacks and drains them automatically from renderFrame().
/// true means the event was accepted by Minsa's dispatcher, not necessarily
/// consumed by a widget.
MINSA_NDAPI bool captureInput(const MouseEvent& event) noexcept;
MINSA_NDAPI bool captureInput(const TextInputEvent& event) noexcept;
MINSA_NDAPI bool captureInput(const KeyEvent& event) noexcept;
MINSA_NDAPI bool captureInput(const TouchEvent& event) noexcept;
MINSA_NDAPI bool captureInput(const ScrollEvent& event) noexcept;

/// True when libpreloader.so has been detected and its touch/key/text/mouse
/// callbacks are connected to the Minsa UI runtime. refreshPreloaderInput()
/// supports Preloader being loaded after libminsa.so.
MINSA_NDAPI bool isPreloaderInputAttached() noexcept;
MINSA_NDAPI bool refreshPreloaderInput() noexcept;

/// True when Preloader's public Mod Menu registration API is hooked and redirected to Minsa.
MINSA_NDAPI bool isPreloaderModMenuAttached() noexcept;
MINSA_NDAPI bool refreshPreloaderModMenu() noexcept;
MINSA_NDAPI std::string_view preloaderModMenuStatus() noexcept;

/// Ask Preloader to show/hide Android's soft keyboard (no-op without Preloader).
MINSA_API void showKeyboard() noexcept;
MINSA_API void hideKeyboard() noexcept;

/// Sound IDs used by JSON properties such as sound_name must be registered
/// before the corresponding control is activated.
MINSA_NDAPI bool loadSound(std::string_view soundId,
                           std::string_view filePath) noexcept;
MINSA_NDAPI bool unloadSound(std::string_view soundId) noexcept;
MINSA_API void updateAudio() noexcept;
MINSA_NDAPI std::string audioError();

namespace detail {
/// Called by Minsa's ELF constructor/destructor. Not part of the end-user API.
MINSA_API void initializeOnLibraryLoad() noexcept;
MINSA_API void shutdownOnLibraryUnload() noexcept;
} // namespace detail

} // namespace minsa::ui
