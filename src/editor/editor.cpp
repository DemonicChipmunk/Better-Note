#include "bnote/editor/editor.h"

namespace bnote {

void Editor::handle(const KeyEvent& event) {
    switch (event.type) {
    case KeyType::Char:      buffer_.insert(event.ch); break;
    case KeyType::Enter:     buffer_.newline(); break;
    case KeyType::Backspace: buffer_.backspace(); break;
    case KeyType::Up:        buffer_.moveUp(); break;
    case KeyType::Down:      buffer_.moveDown(); break;
    case KeyType::Left:      buffer_.moveLeft(); break;
    case KeyType::Right:     buffer_.moveRight(); break;
    case KeyType::Quit:      running_ = false; break;
    case KeyType::Unknown:   break;
    }
    viewport_.scrollToCursor(buffer_);
}

void Editor::setViewHeight(std::size_t rows) {
    viewport_.setHeight(rows);
    viewport_.scrollToCursor(buffer_);
}

} // namespace bnote
