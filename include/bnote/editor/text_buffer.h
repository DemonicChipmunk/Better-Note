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

    // Moves to the start or end of the current line.
    void moveToLineStart();
    void moveToLineEnd();
    // Moves to the start of the previous word, or the start of the next word. Letters,
    // digits and underscores make up a word; a line break counts as a space.
    void moveWordLeft();
    void moveWordRight();

    // Places the cursor, clamped to the document.
    void moveTo(std::size_t row, std::size_t col);

    // Adds `count` spaces at the start of line `row`. The cursor moves with its text.
    void indentLine(std::size_t row, std::size_t count);
    // Removes up to `count` spaces or tabs from the start of line `row`, and returns how
    // many were removed. The cursor moves with its text.
    std::size_t outdentLine(std::size_t row, std::size_t count);

    // The text from (row1, col1) up to (row2, col2), with lines joined by '\n'.
    // The start must not come after the end.
    std::string textBetween(std::size_t row1, std::size_t col1,
                            std::size_t row2, std::size_t col2) const;
    // Removes the text from (row1, col1) up to (row2, col2) and leaves the cursor at the start.
    void eraseBetween(std::size_t row1, std::size_t col1, std::size_t row2, std::size_t col2);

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
