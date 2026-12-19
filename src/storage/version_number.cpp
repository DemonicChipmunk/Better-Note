#include "bnote/storage/version_number.h"

#include <cstddef>

namespace bnote {

namespace {

// Far more than any real version needs; it only keeps the arithmetic from overflowing.
constexpr int kLargestPart = 1000000;

// Reads a run of digits at `pos`. Returns false when there is none or the number is too large.
bool readPart(std::string_view text, std::size_t& pos, int& out) {
    const std::size_t start = pos;
    int value = 0;
    while (pos < text.size() && text[pos] >= '0' && text[pos] <= '9') {
        value = value * 10 + (text[pos] - '0');
        if (value > kLargestPart) return false;
        ++pos;
    }
    out = value;
    return pos > start;
}

}  // namespace

std::optional<VersionNumber> parseVersionNumber(std::string_view text) {
    VersionNumber version{};
    int* const parts[] = {&version.major, &version.minor, &version.patch};
    std::size_t pos = 0;
    for (int i = 0; i < 3; ++i) {
        if (i > 0) {
            if (pos >= text.size() || text[pos] != '.') return std::nullopt;
            ++pos;
        }
        if (!readPart(text, pos, *parts[i])) return std::nullopt;
    }
    if (pos != text.size()) return std::nullopt;
    return version;
}

std::string toString(const VersionNumber& version) {
    return std::to_string(version.major) + "." + std::to_string(version.minor) + "." + std::to_string(version.patch);
}

}  // namespace bnote
