#pragma once

#include "minsa/api/Global.h"

namespace minsa::utils::base64 {

inline constexpr std::string_view kAlphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

[[nodiscard]] inline std::string encode(std::span<uint8 const> data) {
    std::string out;
    out.reserve((data.size() + 2) / 3 * 4);
    for (size_t i = 0; i < data.size(); i += 3) {
        size_t const left   = data.size() - i;
        uint32 const chunk  = (uint32{data[i]} << 16) | (left > 1 ? uint32{data[i + 1]} << 8 : 0u)
                            | (left > 2 ? uint32{data[i + 2]} : 0u);
        out                += kAlphabet[(chunk >> 18) & 63];
        out                += kAlphabet[(chunk >> 12) & 63];
        out                += left > 1 ? kAlphabet[(chunk >> 6) & 63] : '=';
        out                += left > 2 ? kAlphabet[chunk & 63] : '=';
    }
    return out;
}

[[nodiscard]] inline std::string encode(std::string_view text) {
    return encode(std::span<uint8 const>(reinterpret_cast<uint8 const*>(text.data()), text.size()));
}

/// Decodes standard base64 (with or without padding). Returns std::nullopt for any other character.
[[nodiscard]] inline std::optional<std::vector<uint8>> decode(std::string_view text) {
    while (!text.empty() && text.back() == '=') text.remove_suffix(1);
    if (text.size() % 4 == 1) return std::nullopt;

    std::vector<uint8> out;
    out.reserve(text.size() * 3 / 4);
    uint32 buffer = 0;
    int    bits   = 0;
    for (char const c : text) {
        size_t const value = kAlphabet.find(c);
        if (value == std::string_view::npos) return std::nullopt;
        buffer  = (buffer << 6) | static_cast<uint32>(value);
        bits   += 6;
        if (bits >= 8) {
            bits -= 8;
            out.push_back(static_cast<uint8>((buffer >> bits) & 0xFF));
        }
    }
    return out;
}

} // namespace minsa::utils::base64
