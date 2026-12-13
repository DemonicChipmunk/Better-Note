#ifndef BNOTE_EDITOR_VIEWPORT_H
#define BNOTE_EDITOR_VIEWPORT_H

#include <cstddef>

namespace bnote {

// The window onto the screen rows: which row is at the top, which cell is at the left,
// and how many rows and columns fit.
class Viewport {
public:
    Viewport(std::size_t height = 1, std::size_t width = 1);

    // Sizes below one row or column are treated as one.
    void setSize(std::size_t height, std::size_t width);

    // Scrolls so that the given visual row and terminal column are on screen.
    void scrollTo(std::size_t row, std::size_t column);

    std::size_t top() const { return top_; }
    std::size_t left() const { return left_; }
    std::size_t height() const { return height_; }
    std::size_t width() const { return width_; }

private:
    std::size_t top_ = 0;
    std::size_t left_ = 0;
    std::size_t height_ = 1;
    std::size_t width_ = 1;
};

} // namespace bnote

#endif // BNOTE_EDITOR_VIEWPORT_H
