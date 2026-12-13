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
    Unknown,
};

// A single logical key press. `ch` is only meaningful when type is Char.
struct KeyEvent {
    KeyType type;
    char ch = '\0';

    bool operator==(const KeyEvent& other) const {
        return type == other.type && ch == other.ch;
    }
    bool operator!=(const KeyEvent& other) const { return !(*this == other); }
};

} // namespace bnote

#endif // BNOTE_INPUT_KEY_EVENT_H
