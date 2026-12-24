#ifndef BNOTE_INPUT_KEY_BINDINGS_H
#define BNOTE_INPUT_KEY_BINDINGS_H

#include <array>
#include <string_view>

#include "bnote/input/key_event.h"

// The bytes a terminal sends for each key, and the KeyType each one means.
//
// KeyDecoder only parses the framing of a sequence (ESC, '[' or 'O', parameter bytes, final
// byte) and then looks the result up in these tables, so it never needs to change for a new
// shortcut. To add one:
//   1. add a KeyType to key_event.h (skip if it already exists),
//   2. add one row to each table below that the key can arrive in, and
//   3. handle the KeyType in the editor, and
//   4. for a key that is not a character, make sure Windows can produce it: the console reports
//      key records, which terminal/console_keys.cpp turns into these sequences. The console key
//      tests fail until it does.
// Each sequence must appear in exactly one row of its table; the tests check this.
namespace bnote::bindings {

// A single byte: a control character such as Ctrl+Q, Tab or Enter.
struct ControlBinding {
    char byte;
    KeyType key;
};

// "ESC [" <params> <terminator>. `params` is the text between '[' and the terminator, e.g.
// "1;2" for Shift, "1;5" for Ctrl and "1;6" for Ctrl+Shift on a cursor key, or "" for none.
struct CsiBinding {
    char terminator;
    std::string_view params;
    KeyType key;
};

// "ESC O" <terminator>: SS3. xterm-style terminals send this for the cursor keys in application
// mode (which tmux, screen and full-screen programs often leave on) and for F1-F4 always.
// There are no parameters.
struct Ss3Binding {
    char terminator;
    KeyType key;
};

inline constexpr std::array kControlKeys = {
    ControlBinding{'\r', KeyType::Enter},
    ControlBinding{'\n', KeyType::Enter},
    ControlBinding{'\x08', KeyType::Backspace},
    ControlBinding{'\x7f', KeyType::Backspace},
    ControlBinding{'\t', KeyType::Tab},
    ControlBinding{'\x11', KeyType::Quit},       // Ctrl+Q
    ControlBinding{'\x13', KeyType::Save},       // Ctrl+S
    ControlBinding{'\x12', KeyType::History},    // Ctrl+R
    ControlBinding{'\x03', KeyType::Copy},       // Ctrl+C
    ControlBinding{'\x06', KeyType::Find},       // Ctrl+F
    ControlBinding{'\x17', KeyType::ToggleWrap}, // Ctrl+W
};

inline constexpr std::array kCsiKeys = {
    CsiBinding{'A', "", KeyType::Up},
    CsiBinding{'A', "1;2", KeyType::ShiftUp},
    CsiBinding{'B', "", KeyType::Down},
    CsiBinding{'B', "1;2", KeyType::ShiftDown},
    CsiBinding{'C', "", KeyType::Right},
    CsiBinding{'C', "1;2", KeyType::ShiftRight},
    CsiBinding{'C', "1;5", KeyType::WordRight},
    CsiBinding{'C', "1;6", KeyType::ShiftWordRight},
    CsiBinding{'D', "", KeyType::Left},
    CsiBinding{'D', "1;2", KeyType::ShiftLeft},
    CsiBinding{'D', "1;5", KeyType::WordLeft},
    CsiBinding{'D', "1;6", KeyType::ShiftWordLeft},
    CsiBinding{'H', "", KeyType::Home},
    CsiBinding{'H', "1;2", KeyType::ShiftHome},
    CsiBinding{'F', "", KeyType::End},
    CsiBinding{'F', "1;2", KeyType::ShiftEnd},
    CsiBinding{'Z', "", KeyType::BackTab},       // Shift+Tab
    CsiBinding{'~', "12", KeyType::Save},         // F2
    CsiBinding{'~', "13", KeyType::JumpNext},     // F3
    CsiBinding{'~', "13;2", KeyType::JumpPrevious}, // Shift+F3
    // Shift+F3 as xterm sends it. A bare "ESC [ R" is deliberately not F3: terminals use that
    // final byte to report the cursor position ("ESC [ <row> ; <col> R").
    CsiBinding{'R', "1;2", KeyType::JumpPrevious},
    CsiBinding{'~', "14", KeyType::Highlight},    // F4
    CsiBinding{'~', "24", KeyType::SaveExternal}, // F12
};

inline constexpr std::array kSs3Keys = {
    Ss3Binding{'A', KeyType::Up},
    Ss3Binding{'B', KeyType::Down},
    Ss3Binding{'C', KeyType::Right},
    Ss3Binding{'D', KeyType::Left},
    Ss3Binding{'H', KeyType::Home},
    Ss3Binding{'F', KeyType::End},
    Ss3Binding{'Q', KeyType::Save},      // F2
    Ss3Binding{'R', KeyType::JumpNext},  // F3
    Ss3Binding{'S', KeyType::Highlight}, // F4
};

} // namespace bnote::bindings

#endif // BNOTE_INPUT_KEY_BINDINGS_H
