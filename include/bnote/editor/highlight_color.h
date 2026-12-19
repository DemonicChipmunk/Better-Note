#ifndef BNOTE_EDITOR_HIGHLIGHT_COLOR_H
#define BNOTE_EDITOR_HIGHLIGHT_COLOR_H

#include <cstdint>

namespace bnote {

// The color of a highlight: three bits, one for each of red, green and blue, so a highlight can
// be any of the eight mixes. The bits are in the same order as the eight basic terminal colors
// (black, red, green, yellow, blue, magenta, cyan, white), so a color is also that color's
// number in a terminal escape sequence.
using HighlightColor = std::uint8_t;

inline constexpr HighlightColor kRedChannel = 1;
inline constexpr HighlightColor kGreenChannel = 2;
inline constexpr HighlightColor kBlueChannel = 4;

inline constexpr HighlightColor kBlack = 0;
inline constexpr HighlightColor kRed = kRedChannel;
inline constexpr HighlightColor kGreen = kGreenChannel;
inline constexpr HighlightColor kYellow = kRedChannel | kGreenChannel;
inline constexpr HighlightColor kBlue = kBlueChannel;
inline constexpr HighlightColor kMagenta = kRedChannel | kBlueChannel;
inline constexpr HighlightColor kCyan = kGreenChannel | kBlueChannel;
inline constexpr HighlightColor kWhite = kRedChannel | kGreenChannel | kBlueChannel;

// The color a new highlight gets.
inline constexpr HighlightColor kDefaultHighlightColor = kYellow;
// The largest valid color value; every value from 0 to this is a color.
inline constexpr HighlightColor kMaxHighlightColor = kWhite;

// The color's name in words, for messages: "black", "red", ... "white". `color` is 0 to 7.
inline const char* highlightColorName(HighlightColor color) {
    static constexpr const char* kNames[] = {"black", "red", "green", "yellow", "blue", "magenta", "cyan", "white"};
    return kNames[color & kMaxHighlightColor];
}

} // namespace bnote

#endif // BNOTE_EDITOR_HIGHLIGHT_COLOR_H
