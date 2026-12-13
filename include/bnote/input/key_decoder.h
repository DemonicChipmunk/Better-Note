#ifndef BNOTE_INPUT_KEY_DECODER_H
#define BNOTE_INPUT_KEY_DECODER_H

#include <vector>

#include "bnote/input/key_event.h"

namespace bnote {

// Turns a stream of raw terminal bytes into logical key events.
// Escape sequences may arrive split across calls to feed().
class KeyDecoder {
public:
    std::vector<KeyEvent> feed(char c);

private:
    enum class State { Normal, Escape, Csi };

    State state_ = State::Normal;
};

} // namespace bnote

#endif // BNOTE_INPUT_KEY_DECODER_H
