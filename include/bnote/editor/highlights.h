#ifndef BNOTE_EDITOR_HIGHLIGHTS_H
#define BNOTE_EDITOR_HIGHLIGHTS_H

#include <cstddef>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "bnote/editor/highlight_color.h"
#include "bnote/editor/layout.h"

namespace bnote {

// A highlighted stretch of the document and its color.
struct Highlight {
    BufferRange range;
    HighlightColor color;

    bool operator==(const Highlight& other) const {
        return range == other.range && color == other.color;
    }
};

// Which highlights a jump visits: only those of this exact color, or every highlight when empty.
// Black (0) is a color like the others, so "no filter" is not the same as the filter 0.
using ColorFilter = std::optional<HighlightColor>;

// Where a jump lands: a highlight, its place among the highlights the jump visits (counting
// from 1), and whether the jump went past the end (or start) of the document to get there.
struct JumpTarget {
    Highlight highlight;
    std::size_t index;
    bool wrapped;
};

// The parts of a document the user has highlighted, each in one color. Knows nothing about keys
// or the terminal.
//
// The highlights are always sorted, not empty, and never overlap. Two that touch have different
// colors: a stretch of highlighted text in one color is always exactly one highlight, so
// look-ups can use binary search. Positions are (line, character) like the rest of the editor,
// and a highlight ends before its `end`, as a selection does.
//
// The text under a highlight changes as the user edits. The editor reports every change
// with onInsert and onErase so the highlights keep following their text.
class Highlights {
public:
    // The highlights in document order.
    const std::vector<Highlight>& all() const { return highlights_; }
    bool empty() const { return highlights_.empty(); }

    // Highlights the parts of `range` that are not highlighted yet in `color`. Text that is
    // already highlighted keeps its color.
    void add(const BufferRange& range, HighlightColor color);
    // Un-highlights all of `range`, splitting or shortening highlights that stick out of it.
    void remove(const BufferRange& range);
    // Gives the highlighted text in `range` the color `color`, splitting highlights that stick
    // out of it. Text in `range` that is not highlighted stays that way.
    void recolor(const BufferRange& range, HighlightColor color);
    void clear() { highlights_.clear(); }

    // `highlights` cleaned up to follow the rules above and cut to fit the document (`lines`, one
    // entry per line): sorted, empty ones dropped, anything past the end of the text pulled
    // back to it, and where two overlap, the earlier one keeps the overlap. Neighbours of the same
    // color are joined.
    static std::vector<Highlight> fitted(std::vector<Highlight> highlights,
                                         const std::vector<std::string>& lines);
    // How many highlights a jump with `filter` visits.
    std::size_t count(const ColorFilter& filter) const;
    // The first highlight that starts after `from`, or the first one of all if there is none
    // (then `wrapped` is set). Only highlights matching `filter` are considered. Empty when
    // none matches. A highlight that starts at `from` is not "after" it, so repeating the jump
    // from where the last one landed moves on.
    std::optional<JumpTarget> next(const BufferPosition& from, const ColorFilter& filter) const;
    // The last highlight that starts before `from`, or the last one of all if there is none.
    std::optional<JumpTarget> previous(const BufferPosition& from, const ColorFilter& filter) const;

    // Replaces the highlights with `highlights` fitted to the document. Used when one is opened.
    void set(std::vector<Highlight> highlights, const std::vector<std::string>& lines) {
        highlights_ = fitted(std::move(highlights), lines);
    }

    // Text was inserted at `at`; the character after it is now at `end`. Highlights after
    // the insert move along. A highlight that has the insert strictly inside grows to hold
    // it; one that starts or ends exactly at `at` does not, so typing next to a highlight
    // never extends it.
    void onInsert(BufferPosition at, BufferPosition end);
    // The text in `range` was deleted. Highlights shrink or vanish with it, and highlights
    // of the same color that end up touching are joined.
    void onErase(const BufferRange& range);

private:
    std::vector<Highlight> highlights_;
};

} // namespace bnote

#endif // BNOTE_EDITOR_HIGHLIGHTS_H
