#pragma once

#include "minsa/api/Global.h"

#include "minsa/api/ui/ui.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <variant>
#include <vector>

namespace minsa::ui {

// JSON-compatible data value used by the binding layer. Objects and arrays
// can be nested and addressed using dotted paths (for example player.name).
struct MINSA_API DataValue {
    using Array = std::vector<DataValue>;
    using Object = std::unordered_map<std::string, DataValue>;
    using Storage = std::variant<std::monostate, bool, double, std::string, Array, Object>;

    Storage value{};

    DataValue() = default;
    DataValue(std::nullptr_t) : value(std::monostate{}) {}
    DataValue(bool v) : value(v) {}
    DataValue(int v) : value(static_cast<double>(v)) {}
    DataValue(std::size_t v) : value(static_cast<double>(v)) {}
    DataValue(float v) : value(static_cast<double>(v)) {}
    DataValue(double v) : value(v) {}
    DataValue(const char* v) : value(std::string(v ? v : "")) {}
    DataValue(std::string v) : value(std::move(v)) {}
    DataValue(Array v) : value(std::move(v)) {}
    DataValue(Object v) : value(std::move(v)) {}

    bool isNull() const noexcept;
    bool asBool(bool fallback = false) const noexcept;
    double asNumber(double fallback = 0.0) const noexcept;
    std::string asString(std::string fallback = {}) const;
    const Array* asArray() const noexcept;
    Array* asArray() noexcept;
    const Object* asObject() const noexcept;
    Object* asObject() noexcept;
};

class MINSA_API DataModel final {
public:
    void set(std::string_view path, DataValue value);
    const DataValue* get(std::string_view path) const;
    DataValue* get(std::string_view path);
    bool contains(std::string_view path) const;
    void clear() noexcept;
    const DataValue::Object& root() const noexcept { return root_; }

private:
    DataValue::Object root_;
};

// JSON-authored UI document. This is a Minecraft-JSON-UI-inspired schema, not
// a drop-in Bedrock JSON UI parser. Layout is resolved at runtime against the
// viewport supplied to render().

// A custom JSON UI renderer is an element implementation selected by the
// JSON field {"type":"custom", "renderer":"name"}. This is distinct from
// the OpenGL/Vulkan GPU backend selected when building Minsa UI.
struct MINSA_API CustomElementRenderContext {
    Context& ui;
    Rect bounds;
    std::string_view elementId;
    const DataModel& data;
    const DataValue::Object& properties;

    const DataValue* property(std::string_view name) const;
    std::string stringProperty(std::string_view name, std::string fallback = {}) const;
    double numberProperty(std::string_view name, double fallback = 0.0) const;
    bool boolProperty(std::string_view name, bool fallback = false) const;
};

using CustomElementRenderer = std::function<void(CustomElementRenderContext&)>;

class MINSA_API Document final {
public:
    Document();
    ~Document();
    Document(const Document&) = delete;
    Document& operator=(const Document&) = delete;
    Document(Document&&) noexcept;
    Document& operator=(Document&&) noexcept;

    bool loadJson(std::string_view json, std::string* error = nullptr);
    // Add a Bedrock-style UI resource file containing {"namespace": ...,
    // "definition_name": {...}} entries. Files can be added in any order.
    bool addResourceJson(std::string_view json, std::string* error = nullptr);
    // Resolve and load a namespaced definition such as "hud.screen".
    bool loadResource(std::string_view qualifiedName, std::string* error = nullptr);
    void clear();
    void render(Context& context, const Rect& viewport);

    DataModel& data() noexcept;
    const DataModel& data() const noexcept;
    void setData(std::string_view path, DataValue value);

    // Registers a renderer for JSON elements with type="custom" and a
    // matching "renderer" name. Re-registering replaces the previous handler.
    bool registerCustomElementRenderer(std::string name, CustomElementRenderer renderer);
    bool unregisterCustomElementRenderer(std::string_view name);
    bool hasCustomElementRenderer(std::string_view name) const;
    using TextureResolver = std::function<std::uint64_t(std::string_view)>;
    void setTextureResolver(TextureResolver resolver);
    const std::string& lastError() const noexcept;
    std::size_t elementCount() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace minsa::ui
