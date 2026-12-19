#ifndef BNOTE_EDITOR_HIGHLIGHTS_H
#define BNOTE_EDITOR_HIGHLIGHTS_H

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "bnote/editor/layout.h"

namespace bnote {

// The parts of a document the user has highlighted. Knows nothing about keys or the terminal.
//
// The ranges are always sorted, not empty, and do not overlap or touch, so a stretch of
// highlighted text is always exactly one range and look-ups can use binary search.
// Positions are (line, character) like the rest of the editor, and a range ends before its
// `end`, as a selection does.
//
// The text under a highlight changes as the user edits. The editor reports every change
// with onInsert and onErase so the highlights keep following their text.
class Highlights {
public:
    // The highlighted ranges in document order.
    const std::vector<BufferRange>& ranges() const { return ranges_; }
    bool empty() const { return ranges_.empty(); }

    // True if every character of `range` is highlighted. An empty range is never covered.
    bool covers(const BufferRange& range) const;
    // Highlights all of `range`, joining any highlight it overlaps or touches.
    void add(const BufferRange& range);
    // Un-highlights all of `range`, splitting or shortening highlights that stick out of it.
    void remove(const BufferRange& range);
    // Removes `range` if all of it is highlighted, otherwise highlights all of it.
    void toggle(const BufferRange& range);
    void clear() { ranges_.clear(); }

    // `ranges` cleaned up to follow the rules above and cut to fit the document (`lines`, one
    // entry per line): sorted, joined where they overlap or touch, empty ones dropped, and
    // anything past the end of the text pulled back to it.
    static std::vector<BufferRange> fitted(std::vector<BufferRange> ranges,
                                           const std::vector<std::string>& lines);
    // Replaces the highlights with `ranges` fitted to the document. Used when one is opened.
    void set(std::vector<BufferRange> ranges, const std::vector<std::string>& lines) {
        ranges_ = fitted(std::move(ranges), lines);
    }

    // Text was inserted at `at`; the character after it is now at `end`. Highlights after
    // the insert move along. A highlight that has the insert strictly inside grows to hold
    // it; one that starts or ends exactly at `at` does not, so typing next to a highlight
    // never extends it.
    void onInsert(BufferPosition at, BufferPosition end);
    // The text in `range` was deleted. Highlights shrink or vanish with it, and highlights
    // that end up touching are joined.
    void onErase(const BufferRange& range);

private:
    std::vector<BufferRange> ranges_;
};

} // namespace bnote

#endif // BNOTE_EDITOR_HIGHLIGHTS_H
