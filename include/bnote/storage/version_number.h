#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace bnote {

// A bnote version such as 0.2.0: three whole numbers, compared as numbers (0.10.0 is newer than 0.9.0).
struct VersionNumber {
    int major;
    int minor;
    int patch;

    bool operator==(const VersionNumber& other) const {
        return major == other.major && minor == other.minor && patch == other.patch;
    }
    bool operator<(const VersionNumber& other) const {
        if (major != other.major) return major < other.major;
        if (minor != other.minor) return minor < other.minor;
        return patch < other.patch;
    }
};

// Reads "major.minor.patch": exactly three runs of digits separated by dots, nothing else.
// Returns nullopt for anything that is not that (including numbers too large to be a version).
std::optional<VersionNumber> parseVersionNumber(std::string_view text);

std::string toString(const VersionNumber& version);

}  // namespace bnote
