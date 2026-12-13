#include "bnote/editor/layout.h"

#include <algorithm>

#include "bnote/text/utf8.h"

namespace bnote {

namespace {

// Character indices at which each wrapped row of `line` starts. Always has at least one entry.
std::vector<std::size_t> rowStarts(const std::string& line, std::size_t width) {
    std::vector<std::size_t> starts{0};
    std::size_t cells = 0;
    std::size_t index = 0;
    for (char32_t cp : toCodePoints(line)) {
        const auto cellWidth = static_cast<std::size_t>(codePointWidth(cp));
        // Start a new row before a character that does not fit. A row always takes at least
        // one character, so an over-wide character on its own row does not loop forever.
        if (cells > 0 && cells + cellWidth > width) {
            starts.push_back(index);
            cells = 0;
        }
        cells += cellWidth;
        ++index;
    }
    return starts;
}

} // namespace

Layout::Layout(const TextBuffer& buffer, std::size_t width, bool wrap)
    : width_(std::max<std::size_t>(width, 1)), wrap_(wrap) {
    const auto& lines = buffer.lines();
    for (std::size_t r = 0; r < lines.size(); ++r) {
        const std::string& line = lines[r];
        const std::vector<std::size_t> starts =
            wrap_ ? rowStarts(line, width_) : std::vector<std::size_t>{0};

        for (std::size_t j = 0; j < starts.size(); ++j) {
            const std::size_t begin = byteOffset(line, starts[j]);
            const std::size_t end = j + 1 < starts.size() ? byteOffset(line, starts[j + 1])
                                                          : line.size();
            rows_.push_back(VisualRow{line.substr(begin, end - begin), r, starts[j]});
        }

        if (r == buffer.row()) {
            const std::size_t col = buffer.col();
            // The cursor belongs to the last row that starts at or before it.
            std::size_t segment = 0;
            for (std::size_t j = 0; j < starts.size(); ++j) {
                if (starts[j] <= col) {
                    segment = j;
                }
            }
            const std::size_t cells = displayWidth(line, col) - displayWidth(line, starts[segment]);
            cursor_.visualRow = rows_.size() - starts.size() + segment;
            // At the end of a full wrapped row the cursor stays on the row's last cell.
            cursor_.column = wrap_ ? std::min(cells, width_ - 1) : cells;
        }
    }
}

BufferPosition Layout::positionAt(std::size_t visualRow, std::size_t column) const {
    visualRow = std::min(visualRow, rows_.size() - 1);
    const VisualRow& row = rows_[visualRow];

    std::size_t chars = codePointsWithinWidth(row.text, column);
    const std::size_t total = codePointCount(row.text);
    // Where a wrapped line continues onto the next row, stay on this row's last character
    // rather than jumping to the first character of the next row.
    const bool continues = visualRow + 1 < rows_.size() && rows_[visualRow + 1].bufferRow == row.bufferRow;
    if (continues && chars == total && chars > 0) {
        chars = total - 1;
    }
    return BufferPosition{row.bufferRow, row.startCol + chars};
}

} // namespace bnote
