#pragma once

#include <string>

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
    std::string feed(const ConsoleKey& key);

private:
    // Appends the character for `unit`. A high surrogate is held back until its low half arrives.
    void appendUnit(char16_t unit, std::string& out);
    // Writes the replacement character if a high surrogate is still waiting for its other half.
    void flushHighSurrogate(std::string& out);

    char16_t highSurrogate_ = 0;  // first half of a character outside the Basic Multilingual Plane
};

}  // namespace bnote
