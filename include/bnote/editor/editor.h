#ifndef BNOTE_EDITOR_EDITOR_H
#define BNOTE_EDITOR_EDITOR_H

#include <cstddef>

#include "bnote/editor/text_buffer.h"
#include "bnote/editor/viewport.h"
#include "bnote/input/key_event.h"

namespace bnote {

// Applies key presses to the document. Knows nothing about the terminal.
class Editor {
public:
    void handle(const KeyEvent& event);

    // Sets how many text lines fit on screen, and keeps the cursor visible.
    void setViewHeight(std::size_t rows);

    bool running() const { return running_; }
    const TextBuffer& buffer() const { return buffer_; }
    const Viewport& viewport() const { return viewport_; }

private:
    TextBuffer buffer_;
    Viewport viewport_;
    bool running_ = true;
};

} // namespace bnote

#endif // BNOTE_EDITOR_EDITOR_H
