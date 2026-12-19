#pragma once

#include <string>

#include "bnote/input/key_event.h"

namespace bnote {

// One key press or release from a Windows console, reduced to what the editor needs. The
// Windows terminal code fills this in from the console's own key records, so everything here
// is plain C++ and the translation can be tested on any platform.
struct ConsoleKey {
    bool down = true;           // false for the release of a key
    unsigned virtualKey = 0;    // Windows virtual-key code, e.g. 0x26 for the up arrow
    char16_t unit = 0;          // UTF-16 code unit the key produced, 0 when it produced none
    bool shift = false;
    bool ctrl = false;
    bool alt = false;           // either Alt key; AltGr is reported as ctrl and alt together
    unsigned repeat = 1;        // how many presses this record stands for (0 counts as 1)
};

// Turns console key records into the bytes a terminal would have sent for the same keys:
// UTF-8 for characters and the ANSI escape sequences listed in key_bindings.h for the rest.
// The rest of the program then decodes keys the same way on every platform. Keys the editor
// does not use produce no bytes.
class ConsoleKeyTranslator {
public:
    // What one key record turned into: the bytes (none for a key the editor ignores) and the key
    // that was held down when it was pressed.
    struct Translated {
        std::string bytes;
        HeldKey held = HeldKey::None;
    };

    Translated feed(const ConsoleKey& key);
    // Forgets which keys are held, for when the window loses the focus and never reports their release.
    void reset();

private:
    std::string bytesFor(const ConsoleKey& key);
    // Appends the character for `unit`. A high surrogate is held back until its low half arrives.
    void appendUnit(char16_t unit, std::string& out);
    // Writes the replacement character if a high surrogate is still waiting for its other half.
    void flushHighSurrogate(std::string& out);

    bool f3Down_ = false;  // F3 (with or without Shift) has been pressed and not yet let go
    bool f4Down_ = false;
    char16_t highSurrogate_ = 0;  // first half of a character outside the Basic Multilingual Plane
};

}  // namespace bnote
