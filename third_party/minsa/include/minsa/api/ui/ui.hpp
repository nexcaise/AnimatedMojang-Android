#pragma once

#include "minsa/api/Global.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#if defined(MINSA_UI_RENDERER_VULKAN)
#  include <vulkan/vulkan.h>
#endif

namespace minsa::ui {

struct Vec2 { float x{}; float y{}; };
struct Rect { float x{}; float y{}; float width{}; float height{}; };
struct InputSnapshot {
    std::vector<Rect> hitBoxes;
    bool textInputFocused{false};
    float pointerX{0.0f};
    float pointerY{0.0f};
};
struct Color { float r{1.0f}; float g{1.0f}; float b{1.0f}; float a{1.0f}; };

// MouseEvent has no position by design. Call setPointerPosition() separately.
// button: 0 = primary/left, 1 = secondary/right, 2 = middle.
struct MouseEvent { int button{}; bool isDown{}; };
struct TextInputEvent { std::string text; };
// keyCode is the platform key code. Android KEYCODE_DEL (67) and
// KEYCODE_ENTER (66), plus ASCII backspace/enter codes, are recognized.
// unicodeChar is a Unicode code point, not a UTF-8 byte.
struct KeyEvent { int keyCode{}; unsigned int unicodeChar{}; bool isKeyDown{}; };
// action follows Android MotionEvent action constants:
// DOWN=0, UP=1, MOVE=2, CANCEL=3, POINTER_DOWN=5, POINTER_UP=6.
struct TouchEvent { int action{}; int pointerId{}; float x{}; float y{}; };
struct ScrollEvent { float x{}; float y{}; float deltaX{}; float deltaY{}; };

// A renderer command is a backend-independent drawing request. Texture handles
// are owned by the host/custom renderer and are never deleted by Minsa UI.
enum class DrawCommandType : std::uint8_t { Rectangle, Text, Image, Sprite };
struct DrawCommand {
    DrawCommandType type{DrawCommandType::Rectangle};
    Rect bounds{};
    Color color{};
    Rect uv{0.0f, 0.0f, 1.0f, 1.0f};
    std::uint64_t texture{};
    float rotationRadians{};
    std::string text;
    bool hasClip{false};
    Rect clip{};
};

// Optional host draw-command sink for applications that want to consume Minsa UI
// draw commands themselves. This is not the JSON `type: custom` element system.
class MINSA_API ExternalDrawCommandSink {
public:
    virtual ~ExternalDrawCommandSink() = default;
    virtual bool beginFrame(float width, float height, std::string& error) = 0;
    virtual bool submit(const DrawCommand& command, std::string& error) = 0;
    virtual bool endFrame(std::string& error) = 0;
};

class MINSA_API SoundPlayer {
public:
    virtual ~SoundPlayer() = default;
    virtual void play(std::string_view soundId, float volume, float pitch) = 0;
};

enum class TouchAction : int { Down=0, Up=1, Move=2, Cancel=3, PointerDown=5, PointerUp=6 };
enum class ButtonVariant : std::uint8_t { Primary, Secondary, Icon };
enum class DateTimeMode : std::uint8_t { Date, Time, DateTime };

#if defined(MINSA_UI_RENDERER_VULKAN)
// The host application owns the VkInstance, VkDevice, swapchain and render pass.
// The supplied render pass subpass must contain exactly one color attachment,
// be compatible with UI blending, and match the requested sample count.
struct VulkanInitInfo {
    VkPhysicalDevice physicalDevice{VK_NULL_HANDLE};
    VkDevice device{VK_NULL_HANDLE};
    VkRenderPass renderPass{VK_NULL_HANDLE};
    std::uint32_t subpass{0};
    std::uint32_t frameCount{2};
    std::uint32_t maxVerticesPerFrame{262144};
    VkSampleCountFlagBits samples{VK_SAMPLE_COUNT_1_BIT};
};
#endif

class MINSA_API Context final {
public:
    Context();
    ~Context();
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
    Context(Context&&) noexcept;
    Context& operator=(Context&&) noexcept;

#if defined(MINSA_UI_RENDERER_OPENGL)
    // Call while the application's GLES 3.x context is current on this thread.
    bool initialize();
    // Call inside the application's active GLES context after endFrame().
    bool render();
#elif defined(MINSA_UI_RENDERER_VULKAN)
    bool initialize(const VulkanInitInfo& info);
    // Record inside an active compatible render pass. frameIndex must be valid
    // and its GPU work must be safe to update.
    bool render(VkCommandBuffer commandBuffer, std::uint32_t frameIndex);
#elif defined(MINSA_UI_RENDERER_EXTERNAL)
    // No platform graphics dependency. setExternalDrawCommandSink() is required.
    bool initialize();
    bool render();
#else
#  error "Select MINSA_UI_RENDERER_OPENGL or MINSA_UI_RENDERER_VULKAN in the build."
#endif

    void shutdown();
    /// Like shutdown() after the graphics context was lost; initialize() again afterwards.
    void abandonGraphics() noexcept;
    // Optional external GPU-command sink. JSON custom elements are registered
    // separately on Document through registerCustomElementRenderer().
    bool setExternalDrawCommandSink(ExternalDrawCommandSink* sink) noexcept;
    void setSoundPlayer(SoundPlayer* player) noexcept;
    void playSound(std::string_view soundId, float volume = 1.0f, float pitch = 1.0f);
    bool isInitialized() const noexcept;
    const std::string& lastError() const noexcept;

    // Frame dimensions are physical framebuffer pixels, origin at top-left.
    void beginFrame(float width, float height);
    void endFrame();

    // Drawing primitives.
    void rect(const Rect& bounds, const Color& color);
    // Images and sprites are rendered by ExternalDrawCommandSink. Built-in renderers
    // draw a tinted placeholder rectangle when no custom renderer is installed.
    void image(const Rect& bounds, std::uint64_t texture, const Color& tint = Color{});
    void sprite(const Rect& bounds, std::uint64_t texture, const Rect& uv,
                const Color& tint = Color{}, float rotationRadians = 0.0f);
    void pushClip(const Rect& bounds);
    void popClip();
    // Returns and consumes accumulated scroll delta when the pointer is inside.
    float consumeScrollY(const Rect& bounds);
    void panel(const Rect& bounds, const Color& fill,
               const Color& border = Color{0.22f, 0.24f, 0.28f, 1.0f},
               float borderWidth = 1.0f);
    float text(float x, float y, std::string_view value,
               const Color& color = Color{}, float pixelSize = 2.0f);

    // A click is reported once. ButtonVariant controls visual emphasis.
    bool button(std::string_view id, const Rect& bounds, std::string_view label,
                ButtonVariant variant = ButtonVariant::Primary);
    bool inputText(std::string_view id, const Rect& bounds, std::string& value,
                   std::string_view placeholder = "", float pixelSize = 2.0f);
    // Invisible click target for widgets drawn by the caller.
    bool hitArea(std::string_view id, const Rect& bounds);
    bool isPressed(std::string_view id) const noexcept;
    Vec2 pointer() const noexcept;
    /// Rectangle with one colour per corner, blended by the GPU.
    void gradient(const Rect& bounds, const Color& topLeft, const Color& topRight,
                  const Color& bottomRight, const Color& bottomLeft);
    bool textFocused() const noexcept;
    void clearFocus() noexcept;
    bool checkbox(std::string_view id, const Rect& bounds, std::string_view label,
                  bool& checked);
    bool radioButton(std::string_view id, const Rect& bounds, std::string_view label,
                     bool selected);
    bool toggle(std::string_view id, const Rect& bounds, bool& enabled);
    bool dropdown(std::string_view id, const Rect& bounds,
                  const std::vector<std::string>& options, std::size_t& selectedIndex);
    bool slider(std::string_view id, const Rect& bounds, float& value,
                float minimum, float maximum);
    // Date values use YYYY-MM-DD, time values HH:MM, and DateTime values
    // YYYY-MM-DD HH:MM. The picker is drawn by Minsa UI; no Android dialog needed.
    bool dateTimePicker(std::string_view id, const Rect& bounds, std::string& value,
                        DateTimeMode mode = DateTimeMode::Date);

    // Navigation widgets. Selection indices are zero-based.
    bool navBar(const Rect& bounds, std::string_view title,
                const std::vector<std::string>& items, std::size_t& selectedIndex);
    bool sidebar(const Rect& bounds, const std::vector<std::string>& items,
                 std::size_t& selectedIndex);
    bool tabBar(std::string_view id, const Rect& bounds,
                const std::vector<std::string>& tabs, std::size_t& selectedIndex);
    void breadcrumbs(const Rect& bounds, const std::vector<std::string>& segments,
                     const Color& color = Color{0.72f, 0.76f, 0.82f, 1.0f});
    bool pagination(std::string_view id, const Rect& bounds,
                    std::size_t& currentPage, std::size_t pageCount);
    bool hamburgerMenu(std::string_view id, const Rect& bounds, bool& open,
                       const std::vector<std::string>& items,
                       std::size_t& selectedIndex);

    // Information containers.
    void card(const Rect& bounds, std::string_view title, std::string_view body,
              const Color& fill = Color{0.10f, 0.12f, 0.16f, 1.0f});
    // Returns true when the confirm action is clicked. Closing/canceling sets open=false.
    bool modal(std::string_view id, const Rect& bounds, std::string_view title,
               std::string_view message, bool& open,
               std::string_view confirmLabel = "OK",
               std::string_view cancelLabel = "Cancel");
    bool accordion(std::string_view id, const Rect& bounds, std::string_view title,
                   std::string_view body, bool& expanded);
    bool carousel(std::string_view id, const Rect& bounds,
                  const std::vector<std::string>& slides, std::size_t& currentIndex);
    // The first row is the table header; remaining rows are data rows.
    void table(const Rect& bounds, const std::vector<std::vector<std::string>>& rows);

    // Feedback widgets. toast() is intentionally caller-controlled: draw it
    // only for the duration you want it visible. spinner phase is radians.
    void toast(const Rect& bounds, std::string_view message);
    void tooltip(std::string_view id, const Rect& anchor, std::string_view message);
    void progressBar(const Rect& bounds, float fraction,
                     const Color& fill = Color{0.20f, 0.58f, 0.92f, 1.0f});
    void spinner(const Rect& bounds, float phaseRadians,
                 const Color& color = Color{0.25f, 0.65f, 0.98f, 1.0f});
    void badge(const Rect& bounds, std::string_view label,
               const Color& color = Color{0.80f, 0.20f, 0.24f, 1.0f});

    /// Registers an invisible hit box over `bounds` so the Preloader bridge consumes every touch/mouse event
    /// inside it instead of passing it to the game. Call BEFORE drawing the widgets that should sit on top
    /// (later hit boxes win), e.g. for a full-screen modal surface.
    void blockInput(const Rect& bounds);

    // MouseEvent only carries button state; update its coordinates separately.
    void setPointerPosition(float x, float y) noexcept;
    // Feed events on the same UI/render thread. Context is not thread-safe.
    // For text fields, send either TextInputEvent or KeyEvent::unicodeChar for
    // a typed character, not both, to avoid duplicate insertion.
    void processEvent(const MouseEvent& event);
    void processEvent(const TextInputEvent& event);
    void processEvent(const KeyEvent& event);
    void processEvent(const TouchEvent& event);
    void processEvent(const ScrollEvent& event);

    // Whether an event belongs to an active UI target. The Preloader bridge uses
    // these checks to return false for events that should continue to the game.
    bool wantsInput(const MouseEvent& event) const noexcept;
    bool wantsInput(const TextInputEvent& event) const noexcept;
    bool wantsInput(const KeyEvent& event) const noexcept;
    bool wantsInput(const TouchEvent& event) const noexcept;
    InputSnapshot inputSnapshot() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace minsa::ui
