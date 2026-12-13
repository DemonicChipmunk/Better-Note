#ifndef BNOTE_EDITOR_EDITOR_H
#define BNOTE_EDITOR_EDITOR_H

#include "bnote/editor/text_buffer.h"
#include "bnote/input/key_event.h"

namespace bnote {

// Applies key presses to the document. Knows nothing about the terminal.
class Editor {
public:
    void handle(const KeyEvent& event);

    bool running() const { return running_; }
    const TextBuffer& buffer() const { return buffer_; }

private:
    TextBuffer buffer_;
    bool running_ = true;
};

} // namespace bnote

#endif // BNOTE_EDITOR_EDITOR_H
