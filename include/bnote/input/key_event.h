#ifndef BNOTE_INPUT_KEY_EVENT_H
#define BNOTE_INPUT_KEY_EVENT_H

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

// A single logical key press. `ch` is the Unicode code point, and is only meaningful when type is Char.
struct KeyEvent {
    KeyType type;
    char32_t ch = U'\0';

    bool operator==(const KeyEvent& other) const {
        return type == other.type && ch == other.ch;
    }
    bool operator!=(const KeyEvent& other) const { return !(*this == other); }
};

} // namespace bnote

#endif // BNOTE_INPUT_KEY_EVENT_H
