#include "bnote/render/renderer.h"

#include "bnote/text/utf8.h"

namespace bnote {

std::string renderFrame(const TextBuffer& buffer, const Viewport& viewport) {
    // Hide the cursor while drawing, redraw from the top-left, then show it at the editing position.
    std::string frame = "\x1b[?25l\x1b[H";

    const auto& lines = buffer.lines();
    for (std::size_t screenRow = 0; screenRow < viewport.height(); ++screenRow) {
        if (screenRow > 0) {
            frame += "\r\n"; // never after the last row, so the screen does not scroll
        }
        const std::size_t bufferRow = viewport.top() + screenRow;
        if (bufferRow < lines.size()) {
            frame += lines[bufferRow];
        }
        frame += "\x1b[K"; // clear any leftover characters from a previous frame
    }
    frame += "\x1b[J";

    const std::size_t cursorScreenRow = buffer.row() - viewport.top() + 1;
    // The cursor column is measured in terminal cells, so wide characters move it by two.
    const std::string& cursorLine = lines[buffer.row()];
    const std::size_t cursorColumn = displayWidth(cursorLine, buffer.col()) + 1;
    frame += "\x1b[" + std::to_string(cursorScreenRow) + ";" +
             std::to_string(cursorColumn) + "H";
    frame += "\x1b[?25h";
    return frame;
}

} // namespace bnote
