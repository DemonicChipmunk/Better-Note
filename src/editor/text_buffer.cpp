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

void TextBuffer::moveToLineStart() {
    col_ = 0;
}

void TextBuffer::moveToLineEnd() {
    col_ = codePointCount(lines_[row_]);
}

namespace {

// Letters, digits and underscore; any other non-ASCII character counts as a letter,
// except the no-break and ideographic spaces.
bool isWordChar(char32_t c) {
    if (c < 0x80) {
        return c == U'_' || (c >= U'0' && c <= U'9') || (c >= U'A' && c <= U'Z') || (c >= U'a' && c <= U'z');
    }
    return c != 0xA0 && c != 0x3000;
}

} // namespace

void TextBuffer::moveWordLeft() {
    if (col_ == 0) {
        if (row_ > 0) {
            --row_;
            col_ = codePointCount(lines_[row_]);
        }
        return;
    }
    const std::vector<char32_t> line = toCodePoints(lines_[row_]);
    std::size_t c = col_;
    while (c > 0 && !isWordChar(line[c - 1])) --c;
    while (c > 0 && isWordChar(line[c - 1])) --c;
    col_ = c;
}

void TextBuffer::moveWordRight() {
    const std::vector<char32_t> line = toCodePoints(lines_[row_]);
    if (col_ >= line.size()) {
        if (row_ + 1 < lines_.size()) {
            ++row_;
            col_ = 0;
        }
        return;
    }
    std::size_t c = col_;
    while (c < line.size() && isWordChar(line[c])) ++c;
    while (c < line.size() && !isWordChar(line[c])) ++c;
    col_ = c;
}

void TextBuffer::moveTo(std::size_t row, std::size_t col) {
    row_ = std::min(row, lines_.size() - 1);
    col_ = std::min(col, codePointCount(lines_[row_]));
}

void TextBuffer::indentLine(std::size_t row, std::size_t count) {
    lines_[row].insert(0, count, ' ');
    if (row == row_) col_ += count;
}

std::size_t TextBuffer::outdentLine(std::size_t row, std::size_t count) {
    std::string& line = lines_[row];
    std::size_t removed = 0;
    while (removed < count && removed < line.size() && (line[removed] == ' ' || line[removed] == '\t')) {
        ++removed;
    }
    line.erase(0, removed);
    if (row == row_) col_ = col_ > removed ? col_ - removed : 0;
    return removed;
}

std::string TextBuffer::textBetween(std::size_t row1, std::size_t col1,
                                    std::size_t row2, std::size_t col2) const {
    if (row1 == row2) {
        const std::string& line = lines_[row1];
        const std::size_t start = byteOffset(line, col1);
        return line.substr(start, byteOffset(line, col2) - start);
    }
    std::string out = lines_[row1].substr(byteOffset(lines_[row1], col1));
    for (std::size_t r = row1 + 1; r < row2; ++r) {
        out += '\n';
        out += lines_[r];
    }
    out += '\n';
    out += lines_[row2].substr(0, byteOffset(lines_[row2], col2));
    return out;
}

void TextBuffer::eraseBetween(std::size_t row1, std::size_t col1,
                              std::size_t row2, std::size_t col2) {
    const std::string& first = lines_[row1];
    const std::string& last = lines_[row2];
    std::string joined = first.substr(0, byteOffset(first, col1));
    joined += last.substr(byteOffset(last, col2));
    lines_[row1] = joined;
    lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(row1) + 1,
                 lines_.begin() + static_cast<std::ptrdiff_t>(row2) + 1);
    row_ = row1;
    col_ = col1;
}

} // namespace bnote
