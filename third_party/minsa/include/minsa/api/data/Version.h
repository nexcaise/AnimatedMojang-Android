#pragma once

#include <compare>
#include <tuple>
#include <variant>

#include "minsa/api/Global.h"

namespace minsa::data {

/// Semantic version (https://semver.org): major.minor.patch[-preRelease][+build].
///
/// Ordering follows the specification: build metadata is ignored, and a pre-release version sorts
/// before the release it precedes (1.0.0-rc.1 < 1.0.0).
class MINSA_API Version {
public:
    uint16      major{};
    uint16      minor{};
    uint16      patch{};
    std::string preRelease; // dot separated identifiers, empty for a release
    std::string build;      // build metadata, ignored when comparing

    constexpr Version() = default;
    constexpr Version(uint16 major, uint16 minor, uint16 patch, std::string preRelease = {}, std::string build = {})
    : major(major),
      minor(minor),
      patch(patch),
      preRelease(std::move(preRelease)),
      build(std::move(build)) {}

    /// Parses "1.2.3", "1.2.3-beta.1" or "1.2.3-rc.1+build.5". Returns std::nullopt on malformed input.
    [[nodiscard]] static std::optional<Version> parse(std::string_view text);

    [[nodiscard]] std::string toString() const;

    [[nodiscard]] bool isPreRelease() const noexcept { return !preRelease.empty(); }

    [[nodiscard]] std::strong_ordering operator<=>(Version const& other) const;
    [[nodiscard]] bool                 operator==(Version const& other) const { return (*this <=> other) == 0; }
};

} // namespace minsa::data
