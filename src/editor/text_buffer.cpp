#include "bnote/editor/text_buffer.h"

#include <algorithm>

namespace bnote {

TextBuffer::TextBuffer() : lines_{""} {}

void TextBuffer::insert(char c) {
    lines_[row_].insert(col_, 1, c);
    ++col_;
}

void TextBuffer::newline() {
    std::string tail = lines_[row_].substr(col_);
    lines_[row_].erase(col_);
    lines_.insert(lines_.begin() + static_cast<std::ptrdiff_t>(row_) + 1, tail);
    ++row_;
    col_ = 0;
}

void TextBuffer::backspace() {
    if (col_ > 0) {
        lines_[row_].erase(col_ - 1, 1);
        --col_;
    } else if (row_ > 0) {
        col_ = lines_[row_ - 1].size();
        lines_[row_ - 1] += lines_[row_];
        lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(row_));
        --row_;
    }
}

void TextBuffer::moveLeft() {
    if (col_ > 0) {
        --col_;
    } else if (row_ > 0) {
        --row_;
        col_ = lines_[row_].size();
    }
}

void TextBuffer::moveRight() {
    if (col_ < lines_[row_].size()) {
        ++col_;
    } else if (row_ + 1 < lines_.size()) {
        ++row_;
        col_ = 0;
    }
}

void TextBuffer::moveUp() {
    if (row_ > 0) {
        --row_;
        col_ = std::min(col_, lines_[row_].size());
    }
}

void TextBuffer::moveDown() {
    if (row_ + 1 < lines_.size()) {
        ++row_;
        col_ = std::min(col_, lines_[row_].size());
    }
}

} // namespace bnote
