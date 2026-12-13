#include "bnote/editor/viewport.h"

namespace bnote {

Viewport::Viewport(std::size_t height, std::size_t width) {
    setSize(height, width);
}

void Viewport::setSize(std::size_t height, std::size_t width) {
    height_ = height == 0 ? 1 : height;
    width_ = width == 0 ? 1 : width;
}

void Viewport::scrollTo(std::size_t row, std::size_t column) {
    if (row < top_) {
        top_ = row;
    } else if (row >= top_ + height_) {
        top_ = row - height_ + 1;
    }

    if (column < left_) {
        left_ = column;
    } else if (column >= left_ + width_) {
        left_ = column - width_ + 1;
    }
}

} // namespace bnote
