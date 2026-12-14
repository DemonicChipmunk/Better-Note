#include "bnote/editor/editor.h"

#include "bnote/text/utf8.h"

namespace bnote {

namespace {

// Tab stops every four columns; Tab indents by spaces, not a tab character.
constexpr std::size_t kTabWidth = 4;

} // namespace

void Editor::handle(const KeyEvent& event) {
    switch (event.type) {
    case KeyType::Char:
        deleteSelection();
        buffer_.insert(event.ch);
        break;
    case KeyType::Enter:
        deleteSelection();
        buffer_.newline();
        break;
    case KeyType::Backspace:
        // With a selection, Backspace removes the selection and nothing else.
        if (hasSelection()) {
            deleteSelection();
        } else {
            buffer_.backspace();
        }
        break;
    case KeyType::Up:
    case KeyType::Down:
    case KeyType::Left:
    case KeyType::Right:
    case KeyType::Home:
    case KeyType::End:
    case KeyType::WordLeft:
    case KeyType::WordRight:
        selecting_ = false;
        moveCursor(event);
        break;
    case KeyType::ShiftUp:
    case KeyType::ShiftDown:
    case KeyType::ShiftLeft:
    case KeyType::ShiftRight:
    case KeyType::ShiftHome:
    case KeyType::ShiftEnd:
    case KeyType::ShiftWordLeft:
    case KeyType::ShiftWordRight:
        if (!selecting_) {
            selecting_ = true;
            anchorRow_ = buffer_.row();
            anchorCol_ = buffer_.col();
        }
        moveCursor(event);
        break;
    case KeyType::Tab:        indent(); break;
    case KeyType::BackTab:    outdent(); break;
    case KeyType::Escape:     selecting_ = false; break;
    case KeyType::Quit:       running_ = false; break;
    case KeyType::ToggleWrap: wrap_ = !wrap_; break;
    // Save, History, SaveExternal, Copy and Unknown are handled by the session.
    case KeyType::Save:
    case KeyType::History:
    case KeyType::SaveExternal:
    case KeyType::Find:
    case KeyType::Copy:
    case KeyType::Unknown:    break;
    }
    updateView();
}

bool Editor::hasSelection() const {
    return selecting_ && (anchorRow_ != buffer_.row() || anchorCol_ != buffer_.col());
}

std::optional<BufferRange> Editor::selectionRange() const {
    if (!hasSelection()) return std::nullopt;
    const BufferPosition anchor{anchorRow_, anchorCol_};
    const BufferPosition cursor{buffer_.row(), buffer_.col()};
    const bool anchorFirst = anchor.row < cursor.row || (anchor.row == cursor.row && anchor.col <= cursor.col);
    return anchorFirst ? BufferRange{anchor, cursor} : BufferRange{cursor, anchor};
}

std::string Editor::selectedText() const {
    const std::optional<BufferRange> range = selectionRange();
    if (!range) return std::string();
    return buffer_.textBetween(range->start.row, range->start.col, range->end.row, range->end.col);
}

Editor::FindResult Editor::selectMatch(const std::string& query, bool skipCurrent) {
    if (query.empty()) return FindResult::NotFound;
    const auto& lines = buffer_.lines();
    const std::size_t count = lines.size();
    std::size_t row = buffer_.row();
    std::size_t col = buffer_.col();
    if (!skipCurrent && hasSelection() &&
        (anchorRow_ < row || (anchorRow_ == row && anchorCol_ < col))) {
        row = anchorRow_;  // keep the current match if the query still matches it
        col = anchorCol_;
    }

    // One pass over every line, plus the first line again for matches before the cursor.
    for (std::size_t step = 0; step <= count; ++step) {
        const std::size_t lineRow = (row + step) % count;
        const std::string& line = lines[lineRow];
        const std::size_t from = step == 0 ? byteOffset(line, col) : 0;
        const std::size_t at = line.find(query, from);
        if (at == std::string::npos) continue;

        const std::size_t startCol = codePointCount(std::string_view(line).substr(0, at));
        const std::size_t endCol = startCol + codePointCount(query);
        buffer_.moveTo(lineRow, endCol);
        selecting_ = true;
        anchorRow_ = lineRow;
        anchorCol_ = startCol;
        updateView();
        return row + step >= count ? FindResult::Wrapped : FindResult::Found;
    }
    return FindResult::NotFound;
}

void Editor::deleteSelection() {
    if (!hasSelection()) {
        selecting_ = false;
        return;
    }
    const bool anchorFirst = anchorRow_ < buffer_.row() ||
                             (anchorRow_ == buffer_.row() && anchorCol_ <= buffer_.col());
    if (anchorFirst) {
        buffer_.eraseBetween(anchorRow_, anchorCol_, buffer_.row(), buffer_.col());
    } else {
        buffer_.eraseBetween(buffer_.row(), buffer_.col(), anchorRow_, anchorCol_);
    }
    selecting_ = false;
}

void Editor::moveCursor(const KeyEvent& event) {
    switch (event.type) {
    case KeyType::Up:
    case KeyType::ShiftUp:        moveVertically(true); break;
    case KeyType::Down:
    case KeyType::ShiftDown:      moveVertically(false); break;
    case KeyType::Left:
    case KeyType::ShiftLeft:      buffer_.moveLeft(); break;
    case KeyType::Right:
    case KeyType::ShiftRight:     buffer_.moveRight(); break;
    case KeyType::Home:
    case KeyType::ShiftHome:      buffer_.moveToLineStart(); break;
    case KeyType::End:
    case KeyType::ShiftEnd:       buffer_.moveToLineEnd(); break;
    case KeyType::WordLeft:
    case KeyType::ShiftWordLeft:  buffer_.moveWordLeft(); break;
    case KeyType::WordRight:
    case KeyType::ShiftWordRight: buffer_.moveWordRight(); break;
    default: break;
    }
}

void Editor::indent() {
    const std::optional<BufferRange> range = selectionRange();
    if (range && range->start.row != range->end.row) {
        shiftLines(range->start.row, lastRowOf(*range), true);
        return;
    }
    // A single line is replaced by the spaces, as in a text field.
    deleteSelection();
    const std::size_t spaces = kTabWidth - buffer_.col() % kTabWidth;
    for (std::size_t i = 0; i < spaces; ++i) {
        buffer_.insert(U' ');
    }
}

void Editor::outdent() {
    const std::optional<BufferRange> range = selectionRange();
    const std::size_t first = range ? range->start.row : buffer_.row();
    const std::size_t last = range ? lastRowOf(*range) : buffer_.row();
    shiftLines(first, last, false);
}

// The last row a selection touches. A selection that ends at the start of a line does not
// include that line.
std::size_t Editor::lastRowOf(const BufferRange& range) {
    return range.end.col == 0 && range.end.row > range.start.row ? range.end.row - 1 : range.end.row;
}

void Editor::shiftLines(std::size_t first, std::size_t last, bool indentLines) {
    for (std::size_t row = first; row <= last; ++row) {
        if (indentLines) {
            buffer_.indentLine(row, kTabWidth);
            if (selecting_ && anchorRow_ == row) anchorCol_ += kTabWidth;
        } else {
            const std::size_t removed = buffer_.outdentLine(row, kTabWidth);
            if (selecting_ && anchorRow_ == row) {
                anchorCol_ = anchorCol_ > removed ? anchorCol_ - removed : 0;
            }
        }
    }
    updateView();
}

void Editor::setViewSize(std::size_t rows, std::size_t cols) {
    viewport_.setSize(rows, cols);
    updateView();
}

void Editor::setText(const std::string& text) {
    buffer_ = TextBuffer();
    for (char32_t cp : toCodePoints(text)) {
        if (cp == U'\n') {
            buffer_.newline();
        } else {
            buffer_.insert(cp);
        }
    }
    updateView();
}

std::string Editor::text() const {
    std::string out;
    const std::vector<std::string>& lines = buffer_.lines();
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) out += '\n';
        out += lines[i];
    }
    return out;
}

Layout Editor::layout() const {
    return Layout(buffer_, viewport_.width(), wrap_);
}

void Editor::moveVertically(bool up) {
    if (!wrap_) {
        // Without wrapping, a row is a line of the buffer.
        if (up) {
            buffer_.moveUp();
        } else {
            buffer_.moveDown();
        }
        return;
    }

    // With wrapping, move one screen row at a time, keeping the cell column where possible.
    const Layout current = layout();
    const CursorPosition cursor = current.cursor();
    const std::size_t lastRow = current.rows().size() - 1;
    if ((up && cursor.visualRow == 0) || (!up && cursor.visualRow >= lastRow)) {
        return;
    }
    const std::size_t target = up ? cursor.visualRow - 1 : cursor.visualRow + 1;
    const BufferPosition position = current.positionAt(target, cursor.column);
    buffer_.moveTo(position.row, position.col);
}

void Editor::updateView() {
    const CursorPosition cursor = layout().cursor();
    // Wrapped rows always fit the width, so only unwrapped text scrolls sideways.
    viewport_.scrollTo(cursor.visualRow, wrap_ ? 0 : cursor.column);
}

} // namespace bnote
