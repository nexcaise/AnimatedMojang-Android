#pragma once

#include "minsa/api/memory/Memory.h"
#include "minsa/api/memory/Symbol.h"

namespace minsa::memory {

/// Address point of a class's vtable (the first callable slot, behind the two Itanium ABI header
/// words), or nullptr. `abiSymbol` is the vtable symbol, e.g. "_ZTV3Foo".
///
/// When the symbol is not exported the vtable is found through the class's RTTI instead.
MINSA_NDAPI void** findVtable(std::string_view module, std::string_view abiSymbol);

/// Function stored in slot `index` of a vtable, 0 when the vtable can not be found.
MINSA_NDAPI Address resolveVtableFunction(std::string_view module, std::string_view abiSymbol, std::size_t index);

/// Identifies a function by a vtable slot.
class VTableSlotView {
public:
    constexpr VTableSlotView(std::string_view abiSymbol, std::size_t index) noexcept
    : mAbiSymbol(abiSymbol),
      mIndex(index) {}

    [[nodiscard]] constexpr VTableSlotView in(std::string_view module) const noexcept {
        VTableSlotView copy = *this;
        copy.mModule        = module;
        return copy;
    }

    [[nodiscard]] FuncPtr resolve() const {
        std::string const module = mModule.empty() ? defaultModule() : std::string(mModule);
        return reinterpret_cast<FuncPtr>(resolveVtableFunction(module, mAbiSymbol, mIndex));
    }

private:
    std::string_view mAbiSymbol;
    std::size_t      mIndex;
    std::string_view mModule;
};

[[nodiscard]] constexpr VTableSlotView vtableSlot(std::string_view abiSymbol, std::size_t index) noexcept {
    return VTableSlotView{abiSymbol, index};
}

} // namespace minsa::memory
