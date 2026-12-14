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

// The lines of a version's text, without the newlines. Empty text is one empty line.
std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (true) {
        const std::size_t end = text.find('\n', start);
        if (end == std::string::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return lines;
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

    // The right side lists either the changed lines or every line of the selected version.
    std::vector<DiffLine> changes;
    if (hasSelection && session.historyShowsWholeText()) {
        for (const std::string& line : splitLines(history.at(session.historySelection()).text)) {
            changes.push_back(DiffLine{DiffKind::Same, line});
        }
    } else if (hasSelection) {
        for (const DiffLine& line : history.changesIn(session.historySelection())) {
            if (line.kind != DiffKind::Same) changes.push_back(line);
        }
    }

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

        if (row < changes.size() && rightWidth > 0) {
            const DiffLine& line = changes[row];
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

} // namespace

// The part of one visual row inside the viewport's columns, with the characters at
// [selFrom, selTo) (indices into the row's text) drawn in reverse video.
std::string drawRowSlice(const std::string& text, std::size_t fromCell, std::size_t maxCells,
                         std::size_t selFrom, std::size_t selTo) {
    constexpr const char* kReverse = "\x1b[7m";
    constexpr const char* kPlain = "\x1b[0m";
    const std::size_t toCell = fromCell + maxCells;
    std::string out;
    bool reversed = false;
    std::size_t cell = 0;
    std::size_t index = 0;
    for (char32_t cp : toCodePoints(text)) {
        const auto width = static_cast<std::size_t>(codePointWidth(cp));
        if (cell >= toCell) break;
        // Same rule as displaySlice: only characters that lie entirely inside the range are drawn.
        if (cell >= fromCell && cell + width <= toCell) {
            const bool selected = index >= selFrom && index < selTo;
            if (selected != reversed) {
                out += selected ? kReverse : kPlain;
                reversed = selected;
            }
            out += encodeUtf8(cp);
        }
        cell += width;
        ++index;
    }
    if (reversed) out += kPlain;
    return out;
}

std::string renderFrame(const Layout& layout, const Viewport& viewport,
                        const std::optional<BufferRange>& selection) {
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
            // Work out which characters of this row the selection covers.
            std::size_t selFrom = 0;
            std::size_t selTo = 0;
            if (selection && row.bufferRow >= selection->start.row && row.bufferRow <= selection->end.row) {
                const std::size_t length = codePointCount(row.text);
                const std::size_t from = row.bufferRow == selection->start.row ? selection->start.col : 0;
                const std::size_t to = row.bufferRow == selection->end.row
                                           ? selection->end.col
                                           : row.startCol + length;
                const std::size_t lo = std::max(from, row.startCol);
                const std::size_t hi = std::min(to, row.startCol + length);
                if (lo < hi) {
                    selFrom = lo - row.startCol;
                    selTo = hi - row.startCol;
                }
            }
            if (selFrom < selTo) {
                frame += drawRowSlice(row.text, viewport.left(), viewport.width(), selFrom, selTo);
            } else {
                frame += displaySlice(row.text, viewport.left(), viewport.width());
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
    frame = renderFrame(layout, viewport, editor.selectionRange());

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
