#ifndef BNOTE_EDITOR_LAYOUT_H
#define BNOTE_EDITOR_LAYOUT_H

#include <cstddef>
#include <string>
#include <vector>

#include "bnote/editor/text_buffer.h"

namespace bnote {

// One screen row of text. A wrapped line produces several of these.
struct VisualRow {
    std::string text;
    std::size_t bufferRow; // the buffer line this row came from
    std::size_t startCol;  // character index in that line where this row starts
};

// Where the cursor is on screen.
struct CursorPosition {
    std::size_t visualRow;
    std::size_t column; // terminal cells from the left edge of the visual row
};

// Where a visual row/column maps to in the buffer.
struct BufferPosition {
    std::size_t row;
    std::size_t col;

    bool operator==(const BufferPosition& other) const {
        return row == other.row && col == other.col;
    }
    // Document order: by row, then by column.
    bool operator<(const BufferPosition& other) const {
        return row != other.row ? row < other.row : col < other.col;
    }
    bool operator<=(const BufferPosition& other) const { return !(other < *this); }
};

// A stretch of the buffer from `start` up to, not including, `end`.
struct BufferRange {
    BufferPosition start;
    BufferPosition end;

    bool operator==(const BufferRange& other) const {
        return start == other.start && end == other.end;
    }
    bool empty() const { return !(start < end); }
};

// How the buffer appears on screen.
// With wrapping, lines are broken so that no row is wider than `width` cells.
// Without wrapping, each buffer line is a single row, which may be wider than the screen.
class Layout {
public:
    Layout(const TextBuffer& buffer, std::size_t width, bool wrap);

    const std::vector<VisualRow>& rows() const { return rows_; }
    const CursorPosition& cursor() const { return cursor_; }

    // The buffer position nearest to `column` on the given visual row.
    BufferPosition positionAt(std::size_t visualRow, std::size_t column) const;

private:
    std::vector<VisualRow> rows_;
    CursorPosition cursor_{0, 0};
    std::size_t width_;
    bool wrap_;
};

} // namespace bnote

#endif // BNOTE_EDITOR_LAYOUT_H
