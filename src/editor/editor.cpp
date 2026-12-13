#include "bnote/editor/editor.h"

#include "bnote/text/utf8.h"

namespace bnote {

void Editor::handle(const KeyEvent& event) {
    switch (event.type) {
    case KeyType::Char:       buffer_.insert(event.ch); break;
    case KeyType::Enter:      buffer_.newline(); break;
    case KeyType::Backspace:  buffer_.backspace(); break;
    case KeyType::Up:         moveVertically(true); break;
    case KeyType::Down:       moveVertically(false); break;
    case KeyType::Left:       buffer_.moveLeft(); break;
    case KeyType::Right:      buffer_.moveRight(); break;
    case KeyType::Quit:       running_ = false; break;
    case KeyType::ToggleWrap: wrap_ = !wrap_; break;
    // Save, History, SaveExternal and Escape are wired up in Task 7/8.
    case KeyType::Save:
    case KeyType::History:
    case KeyType::SaveExternal:
    case KeyType::Escape:
    case KeyType::Unknown:    break;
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
