#ifndef BNOTE_TEXT_UTF8_H
#define BNOTE_TEXT_UTF8_H

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace bnote {

// Helpers for UTF-8 text. Functions that read text assume it is valid UTF-8.

// Encodes one Unicode code point as UTF-8. The code point must be a valid scalar value.
std::string encodeUtf8(char32_t codePoint);

// Splits valid UTF-8 text into code points.
std::vector<char32_t> toCodePoints(std::string_view text);

// Number of code points (characters) in the text.
std::size_t codePointCount(std::string_view text);

// Byte offset where the code point with the given index starts.
// Returns text.size() when the index is at or past the end.
std::size_t byteOffset(std::string_view text, std::size_t codePointIndex);

// How many terminal columns a code point occupies: 0 (combining), 1, or 2 (wide, e.g. CJK, emoji).
int codePointWidth(char32_t codePoint);

// Terminal columns used by the first `codePoints` characters of the text.
std::size_t displayWidth(std::string_view text, std::size_t codePoints);

// How many leading characters fit within `cells` terminal columns. A wide character
// that would straddle the limit is not counted.
std::size_t codePointsWithinWidth(std::string_view text, std::size_t cells);

// The part of the text that occupies terminal columns [fromCell, fromCell + maxCells).
// Characters only partly inside that range are left out.
std::string displaySlice(std::string_view text, std::size_t fromCell, std::size_t maxCells);

} // namespace bnote

#endif // BNOTE_TEXT_UTF8_H
