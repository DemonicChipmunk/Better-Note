#include "bnote/editor/editor.h"

#include "bnote/text/utf8.h"

namespace bnote {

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
        selecting_ = false;
        moveCursor(event);
        break;
    case KeyType::ShiftUp:
    case KeyType::ShiftDown:
    case KeyType::ShiftLeft:
    case KeyType::ShiftRight:
        if (!selecting_) {
            selecting_ = true;
            anchorRow_ = buffer_.row();
            anchorCol_ = buffer_.col();
        }
        moveCursor(event);
        break;
    case KeyType::Escape:     selecting_ = false; break;
    case KeyType::Quit:       running_ = false; break;
    case KeyType::ToggleWrap: wrap_ = !wrap_; break;
    // Save, History, SaveExternal, Copy and Unknown are handled by the session.
    case KeyType::Save:
    case KeyType::History:
    case KeyType::SaveExternal:
    case KeyType::Copy:
    case KeyType::Unknown:    break;
    }
    updateView();
}

bool Editor::hasSelection() const {
    return selecting_ && (anchorRow_ != buffer_.row() || anchorCol_ != buffer_.col());
}

std::string Editor::selectedText() const {
    if (!hasSelection()) return std::string();
    const bool anchorFirst = anchorRow_ < buffer_.row() ||
                             (anchorRow_ == buffer_.row() && anchorCol_ <= buffer_.col());
    if (anchorFirst) {
        return buffer_.textBetween(anchorRow_, anchorCol_, buffer_.row(), buffer_.col());
    }
    return buffer_.textBetween(buffer_.row(), buffer_.col(), anchorRow_, anchorCol_);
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
    case KeyType::ShiftUp:    moveVertically(true); break;
    case KeyType::Down:
    case KeyType::ShiftDown:  moveVertically(false); break;
    case KeyType::Left:
    case KeyType::ShiftLeft:  buffer_.moveLeft(); break;
    case KeyType::Right:
    case KeyType::ShiftRight: buffer_.moveRight(); break;
    default: break;
    }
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
