#include "bnote/terminal/console_keys.h"

#include "bnote/text/utf8.h"

namespace bnote {

namespace {

// Windows virtual-key codes for the keys the editor understands.
constexpr unsigned kVkTab = 0x09;
constexpr unsigned kVkMenu = 0x12;  // the Alt key
constexpr unsigned kVkEnd = 0x23;
constexpr unsigned kVkHome = 0x24;
constexpr unsigned kVkLeft = 0x25;
constexpr unsigned kVkUp = 0x26;
constexpr unsigned kVkRight = 0x27;
constexpr unsigned kVkDown = 0x28;
constexpr unsigned kVkF2 = 0x71;
constexpr unsigned kVkF3 = 0x72;
constexpr unsigned kVkF4 = 0x73;
constexpr unsigned kVkF12 = 0x7B;

constexpr char32_t kReplacementCharacter = 0xFFFD;

// A cursor key and the final byte of its ANSI sequence.
struct CursorKey {
    unsigned virtualKey;
    char final;
};

constexpr CursorKey kCursorKeys[] = {
    {kVkUp, 'A'}, {kVkDown, 'B'}, {kVkRight, 'C'}, {kVkLeft, 'D'}, {kVkHome, 'H'}, {kVkEnd, 'F'},
};

// A function key and the number in its "ESC [ <number> ~" sequence.
struct FunctionKey {
    unsigned virtualKey;
    int number;
};

constexpr FunctionKey kFunctionKeys[] = {
    {kVkF2, 12}, {kVkF3, 13}, {kVkF4, 14}, {kVkF12, 24},
};

bool isHighSurrogate(char16_t unit) { return unit >= 0xD800 && unit <= 0xDBFF; }
bool isLowSurrogate(char16_t unit) { return unit >= 0xDC00 && unit <= 0xDFFF; }

// "ESC [ 1 ; <modifier> <final>" with xterm's modifier number (1 plus Shift 1 and Ctrl 4),
// or "ESC [ <final>" when no modifier is held.
std::string cursorSequence(char final, const ConsoleKey& key) {
    const int modifier = 1 + (key.shift ? 1 : 0) + (key.ctrl ? 4 : 0);
    if (modifier == 1) return std::string("\x1b[") + final;
    return "\x1b[1;" + std::to_string(modifier) + final;
}

// The function key's sequence. Only F3 has a modified form (Shift+F3, the previous highlight);
// every other modified function key is not used by the editor.
std::string functionSequence(const FunctionKey& function, const ConsoleKey& key) {
    const std::string number = std::to_string(function.number);
    if (key.ctrl) return {};
    if (key.shift) {
        return function.virtualKey == kVkF3 ? "\x1b[" + number + ";2~" : std::string();
    }
    return "\x1b[" + number + "~";
}

}  // namespace

std::string ConsoleKeyTranslator::bytesFor(const ConsoleKey& key) {
    // Typing a character with Alt and the numeric keypad delivers it when Alt is released.
    const bool altCode = key.virtualKey == kVkMenu && key.unit != 0;
    if (!key.down && !altCode) return {};
    // Alt on its own is a shortcut the editor does not use. AltGr (Ctrl and Alt together) is how
    // many keyboards type characters such as @, so those keys are kept.
    if (key.alt && !key.ctrl && !altCode) return {};

    std::string once;
    bool repeatable = true;
    if (key.unit != 0) {
        if (!isLowSurrogate(key.unit)) flushHighSurrogate(once);  // the pair was cut short
        if (key.virtualKey == kVkTab && key.shift && key.unit == u'\t') {
            once += "\x1b[Z";  // Shift+Tab arrives as a tab with Shift held
        } else if (isHighSurrogate(key.unit)) {
            highSurrogate_ = key.unit;  // wait for the low half
        } else {
            appendUnit(key.unit, once);
        }
    } else {
        for (const CursorKey& cursor : kCursorKeys) {
            if (cursor.virtualKey == key.virtualKey) once = cursorSequence(cursor.final, key);
        }
        for (const FunctionKey& function : kFunctionKeys) {
            if (function.virtualKey == key.virtualKey) {
                once = functionSequence(function, key);
                repeatable = false;
            }
        }
    }

    // A record can stand for several presses (a key held while the program was busy).
    if (!repeatable || key.repeat <= 1) return once;
    std::string out;
    for (unsigned i = 0; i < key.repeat; ++i) out += once;
    return out;
}

ConsoleKeyTranslator::Translated ConsoleKeyTranslator::feed(const ConsoleKey& key) {
    // What was held is what was down before this record, so a key never counts as held with itself.
    Translated result;
    result.held = f4Down_ ? HeldKey::Highlight : f3Down_ ? HeldKey::Jump : HeldKey::None;

    bool* tracked = key.virtualKey == kVkF3 ? &f3Down_ : key.virtualKey == kVkF4 ? &f4Down_ : nullptr;
    if (tracked != nullptr) {
        const bool autoRepeat = key.down && *tracked;  // pressed again without being let go
        *tracked = key.down;
        if (autoRepeat) return result;
    }
    result.bytes = bytesFor(key);
    return result;
}

void ConsoleKeyTranslator::reset() { f3Down_ = f4Down_ = false; }

void ConsoleKeyTranslator::appendUnit(char16_t unit, std::string& out) {
    if (isLowSurrogate(unit)) {
        // Completes a pair if a high half is waiting; on its own it is nothing sensible to show.
        const char32_t codePoint = highSurrogate_ != 0
            ? 0x10000 + ((static_cast<char32_t>(highSurrogate_) - 0xD800) << 10) + (unit - 0xDC00)
            : kReplacementCharacter;
        highSurrogate_ = 0;
        out += encodeUtf8(codePoint);
        return;
    }
    out += encodeUtf8(unit);
}

void ConsoleKeyTranslator::flushHighSurrogate(std::string& out) {
    // A high half followed by anything but its low half is as broken as a lone low half.
    if (highSurrogate_ == 0) return;
    highSurrogate_ = 0;
    out += encodeUtf8(kReplacementCharacter);
}

}  // namespace bnote
