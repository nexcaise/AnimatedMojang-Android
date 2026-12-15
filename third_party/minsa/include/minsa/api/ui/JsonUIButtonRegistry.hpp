#pragma once

#include "minsa/api/Global.h"

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>

namespace minsa::ui {

// ABI-compatible enum values used by Bedrock's ScreenController button system.
enum class JsonButtonState : int8 { Up = 0, Down = 1, None = 2 };
enum class JsonButtonPreviousState : int32 { Any = 0, Down = 1, Up = 2, NotDown = 3, NotUp = 4 };
enum class JsonButtonViewRequest : uint32 {
    None = 0, Refresh = 1u << 0, PointerHeldEventsRequest = 1u << 1,
    PointerHeldEventsCancel = 1u << 2, DelayedFocusRefresh = 1u << 3,
    Exit = 1u << 4, ConsumeEvent = 1u << 5
};

using JsonUIButtonCallback = std::function<JsonButtonViewRequest(void*)>;

/// Registers callbacks for names used by JSON UI button mappings (for example button.minsa_mods_open).
class MINSA_API JsonUIButtonRegistry final {
public:
    static JsonUIButtonRegistry& getInstance() noexcept;
    MINSA_NDAPI bool registerButton(std::string name, JsonButtonState state,
                                    JsonButtonPreviousState previousState,
                                    JsonUIButtonCallback callback);
    MINSA_API bool unregisterButton(std::string_view name);
    MINSA_NDAPI std::size_t size() const noexcept;

private:
    JsonUIButtonRegistry() = default;
    ~JsonUIButtonRegistry() = default;
    JsonUIButtonRegistry(const JsonUIButtonRegistry&) = delete;
    JsonUIButtonRegistry& operator=(const JsonUIButtonRegistry&) = delete;
};

/// Installs the ScreenController::onOpen signature hook once. Safe to call if the game library is absent.
MINSA_NDAPI bool installJsonUIButtonHook() noexcept;
MINSA_API void uninstallJsonUIButtonHook() noexcept;

} // namespace minsa::ui
