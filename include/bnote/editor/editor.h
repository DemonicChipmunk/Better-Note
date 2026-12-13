#ifndef BNOTE_EDITOR_EDITOR_H
#define BNOTE_EDITOR_EDITOR_H

#include <cstddef>

#include "bnote/editor/layout.h"
#include "bnote/editor/text_buffer.h"
#include "bnote/editor/viewport.h"
#include "bnote/input/key_event.h"

namespace bnote {

// Applies key presses to the document. Knows nothing about the terminal.
class Editor {
public:
    void handle(const KeyEvent& event);

    // Sets the size of the text area in rows and columns, and keeps the cursor visible.
    void setViewSize(std::size_t rows, std::size_t cols);

    // How the document currently appears on screen.
    Layout layout() const;

    bool running() const { return running_; }
    bool wrapping() const { return wrap_; }
    const TextBuffer& buffer() const { return buffer_; }
    const Viewport& viewport() const { return viewport_; }

private:
    void moveVertically(bool up);
    void updateView();

    TextBuffer buffer_;
    Viewport viewport_{1, 80};
    bool wrap_ = true;
    bool running_ = true;
};

} // namespace bnote

#endif // BNOTE_EDITOR_EDITOR_H
