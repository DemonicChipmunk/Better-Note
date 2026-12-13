#ifndef BNOTE_INPUT_KEY_DECODER_H
#define BNOTE_INPUT_KEY_DECODER_H

#include <string>
#include <vector>

#include "bnote/input/key_event.h"

namespace bnote {

// Turns a stream of raw terminal bytes into logical key events.
// Escape sequences and UTF-8 characters may arrive split across calls to feed().
class KeyDecoder {
public:
    std::vector<KeyEvent> feed(char c);

    // Call when no more input is immediately available: a pending lone ESC becomes an Escape event.
    std::vector<KeyEvent> flush();

private:
    enum class State { Normal, Escape, Csi, Utf8 };

    std::vector<KeyEvent> startUtf8(unsigned char lead);

    State state_ = State::Normal;
    bool csiOverflow_ = false; // parameter bytes exceeded the cap
    std::string csiParams_;    // parameter bytes of the CSI sequence being read
    char32_t utf8Value_ = 0;   // code point being assembled
    int utf8Remaining_ = 0;    // continuation bytes still expected
    char32_t utf8Minimum_ = 0; // smallest value this encoding length may hold (rejects overlong forms)
};

} // namespace bnote

#endif // BNOTE_INPUT_KEY_DECODER_H
