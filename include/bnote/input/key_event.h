#ifndef BNOTE_INPUT_KEY_EVENT_H
#define BNOTE_INPUT_KEY_EVENT_H

#include <cstdint>

namespace bnote {

enum class KeyType {
    Char,
    Enter,
    Backspace,
    Up,
    Down,
    Left,
    Right,
    Quit,
    ToggleWrap,
    Save,
    History,
    SaveExternal,
    Escape,
    Copy,       // Ctrl+C: copy the selection, or exit when nothing is selected
    ShiftUp,    // Shift with an arrow key: extend the selection
    ShiftDown,
    ShiftLeft,
    ShiftRight,
    Find,       // Ctrl+F: search the document
    Home,       // start of the line
    End,        // end of the line
    ShiftHome,  // Shift with Home/End: extend the selection to the line start/end
    ShiftEnd,
    WordLeft,   // Ctrl with Left/Right: move by word
    WordRight,
    ShiftWordLeft,  // Ctrl+Shift with Left/Right: extend the selection by word
    ShiftWordRight,
    Tab,        // indent: spaces to the next tab stop, or the selected lines
    BackTab,    // Shift+Tab: remove indentation from the current or selected lines
    JumpNext,      // F3: jump to the next highlight
    JumpPrevious,  // Shift+F3: jump to the previous highlight
    Highlight,  // F4: highlight the selected text and start choosing its color
    Unknown,
};

// A key that can be held down while other keys are pressed. Only terminals that report when keys are
// let go can say so (see Terminal::reportsHeldKeys); the others never report one.
enum class HeldKey : std::uint8_t {
    None,
    Jump,       // F3 (or Shift+F3)
    Highlight,  // F4
};

// A single logical key press. `ch` is the Unicode code point, and is only meaningful when type is Char.
// `held` is the key that was being held down when this one was pressed.
struct KeyEvent {
    KeyType type;
    char32_t ch = U'\0';
    HeldKey held = HeldKey::None;

    bool operator==(const KeyEvent& other) const {
        return type == other.type && ch == other.ch && held == other.held;
    }
    bool operator!=(const KeyEvent& other) const { return !(*this == other); }
};

} // namespace bnote

#endif // BNOTE_INPUT_KEY_EVENT_H
