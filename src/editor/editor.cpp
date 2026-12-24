#include "bnote/editor/editor.h"

#include <utility>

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
        insertCodePoint(event.ch);
        break;
    case KeyType::Enter:
        deleteSelection();
        insertNewline();
        break;
    case KeyType::Backspace:
        // With a selection, Backspace removes the selection and nothing else.
        if (hasSelection()) {
            deleteSelection();
        } else {
            deleteBackward();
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
    // Save, History, SaveExternal, Find, Copy, Highlight, the jump keys and Unknown are handled
    // by the session.
    case KeyType::Save:
    case KeyType::History:
    case KeyType::SaveExternal:
    case KeyType::Find:
    case KeyType::Copy:
    case KeyType::Highlight:
    case KeyType::JumpNext:
    case KeyType::JumpPrevious:
    case KeyType::Unknown:    break;
    }
    updateView();
}

bool Editor::highlightSelection() {
    return changeSelectionHighlights([this](const BufferRange& r) { highlights_.add(r, kDefaultHighlightColor); });
}

bool Editor::recolorSelection(HighlightColor color) {
    return changeSelectionHighlights([this, color](const BufferRange& r) { highlights_.recolor(r, color); });
}

bool Editor::removeHighlightsInSelection() {
    return changeSelectionHighlights([this](const BufferRange& r) { highlights_.remove(r); });
}

BufferPosition Editor::jumpOrigin() const {
    const std::optional<BufferRange> selection = selectionRange();
    return selection ? selection->start : BufferPosition{buffer_.row(), buffer_.col()};
}

std::optional<JumpTarget> Editor::jumpToHighlight(bool forward, const ColorFilter& filter,
                                                  std::optional<BufferPosition> from) {
    const BufferPosition origin = from ? *from : jumpOrigin();
    const std::optional<JumpTarget> target =
        forward ? highlights_.next(origin, filter) : highlights_.previous(origin, filter);
    if (target) selectRange(target->highlight.range);
    return target;
}

void Editor::selectRange(const BufferRange& range) {
    buffer_.moveTo(range.end.row, range.end.col);
    selecting_ = true;
    anchorRow_ = range.start.row;
    anchorCol_ = range.start.col;
    updateView();
}

void Editor::setHighlights(std::vector<Highlight> highlights) {
    highlights_.set(std::move(highlights), buffer_.lines());
}

bool Editor::hasSelection() const {
    return selecting_ && (anchorRow_ != buffer_.row() || anchorCol_ != buffer_.col());
}

std::optional<BufferRange> Editor::selectionRange() const {
    if (!hasSelection()) return std::nullopt;
    const BufferPosition anchor{anchorRow_, anchorCol_};
    const BufferPosition cursor{buffer_.row(), buffer_.col()};
    return anchor <= cursor ? BufferRange{anchor, cursor} : BufferRange{cursor, anchor};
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
        selectRange({{lineRow, startCol}, {lineRow, endCol}});
        return row + step >= count ? FindResult::Wrapped : FindResult::Found;
    }
    return FindResult::NotFound;
}

// Each of these changes the text through the buffer and reports the change to the highlights,
// so they keep following their text. Any new way of editing the text needs to do the same.

void Editor::insertCodePoint(char32_t codePoint) {
    const BufferPosition at{buffer_.row(), buffer_.col()};
    buffer_.insert(codePoint);
    highlights_.onInsert(at, {at.row, at.col + 1});
}

void Editor::insertNewline() {
    const BufferPosition at{buffer_.row(), buffer_.col()};
    buffer_.newline();
    highlights_.onInsert(at, {at.row + 1, 0});
}

void Editor::deleteBackward() {
    const std::size_t row = buffer_.row();
    const std::size_t col = buffer_.col();
    if (col == 0 && row == 0) return;  // nothing before the cursor
    // The character before the cursor, or at the start of a line, the line break before it.
    const BufferRange erased =
        col > 0 ? BufferRange{{row, col - 1}, {row, col}}
                : BufferRange{{row - 1, codePointCount(buffer_.lines()[row - 1])}, {row, 0}};
    buffer_.backspace();
    highlights_.onErase(erased);
}

void Editor::deleteSelection() {
    const std::optional<BufferRange> range = selectionRange();
    selecting_ = false;
    if (!range) return;
    buffer_.eraseBetween(range->start.row, range->start.col, range->end.row, range->end.col);
    highlights_.onErase(*range);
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
        insertCodePoint(U' ');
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
            highlights_.onInsert({row, 0}, {row, kTabWidth});
            if (selecting_ && anchorRow_ == row) anchorCol_ += kTabWidth;
        } else {
            const std::size_t removed = buffer_.outdentLine(row, kTabWidth);
            highlights_.onErase({{row, 0}, {row, removed}});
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
    highlights_.clear();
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
