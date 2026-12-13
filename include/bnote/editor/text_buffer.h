#ifndef BNOTE_EDITOR_TEXT_BUFFER_H
#define BNOTE_EDITOR_TEXT_BUFFER_H

#include <cstddef>
#include <string>
#include <vector>

namespace bnote {

// The document being edited: a list of UTF-8 lines plus a cursor.
// The cursor is always inside the document. Columns count characters (code points), not bytes.
class TextBuffer {
public:
    TextBuffer();

    void insert(char32_t codePoint);
    void newline();
    void backspace();

    void moveLeft();
    void moveRight();
    void moveUp();
    void moveDown();

    // Places the cursor, clamped to the document.
    void moveTo(std::size_t row, std::size_t col);

    const std::vector<std::string>& lines() const { return lines_; }
    std::size_t row() const { return row_; }
    std::size_t col() const { return col_; }

private:
    std::vector<std::string> lines_;
    std::size_t row_ = 0;
    std::size_t col_ = 0;
};

} // namespace bnote

#endif // BNOTE_EDITOR_TEXT_BUFFER_H
