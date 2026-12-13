#include "bnote/editor/viewport.h"

namespace bnote {

Viewport::Viewport(std::size_t height) {
    setHeight(height);
}

void Viewport::setHeight(std::size_t height) {
    height_ = height == 0 ? 1 : height;
}

void Viewport::scrollToCursor(const TextBuffer& buffer) {
    const std::size_t row = buffer.row();
    if (row < top_) {
        top_ = row;
    } else if (row >= top_ + height_) {
        top_ = row - height_ + 1;
    }
}

} // namespace bnote
