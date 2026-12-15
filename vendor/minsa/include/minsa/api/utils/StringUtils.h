#pragma once

#include "minsa/api/Global.h"

namespace minsa::utils {

/// Splits `text` at every occurrence of `delimiter`. Empty fields are kept: "a,,b" -> {"a", "", "b"}.
[[nodiscard]] inline std::vector<std::string_view> split(std::string_view text, std::string_view delimiter) {
    std::vector<std::string_view> parts;
    if (delimiter.empty()) {
        parts.push_back(text);
        return parts;
    }
    size_t start = 0;
    for (size_t end = text.find(delimiter); end != std::string_view::npos; end = text.find(delimiter, start)) {
        parts.push_back(text.substr(start, end - start));
        start = end + delimiter.size();
    }
    parts.push_back(text.substr(start));
    return parts;
}

template <class Range>
[[nodiscard]] std::string join(Range const& parts, std::string_view separator) {
    std::string result;
    bool        first = true;
    for (auto const& part : parts) {
        if (!first) result += separator;
        result += std::string_view(part);
        first   = false;
    }
    return result;
}

[[nodiscard]] constexpr std::string_view trimLeft(std::string_view text) noexcept {
    while (!text.empty() && (text.front() == ' ' || (text.front() >= '\t' && text.front() <= '\r')))
        text.remove_prefix(1);
    return text;
}

[[nodiscard]] constexpr std::string_view trimRight(std::string_view text) noexcept {
    while (!text.empty() && (text.back() == ' ' || (text.back() >= '\t' && text.back() <= '\r'))) text.remove_suffix(1);
    return text;
}

[[nodiscard]] constexpr std::string_view trim(std::string_view text) noexcept { return trimLeft(trimRight(text)); }

[[nodiscard]] inline std::string replaceAll(std::string text, std::string_view from, std::string_view to) {
    if (from.empty()) return text;
    for (size_t pos = text.find(from); pos != std::string::npos; pos = text.find(from, pos + to.size())) {
        text.replace(pos, from.size(), to);
    }
    return text;
}

[[nodiscard]] constexpr char toLower(char c) noexcept {
    return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c;
}
[[nodiscard]] constexpr char toUpper(char c) noexcept {
    return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
}

/// ASCII-only case conversion; bytes of multi-byte UTF-8 sequences are left untouched.
[[nodiscard]] inline std::string toLower(std::string_view text) {
    std::string result(text);
    std::ranges::transform(result, result.begin(), [](char c) { return toLower(c); });
    return result;
}

[[nodiscard]] inline std::string toUpper(std::string_view text) {
    std::string result(text);
    std::ranges::transform(result, result.begin(), [](char c) { return toUpper(c); });
    return result;
}

[[nodiscard]] constexpr bool equalsIgnoreCase(std::string_view lhs, std::string_view rhs) noexcept {
    if (lhs.size() != rhs.size()) return false;
    for (size_t i = 0; i < lhs.size(); ++i) {
        if (toLower(lhs[i]) != toLower(rhs[i])) return false;
    }
    return true;
}

} // namespace minsa::utils
