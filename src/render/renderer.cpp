#include "bnote/render/renderer.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>

#include "bnote/history/line_diff.h"
#include "bnote/text/utf8.h"

namespace bnote {

namespace {

constexpr const char* kGreen = "\x1b[32m";
constexpr const char* kRed = "\x1b[31m";
constexpr const char* kReset = "\x1b[0m";

// How a character of the document is drawn. Text that is selected and highlighted gets a look
// of its own, so all three can be told apart.
enum class CellStyle { Plain, Highlight, Selection, SelectedHighlight };

constexpr const char* kHighlightStyle = "\x1b[30;43m";          // black on yellow
constexpr const char* kSelectionStyle = "\x1b[7m";              // reverse video
constexpr const char* kSelectedHighlightStyle = "\x1b[30;46m";  // black on cyan

const char* escapeFor(CellStyle style) {
    switch (style) {
    case CellStyle::Highlight:         return kHighlightStyle;
    case CellStyle::Selection:         return kSelectionStyle;
    case CellStyle::SelectedHighlight: return kSelectedHighlightStyle;
    case CellStyle::Plain:             break;
    }
    return kReset;
}

CellStyle styleOf(bool selected, bool highlighted) {
    if (selected) return highlighted ? CellStyle::SelectedHighlight : CellStyle::Selection;
    return highlighted ? CellStyle::Highlight : CellStyle::Plain;
}

// A stretch of characters in one visual row, as indices into the row's text: [from, to).
struct CharSpan {
    std::size_t from = 0;
    std::size_t to = 0;

    bool empty() const { return from >= to; }
    bool contains(std::size_t index) const { return index >= from && index < to; }
};

// The characters of `row` (which has `length` characters) that `range` covers.
CharSpan coveredIn(const BufferRange& range, const VisualRow& row, std::size_t length) {
    if (row.bufferRow < range.start.row || row.bufferRow > range.end.row) return {};
    const std::size_t from = row.bufferRow == range.start.row ? range.start.col : 0;
    const std::size_t to = row.bufferRow == range.end.row ? range.end.col : row.startCol + length;
    const std::size_t lo = std::max(from, row.startCol);
    const std::size_t hi = std::min(to, row.startCol + length);
    if (lo >= hi) return {};
    return {lo - row.startCol, hi - row.startCol};
}

// The parts of `row` that the highlights cover, in order. The highlights are sorted and do
// not overlap, so a binary search skips the ones above the row, and the loop stops at the
// first one below it.
std::vector<CharSpan> highlightsIn(const std::vector<BufferRange>& highlights, const VisualRow& row,
                                   std::size_t length) {
    std::vector<CharSpan> spans;
    auto it = std::lower_bound(highlights.begin(), highlights.end(), row.bufferRow,
                               [](const BufferRange& range, std::size_t bufferRow) {
                                   return range.end.row < bufferRow;
                               });
    for (; it != highlights.end() && it->start.row <= row.bufferRow; ++it) {
        const CharSpan span = coveredIn(*it, row, length);
        if (!span.empty()) spans.push_back(span);
    }
    return spans;
}

// The text cut to `width` columns and padded with spaces to exactly that width.
std::string padded(const std::string& text, std::size_t width) {
    std::string cell = displaySlice(text, 0, width);
    const std::size_t used = displayWidth(cell, codePointCount(cell));
    cell.append(width > used ? width - used : 0, ' ');
    return cell;
}

// "YYYY-MM-DD HH:MM:SS" in UTC, by integer arithmetic only (days-from-civil inverse).
std::string formatUtc(std::int64_t unixSeconds) {
    std::int64_t days = unixSeconds / 86400;
    std::int64_t secs = unixSeconds % 86400;
    if (secs < 0) {
        secs += 86400;
        --days;
    }
    const std::int64_t z = days + 719468;
    const std::int64_t era = (z >= 0 ? z : z - 146096) / 146097;
    const std::int64_t doe = z - era * 146097;
    const std::int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const std::int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const std::int64_t mp = (5 * doy + 2) / 153;
    const std::int64_t day = doy - (153 * mp + 2) / 5 + 1;
    const std::int64_t month = mp < 10 ? mp + 3 : mp - 9;
    const std::int64_t year = yoe + era * 400 + (month <= 2 ? 1 : 0);
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%04lld-%02lld-%02lld %02lld:%02lld:%02lld",
                  static_cast<long long>(year), static_cast<long long>(month),
                  static_cast<long long>(day), static_cast<long long>(secs / 3600),
                  static_cast<long long>(secs % 3600 / 60), static_cast<long long>(secs % 60));
    return buffer;
}

// The status row: the file name (with * when there are unsaved changes), then what is
// happening now: the name prompt with any error, or the latest message. At most `cols` cells.
std::string statusLine(const Session& session, std::size_t cols) {
    std::string text = session.documentName();
    if (session.hasUnsavedChanges()) text += " *";
    if (session.readOnly()) text += " (read-only)";

    std::string body;
    if (session.mode() == SessionMode::NamePrompt) {
        body = (session.promptTarget() == SaveTarget::Internal ? "Save Internally: " : "Save Externally: ") +
               session.prompt();
        if (!session.message().empty()) body += "  -  " + session.message();
    } else if (session.mode() == SessionMode::Find) {
        body = "Find: " + session.findText();
        if (!session.message().empty()) body += "  -  " + session.message();
    } else {
        body = session.message();
    }
    if (!body.empty()) text += "  |  " + body;
    return displaySlice(text, 0, cols);
}

// The shortcut bar: the keys that work right now, as many whole entries as fit in `cols` cells.
std::string shortcutBar(const Session& session, std::size_t cols) {
    std::string bar;
    for (const Shortcut& shortcut : session.shortcuts()) {
        const std::string entry = shortcut.keys + " " + shortcut.action;
        const std::string next = bar.empty() ? entry : bar + "   |   " + entry;
        if (displayWidth(next, codePointCount(next)) > cols) break;
        bar = next;
    }
    return bar;
}

// One full-width bar row in reverse video. One cell is left free so the last column of
// the screen is never written, which some consoles would turn into a scroll.
std::string barRow(const std::string& text, std::size_t screenCols) {
    const std::size_t width = screenCols > 1 ? screenCols - 1 : 1;
    return "\x1b[7m" + padded(text, width) + "\x1b[0m";
}

// Version list on the left, changes of the selected version on the right,
// exactly `height` rows joined by "\r\n" with no trailing break.
// The open picker: one file per row, with the highlighted file marked. Scrolls to keep it visible.
std::string renderOpenPicker(const Session& session, std::size_t height, std::size_t cols) {
    const std::vector<OpenChoice>& choices = session.openChoices();
    const std::size_t selected = session.openSelection();
    const std::size_t top = selected >= height ? selected - height + 1 : 0;

    std::string out;
    for (std::size_t row = 0; row < height; ++row) {
        if (row > 0) out += "\r\n";
        const std::size_t pos = top + row;
        std::string line;
        if (pos < choices.size()) {
            line = (pos == selected ? "> " : "  ") + choices[pos].label;
        }
        out += padded(line, cols);
    }
    return out;
}

std::string renderHistory(const Session& session, std::size_t height, std::size_t cols) {
    const VersionHistory& history = session.history();
    const std::size_t count = history.size();
    const std::size_t leftWidth = cols / 2;
    const std::size_t rightWidth = cols > leftWidth + 1 ? cols - leftWidth - 1 : 0;

    // Screen position 0 is the newest version; Session indices are oldest first.
    const bool hasSelection = count > 0 && session.historySelection() < count;
    const std::size_t selectedPos = hasSelection ? count - 1 - session.historySelection() : 0;
    const std::size_t listTop = selectedPos >= height ? selectedPos - height + 1 : 0;

    // The text column: the selected version's changes or whole text, scrolled as the session says.
    const std::vector<DiffLine> changes = hasSelection ? session.historyLines() : std::vector<DiffLine>{};
    const std::size_t maxScroll = changes.size() > height ? changes.size() - height : 0;
    const std::size_t top = std::min(session.historyScroll(), maxScroll);

    std::string out;
    for (std::size_t row = 0; row < height; ++row) {
        if (row > 0) out += "\r\n";

        std::string left;
        const std::size_t pos = listTop + row;
        if (count == 0) {
            if (row == 0) left = "No versions yet.";
        } else if (pos < count) {
            left = (pos == selectedPos ? "> " : "  ") + std::string("Version ") +
                   std::to_string(count - pos) + "  " +
                   formatUtc(history.at(count - 1 - pos).unixSeconds) + " UTC";
        }
        out += padded(left, leftWidth);
        out += '|';

        if (top + row < changes.size() && rightWidth > 0) {
            const DiffLine& line = changes[top + row];
            if (line.kind == DiffKind::Same) {
                out += displaySlice(line.text, 0, rightWidth);
            } else {
                const bool added = line.kind == DiffKind::Added;
                out += added ? kGreen : kRed;
                out += displaySlice((added ? "+ " : "- ") + line.text, 0, rightWidth);
                out += kReset;
            }
        }
        out += "\x1b[K";
    }
    return out;
}

// The part of one visual row inside the viewport's columns, with the characters in `selection`
// and in `highlights` (indices into the row's text, in order) drawn in their styles.
std::string drawRowSlice(const std::string& text, std::size_t fromCell, std::size_t maxCells,
                         const CharSpan& selection, const std::vector<CharSpan>& highlights) {
    const std::size_t toCell = fromCell + maxCells;
    std::string out;
    CellStyle current = CellStyle::Plain;
    std::size_t cell = 0;
    std::size_t index = 0;
    std::size_t nextHighlight = 0;
    for (char32_t cp : toCodePoints(text)) {
        const auto width = static_cast<std::size_t>(codePointWidth(cp));
        if (cell >= toCell) break;
        // Same rule as displaySlice: only characters that lie entirely inside the range are drawn.
        if (cell >= fromCell && cell + width <= toCell) {
            while (nextHighlight < highlights.size() && highlights[nextHighlight].to <= index) {
                ++nextHighlight;
            }
            const bool highlighted =
                nextHighlight < highlights.size() && highlights[nextHighlight].contains(index);
            const CellStyle wanted = styleOf(selection.contains(index), highlighted);
            if (wanted != current) {
                // Each style starts from a clean slate: reverse video would otherwise linger.
                if (current != CellStyle::Plain) out += kReset;
                if (wanted != CellStyle::Plain) out += escapeFor(wanted);
                current = wanted;
            }
            out += encodeUtf8(cp);
        }
        cell += width;
        ++index;
    }
    if (current != CellStyle::Plain) out += kReset;
    return out;
}

} // namespace

std::string renderFrame(const Layout& layout, const Viewport& viewport,
                        const std::optional<BufferRange>& selection,
                        const std::vector<BufferRange>& highlights) {
    // Hide the cursor while drawing, redraw from the top-left, then show it at the editing position.
    std::string frame = "\x1b[?25l\x1b[H";

    const auto& rows = layout.rows();
    for (std::size_t screenRow = 0; screenRow < viewport.height(); ++screenRow) {
        if (screenRow > 0) {
            frame += "\r\n"; // never after the last row, so the screen does not scroll
        }
        const std::size_t rowIndex = viewport.top() + screenRow;
        if (rowIndex < rows.size()) {
            const VisualRow& row = rows[rowIndex];
            // Work out which characters of this row are selected and which are highlighted.
            const std::size_t length = codePointCount(row.text);
            const CharSpan selected = selection ? coveredIn(*selection, row, length) : CharSpan{};
            const std::vector<CharSpan> marked = highlightsIn(highlights, row, length);
            if (selected.empty() && marked.empty()) {
                frame += displaySlice(row.text, viewport.left(), viewport.width());
            } else {
                frame += drawRowSlice(row.text, viewport.left(), viewport.width(), selected, marked);
            }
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

std::string renderSession(const Session& session, ScreenSize screen) {
    // The bottom two rows are the status row and the shortcut bar; the editor has the rest.
    const std::size_t editorRows = screen.rows > 2 ? screen.rows - 2 : 1;
    const std::size_t statusRow = screen.rows > 1 ? screen.rows - 1 : 1;
    const std::string status = barRow(statusLine(session, screen.cols), screen.cols);
    const std::string bar = barRow(shortcutBar(session, screen.cols), screen.cols);

    std::string frame;
    if (session.mode() == SessionMode::Open) {
        frame = "\x1b[?25l\x1b[H" + renderOpenPicker(session, editorRows, screen.cols);
        frame += "\r\n" + status + "\r\n" + bar + "\x1b[K\x1b[J";
        return frame;
    }
    if (session.mode() == SessionMode::History) {
        frame = "\x1b[?25l\x1b[H" + renderHistory(session, editorRows, screen.cols);
        frame += "\r\n" + status + "\r\n" + bar + "\x1b[K\x1b[J";
        return frame;
    }

    const Editor& editor = session.editor();
    const Layout layout = editor.layout();
    Viewport viewport = editor.viewport();
    viewport.setSize(editorRows, screen.cols);
    const CursorPosition cursor = layout.cursor();
    viewport.scrollTo(cursor.visualRow, editor.wrapping() ? 0 : cursor.column);
    frame = renderFrame(layout, viewport, editor.selectionRange(), editor.highlights().ranges());

    // renderFrame ends with "<clear>\x1b[row;colH\x1b[?25h". Put the status row in
    // before the cursor placement, then restore the cursor.
    const std::string showCursor = "\x1b[?25h";
    const std::size_t placeAt = frame.rfind("\x1b[", frame.size() - showCursor.size() - 1);
    const std::string place = frame.substr(placeAt, frame.size() - showCursor.size() - placeAt);
    frame.resize(placeAt);
    frame += "\x1b[" + std::to_string(statusRow) + ";1H" + status;
    frame += "\x1b[" + std::to_string(screen.rows) + ";1H" + bar;
    frame += place + showCursor;
    return frame;
}

} // namespace bnote
