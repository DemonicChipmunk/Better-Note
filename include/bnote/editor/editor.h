#ifndef BNOTE_EDITOR_EDITOR_H
#define BNOTE_EDITOR_EDITOR_H

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "bnote/editor/highlights.h"
#include "bnote/editor/layout.h"
#include "bnote/editor/text_buffer.h"
#include "bnote/editor/viewport.h"
#include "bnote/input/key_event.h"

namespace bnote {

// Applies key presses to the document. Knows nothing about the terminal.
class Editor {
public:
    enum class FindResult { Found, Wrapped, NotFound };

    void handle(const KeyEvent& event);

    // Selects the next occurrence of `query` (one line, not empty) and moves the cursor to
    // its end. The search starts at the cursor, or at the start of the current selection
    // when `skipCurrent` is false. Wraps to the top of the document if needed.
    FindResult selectMatch(const std::string& query, bool skipCurrent);

    // Sets the size of the text area in rows and columns, and keeps the cursor visible.
    void setViewSize(std::size_t rows, std::size_t cols);

    // Replaces the whole document with `text` (lines split on '\n'), puts the
    // cursor at the end, and keeps it visible.
    void setText(const std::string& text);
    // The whole document, lines joined with '\n'.
    std::string text() const;

    // How the document currently appears on screen.
    Layout layout() const;

    // True when a non-empty range is selected. The selection runs from the
    // anchor (where Shift was first held) to the cursor.
    bool hasSelection() const;
    // The selected range, ordered from earlier to later. Empty when nothing is selected.
    std::optional<BufferRange> selectionRange() const;
    // The selected text, lines joined with '\n'. Empty when nothing is selected.
    std::string selectedText() const;

    // These three act on the selection and return false, changing nothing, when nothing is
    // selected. The selection stays.
    // Highlights the selected text that is not highlighted yet in the default color.
    bool highlightSelection();
    // Gives the highlighted selected text the color `color`.
    bool recolorSelection(HighlightColor color);
    // Removes the highlights from the selected text.
    bool removeHighlightsInSelection();
    // Where a jump starts from: the start of the selection, or the cursor if nothing is selected.
    BufferPosition jumpOrigin() const;
    // Selects the next (or previous) highlight matching `filter`, wrapping around the document,
    // with the cursor at its end, and scrolls it into view. It starts from `from`, or from
    // jumpOrigin(). Returns where it landed, or nothing, changing nothing, when no highlight matches.
    std::optional<JumpTarget> jumpToHighlight(bool forward, const ColorFilter& filter,
                                              std::optional<BufferPosition> from = std::nullopt);
    // Replaces the highlights, cut to fit the document. Call after setText: setText clears them.
    void setHighlights(std::vector<Highlight> highlights);
    // The highlighted ranges. They move with the text as it is edited.
    const Highlights& highlights() const { return highlights_; }

    bool running() const { return running_; }
    bool wrapping() const { return wrap_; }
    const TextBuffer& buffer() const { return buffer_; }
    const Viewport& viewport() const { return viewport_; }

private:
    void moveVertically(bool up);
    void moveCursor(const KeyEvent& event);
    void deleteSelection();
    // Selects `range`, with the cursor at its end, and scrolls it into view.
    void selectRange(const BufferRange& range);
    void indent();
    void outdent();
    static std::size_t lastRowOf(const BufferRange& range);
    // Indents or outdents rows first..last (inclusive) by one tab stop.
    void shiftLines(std::size_t first, std::size_t last, bool indentLines);
    void updateView();
    // Edits at the cursor. Each one also tells the highlights, so they keep following their text.
    void insertCodePoint(char32_t codePoint);
    void insertNewline();
    void deleteBackward();  // Backspace without a selection

    TextBuffer buffer_;
    Highlights highlights_;

    // Runs `change` on the selected range and returns true, or returns false if nothing is selected.
    template <typename Change>
    bool changeSelectionHighlights(Change change) {
        const std::optional<BufferRange> range = selectionRange();
        if (!range) return false;
        change(*range);
        return true;
    }
    Viewport viewport_{1, 80};
    bool wrap_ = true;
    bool running_ = true;
    bool selecting_ = false;
    std::size_t anchorRow_ = 0;
    std::size_t anchorCol_ = 0;
};

} // namespace bnote

#endif // BNOTE_EDITOR_EDITOR_H
