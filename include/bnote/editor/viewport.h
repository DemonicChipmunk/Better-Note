#ifndef BNOTE_EDITOR_VIEWPORT_H
#define BNOTE_EDITOR_VIEWPORT_H

#include <cstddef>

#include "bnote/editor/text_buffer.h"

namespace bnote {

// The window onto the document: which line is at the top, and how many lines are visible.
class Viewport {
public:
    explicit Viewport(std::size_t height = 1);

    // Heights below one line are treated as one line.
    void setHeight(std::size_t height);

    // Adjusts the top line so the cursor's row is visible.
    void scrollToCursor(const TextBuffer& buffer);

    std::size_t top() const { return top_; }
    std::size_t height() const { return height_; }

private:
    std::size_t top_ = 0;
    std::size_t height_ = 1;
};

} // namespace bnote

#endif // BNOTE_EDITOR_VIEWPORT_H
