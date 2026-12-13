#include "bnote/text/utf8.h"

namespace bnote {

namespace {

bool isContinuation(unsigned char byte) {
    return (byte & 0xC0) == 0x80;
}

// Number of bytes in the sequence that starts with `lead`. Invalid leads count as one byte.
std::size_t sequenceLength(unsigned char lead) {
    if (lead < 0x80) return 1;
    if ((lead & 0xE0) == 0xC0) return 2;
    if ((lead & 0xF0) == 0xE0) return 3;
    if ((lead & 0xF8) == 0xF0) return 4;
    return 1;
}

char32_t decodeAt(std::string_view text, std::size_t start, std::size_t length) {
    const auto lead = static_cast<unsigned char>(text[start]);
    if (length == 1) {
        return lead;
    }
    const unsigned char leadMask = length == 2 ? 0x1F : (length == 3 ? 0x0F : 0x07);
    char32_t codePoint = lead & leadMask;
    for (std::size_t i = 1; i < length; ++i) {
        codePoint = (codePoint << 6) | (static_cast<unsigned char>(text[start + i]) & 0x3F);
    }
    return codePoint;
}

// Terminal width ranges for East Asian Wide and Fullwidth characters, and common emoji.
// This is an approximation of wcwidth(), not a full implementation.
bool isWide(char32_t cp) {
    struct Range { char32_t first; char32_t last; };
    static constexpr Range kWide[] = {
        {0x1100, 0x115F},   {0x2E80, 0x303E},   {0x3041, 0x33FF},   {0x3400, 0x4DBF},
        {0x4E00, 0x9FFF},   {0xA000, 0xA4CF},   {0xAC00, 0xD7A3},   {0xF900, 0xFAFF},
        {0xFE30, 0xFE4F},   {0xFF00, 0xFF60},   {0xFFE0, 0xFFE6},   {0x1F300, 0x1F64F},
        {0x1F900, 0x1F9FF}, {0x20000, 0x3FFFD},
    };
    for (const Range& range : kWide) {
        if (cp >= range.first && cp <= range.last) {
            return true;
        }
    }
    return false;
}

} // namespace

std::string encodeUtf8(char32_t cp) {
    std::string out;
    if (cp < 0x80) {
        out += static_cast<char>(cp);
    } else if (cp < 0x800) {
        out += static_cast<char>(0xC0 | (cp >> 6));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else if (cp < 0x10000) {
        out += static_cast<char>(0xE0 | (cp >> 12));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    } else {
        out += static_cast<char>(0xF0 | (cp >> 18));
        out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
        out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
        out += static_cast<char>(0x80 | (cp & 0x3F));
    }
    return out;
}

std::vector<char32_t> toCodePoints(std::string_view text) {
    std::vector<char32_t> result;
    std::size_t i = 0;
    while (i < text.size()) {
        const std::size_t length = sequenceLength(static_cast<unsigned char>(text[i]));
        result.push_back(decodeAt(text, i, length));
        i += length;
    }
    return result;
}

std::size_t codePointCount(std::string_view text) {
    std::size_t count = 0;
    for (char c : text) {
        if (!isContinuation(static_cast<unsigned char>(c))) {
            ++count;
        }
    }
    return count;
}

std::size_t byteOffset(std::string_view text, std::size_t codePointIndex) {
    std::size_t seen = 0;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (!isContinuation(static_cast<unsigned char>(text[i]))) {
            if (seen == codePointIndex) {
                return i;
            }
            ++seen;
        }
    }
    return text.size();
}

int codePointWidth(char32_t cp) {
    if (cp >= 0x0300 && cp <= 0x036F) {
        return 0; // combining diacritical marks attach to the previous character
    }
    return isWide(cp) ? 2 : 1;
}

std::size_t displayWidth(std::string_view text, std::size_t codePoints) {
    std::size_t width = 0;
    std::size_t i = 0;
    for (std::size_t seen = 0; seen < codePoints && i < text.size(); ++seen) {
        const std::size_t length = sequenceLength(static_cast<unsigned char>(text[i]));
        width += static_cast<std::size_t>(codePointWidth(decodeAt(text, i, length)));
        i += length;
    }
    return width;
}

std::size_t codePointsWithinWidth(std::string_view text, std::size_t cells) {
    std::size_t count = 0;
    std::size_t used = 0;
    for (char32_t cp : toCodePoints(text)) {
        const auto width = static_cast<std::size_t>(codePointWidth(cp));
        if (used + width > cells) {
            break;
        }
        used += width;
        ++count;
    }
    return count;
}

std::string displaySlice(std::string_view text, std::size_t fromCell, std::size_t maxCells) {
    const std::size_t toCell = fromCell + maxCells;
    std::string out;
    std::size_t cell = 0;
    for (char32_t cp : toCodePoints(text)) {
        if (cell >= toCell) {
            break;
        }
        const auto width = static_cast<std::size_t>(codePointWidth(cp));
        if (cell >= fromCell && cell + width <= toCell) {
            out += encodeUtf8(cp);
        }
        cell += width;
    }
    return out;
}

} // namespace bnote
