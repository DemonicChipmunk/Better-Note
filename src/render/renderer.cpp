#include "bnote/render/renderer.h"

#include "bnote/text/utf8.h"

namespace bnote {

std::string renderFrame(const Layout& layout, const Viewport& viewport) {
    // Hide the cursor while drawing, redraw from the top-left, then show it at the editing position.
    std::string frame = "\x1b[?25l\x1b[H";

    const auto& rows = layout.rows();
    for (std::size_t screenRow = 0; screenRow < viewport.height(); ++screenRow) {
        if (screenRow > 0) {
            frame += "\r\n"; // never after the last row, so the screen does not scroll
        }
        const std::size_t rowIndex = viewport.top() + screenRow;
        if (rowIndex < rows.size()) {
            frame += displaySlice(rows[rowIndex].text, viewport.left(), viewport.width());
        }
        frame += "\x1b[K"; // clear any leftover characters from a previous frame
    }
    frame += "\x1b[J";

    const CursorPosition& cursor = layout.cursor();
    const std::size_t screenRow = cursor.visualRow - viewport.top() + 1;
    const std::size_t screenColumn = cursor.column - viewport.left() + 1;
    frame += "\x1b[" + std::to_string(screenRow) + ";" + std::to_string(screenColumn) + "H";
    frame += "\x1b[?25h";
    return frame;
}

} // namespace bnote
