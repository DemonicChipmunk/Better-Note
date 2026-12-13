#include "bnote/render/renderer.h"

namespace bnote {

std::string renderFrame(const TextBuffer& buffer) {
    // Hide the cursor while drawing, redraw from the top-left, then show it at the editing position.
    std::string frame = "\x1b[?25l\x1b[H";

    const auto& lines = buffer.lines();
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (i > 0) {
            frame += "\r\n";
        }
        frame += lines[i];
        frame += "\x1b[K"; // clear any leftover characters from a previous frame
    }
    frame += "\x1b[J"; // clear everything below the text

    frame += "\x1b[" + std::to_string(buffer.row() + 1) + ";" +
             std::to_string(buffer.col() + 1) + "H";
    frame += "\x1b[?25h";
    return frame;
}

} // namespace bnote
