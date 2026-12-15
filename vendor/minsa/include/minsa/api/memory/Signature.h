#pragma once

#include "minsa/api/memory/Memory.h"
#include "minsa/api/memory/Symbol.h"

namespace minsa::memory {

/// Address of the first match of `pattern` in `module`, 0 when nothing matches.
///
/// A pattern is a sequence of two-digit hex bytes and full-byte wildcards (`?` or `??`), separated by
/// spaces: "FD 7B BF A9 ?? ?? ?? 94". The default scan scope is the executable segments.
MINSA_NDAPI Address resolveSignature(std::string_view module, std::string_view pattern, Scan scan = Scan::Executable);

/// Maps every pattern to its address; 0 for a pattern that was not found.
MINSA_NDAPI std::unordered_map<std::string, Address>
resolveSignatures(std::string_view module, std::span<std::string_view const> patterns, Scan scan = Scan::Executable);

/// Tries the patterns in order and returns the first match; 0 when none of them is found.
MINSA_NDAPI Address resolveSignatureWithFallbacks(
    std::string_view                  module,
    std::span<std::string_view const> patterns,
    Scan                              scan = Scan::Executable
);

inline std::unordered_map<std::string, Address> resolveSignatures(
    std::string_view                        module,
    std::initializer_list<std::string_view> patterns,
    Scan                                    scan = Scan::Executable
) {
    return resolveSignatures(module, std::span<std::string_view const>(patterns.begin(), patterns.size()), scan);
}

inline Address resolveSignatureWithFallbacks(
    std::string_view                        module,
    std::initializer_list<std::string_view> patterns,
    Scan                                    scan = Scan::Executable
) {
    return resolveSignatureWithFallbacks(
        module,
        std::span<std::string_view const>(patterns.begin(), patterns.size()),
        scan
    );
}

/// Identifies a function by a byte signature; several signatures are tried in order.
template <size_t N>
class SignatureList {
public:
    constexpr explicit SignatureList(std::array<std::string_view, N> patterns) noexcept : mPatterns(patterns) {}

    [[nodiscard]] constexpr SignatureList in(std::string_view module) const noexcept {
        SignatureList copy = *this;
        copy.mModule       = module;
        return copy;
    }

    [[nodiscard]] FuncPtr resolve() const {
        std::string const module = mModule.empty() ? defaultModule() : std::string(mModule);
        for (auto const pattern : mPatterns) {
            if (auto const address = resolveSignature(module, pattern)) return reinterpret_cast<FuncPtr>(address);
        }
        return nullptr;
    }

private:
    std::array<std::string_view, N> mPatterns;
    std::string_view                mModule;
};

/// signature("FD 7B BF A9 ?? ?? ?? 94").in("libminecraftpe.so")
[[nodiscard]] constexpr SignatureList<1> signature(std::string_view pattern) noexcept {
    return SignatureList<1>{{pattern}};
}

/// signatures("sigA", "sigB") - a hook uses the first one that matches. Written as a call instead of
/// a braced list because the preprocessor would split a braced list at its commas.
template <class... Patterns>
    requires(sizeof...(Patterns) > 0 && (std::is_convertible_v<Patterns, std::string_view> && ...))
[[nodiscard]] constexpr SignatureList<sizeof...(Patterns)> signatures(Patterns... patterns) noexcept {
    return SignatureList<sizeof...(Patterns)>{{std::string_view(patterns)...}};
}

} // namespace minsa::memory
