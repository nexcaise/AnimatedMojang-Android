#pragma once

#include "minsa/api/Global.h"
#include "minsa/api/ui/document.hpp"
#include "minsa/api/ui/ui.hpp"

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace minsa::modmenu {

enum class ConfigType : uint8 {
    Toggle, SliderInt, SliderFloat, Radio, Color, Keybind, Text, Button
};

struct ConfigEntry {
    std::string key;
    std::string displayName;
    ConfigType type{ConfigType::Text};
    std::string defaultValue;
    std::string minValue;
    std::string maxValue;
    std::string dependsOn;
    std::vector<std::string> choices;
    /// Optional live value imported from another registry; when empty, defaultValue is used.
    std::string currentValue;
};

struct ModuleInfo {
    std::string moduleId;
    std::string displayName;
    std::string description;
    std::string modId;
    bool defaultEnabled{false};
    bool hideInHudEditor{false};
    std::vector<ConfigEntry> configs;
    std::function<void(std::string_view moduleId, bool enabled)> onToggle;
    std::function<void(std::string_view moduleId, std::string_view key, std::string_view value)> onConfigChanged;
    std::function<void(std::string_view moduleId, std::string_view key, bool isDown)> onKeybind;
    /// Optional Preloader-compatible advanced configuration schema JSON.
    std::string configSchemaJson;
};

struct ModuleSnapshot {
    ModuleInfo info;
    bool enabled{false};
    std::vector<std::string> configValues;
    /// Every stored value by key, including keys declared only in configSchemaJson.
    std::unordered_map<std::string, std::string> values;
    std::string configSchemaJson;
    std::uint64_t configSchemaRevision{};
};

/// Process-wide mod registry. Registry entries are keyed by moduleId and owned by modId.
class MINSA_API ModMenuRegistry final {
public:
    static ModMenuRegistry& getInstance() noexcept;

    MINSA_NDAPI bool registerModule(ModuleInfo info);
    MINSA_API void unregisterModule(std::string_view moduleId);
    MINSA_API void unregisterModulesForMod(std::string_view modId);
    MINSA_API bool setModuleEnabled(std::string_view moduleId, bool enabled);
    MINSA_API bool setConfigValue(std::string_view moduleId, std::string_view key, std::string value);
    /// Fires onConfigChanged even when the value is unchanged (action buttons).
    MINSA_API bool triggerAction(std::string_view moduleId, std::string_view key, std::string_view value);
    /// True once after open()/openModuleSettings(); moduleId is empty for the mod list.
    MINSA_NDAPI bool consumeOpenRequest(std::string& moduleId);
    /// Android Back: true while the menu (or its HUD editor) wants the key.
    MINSA_NDAPI bool wantsBack() const;
    MINSA_API void requestBack();
    MINSA_NDAPI bool consumeBackRequest();
    /// Keeps Back while the menu is closed but still drawing (HUD editor).
    MINSA_API void setBackCapture(bool capture);
    MINSA_API bool setConfigSchemaJson(std::string_view moduleId, std::string_view schemaJson);
    MINSA_API void clearConfigSchema(std::string_view moduleId);
    /// Internal sync path for external registries; deliberately does not invoke onToggle.
    MINSA_API bool syncModuleEnabled(std::string_view moduleId, bool enabled);
    MINSA_API bool syncConfigValue(std::string_view moduleId, std::string_view key, std::string value);
    MINSA_API bool dispatchKeybind(std::string_view moduleId, std::string_view key, bool isDown);
    MINSA_NDAPI std::optional<ModuleSnapshot> getModule(std::string_view moduleId) const;
    MINSA_API std::vector<ModuleSnapshot> getModules() const;
    MINSA_API std::size_t size() const noexcept;

    /// Opens/closes the Minsa-rendered in-game mod menu overlay.
    MINSA_API void open();
    MINSA_NDAPI bool openModuleSettings(std::string_view moduleId);
    MINSA_API void close();
    MINSA_NDAPI bool isOpen() const noexcept;

    /// Called by Minsa's renderFrame after the host document has rendered.
    MINSA_API void render(ui::Context& context, const ui::Rect& viewport);

private:
    ModMenuRegistry();
    ~ModMenuRegistry();
    ModMenuRegistry(const ModMenuRegistry&) = delete;
    ModMenuRegistry& operator=(const ModMenuRegistry&) = delete;
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

/// Compatibility facade for libraries using the Preloader-style Mod Menu API.
MINSA_NDAPI bool registerModule(ModuleInfo info);
MINSA_API void unregisterModule(std::string_view moduleId);
MINSA_API void setModuleEnabled(std::string_view moduleId, bool enabled);
MINSA_API bool setConfigValue(std::string_view moduleId, std::string_view key, std::string value);
MINSA_API bool setConfigSchemaJson(std::string_view moduleId, std::string_view schemaJson);
MINSA_API void clearConfigSchema(std::string_view moduleId);
MINSA_API void openMenu();
MINSA_API void closeMenu();

} // namespace minsa::modmenu
