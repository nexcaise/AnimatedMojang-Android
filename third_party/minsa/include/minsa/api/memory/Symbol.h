#pragma once

#include "minsa/api/memory/Memory.h"

namespace minsa::memory {

/// Address of an exported (dynamic) symbol of `module`, 0 when the module or symbol is missing.
/// `module` is matched like dlopen() names: full path, path suffix or file name.
MINSA_NDAPI Address resolveSymbol(std::string_view module, std::string_view name);

/// Lowest mapped address of `module`, 0 when it is not loaded.
MINSA_NDAPI Address moduleBase(std::string_view module);

/// Full path of `module` as the loader knows it, empty when it is not loaded.
MINSA_NDAPI std::string modulePath(std::string_view module);

/// Module that signatures, symbols and vtable slots are resolved in when none is given.
/// Default library, "libc.so".
MINSA_NDAPI std::string defaultModule();
MINSA_API void          setDefaultModule(std::string_view module);

/// Identifies a function by its dynamic symbol name.
class SymbolView {
public:
    constexpr explicit SymbolView(std::string_view name) noexcept : mName(name) {}

    [[nodiscard]] constexpr SymbolView in(std::string_view module) const noexcept {
        SymbolView copy = *this;
        copy.mModule    = module;
        return copy;
    }

    [[nodiscard]] FuncPtr resolve() const {
        auto const address = resolveSymbol(mModule.empty() ? defaultModule() : std::string(mModule), mName);
        return reinterpret_cast<FuncPtr>(address);
    }

private:
    std::string_view mName;
    std::string_view mModule;
};

[[nodiscard]] constexpr SymbolView symbol(std::string_view name) noexcept { return SymbolView{name}; }

} // namespace minsa::memory
