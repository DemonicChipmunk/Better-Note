#include "bnote/editor/text_buffer.h"

#include <algorithm>

#include "bnote/text/utf8.h"

namespace bnote {

TextBuffer::TextBuffer() : lines_{""} {}

void TextBuffer::insert(char32_t codePoint) {
    std::string& line = lines_[row_];
    line.insert(byteOffset(line, col_), encodeUtf8(codePoint));
    ++col_;
}

void TextBuffer::newline() {
    std::string& line = lines_[row_];
    const std::size_t split = byteOffset(line, col_);
    std::string tail = line.substr(split);
    line.erase(split);
    lines_.insert(lines_.begin() + static_cast<std::ptrdiff_t>(row_) + 1, tail);
    ++row_;
    col_ = 0;
}

void TextBuffer::backspace() {
    if (col_ > 0) {
        std::string& line = lines_[row_];
        const std::size_t start = byteOffset(line, col_ - 1);
        const std::size_t end = byteOffset(line, col_);
        line.erase(start, end - start);
        --col_;
    } else if (row_ > 0) {
        col_ = codePointCount(lines_[row_ - 1]);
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
        col_ = codePointCount(lines_[row_]);
    }
}

void TextBuffer::moveRight() {
    if (col_ < codePointCount(lines_[row_])) {
        ++col_;
    } else if (row_ + 1 < lines_.size()) {
        ++row_;
        col_ = 0;
    }
}

void TextBuffer::moveUp() {
    if (row_ > 0) {
        --row_;
        col_ = std::min(col_, codePointCount(lines_[row_]));
    }
}

void TextBuffer::moveDown() {
    if (row_ + 1 < lines_.size()) {
        ++row_;
        col_ = std::min(col_, codePointCount(lines_[row_]));
    }
}

void TextBuffer::moveTo(std::size_t row, std::size_t col) {
    row_ = std::min(row, lines_.size() - 1);
    col_ = std::min(col, codePointCount(lines_[row_]));
}

} // namespace bnote
