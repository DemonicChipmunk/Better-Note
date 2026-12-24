#include "bnote/editor/highlights.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <optional>
#include <utility>

#include "bnote/text/utf8.h"

namespace bnote {

namespace {

using MaybeColor = std::optional<HighlightColor>;

// Orderings for std::lower_bound and std::upper_bound over the stored highlights. They are
// sorted and do not overlap, so their ends are sorted too. Each is true for the highlights the
// search skips, so the search stops at the first highlight it is false for.
// Skips highlights that end before `position`, so the search finds the first that ends at or after it.
bool endsBefore(const Highlight& highlight, const BufferPosition& position) {
    return highlight.range.end < position;
}
// Skips highlights that end at or before `position`: finds the first that ends after it.
bool endsAtOrBefore(const Highlight& highlight, const BufferPosition& position) {
    return highlight.range.end <= position;
}
// (upper_bound) Stops at the first highlight that starts after `position`.
bool startsAfter(const BufferPosition& position, const Highlight& highlight) {
    return position < highlight.range.start;
}

// Where `position` (at or after `at`) is once text has been inserted at `at` and the text that
// followed it now starts at `end`.
BufferPosition movedByInsert(BufferPosition position, BufferPosition at, BufferPosition end) {
    if (position.row == at.row) {
        return {end.row, end.col + (position.col - at.col)};
    }
    return {position.row + (end.row - at.row), position.col};
}

// Where `position` is once the text in `erased` has been deleted. A position inside the deleted
// text ends up where the deleted text started.
BufferPosition movedByErase(BufferPosition position, const BufferRange& erased) {
    if (position <= erased.start) return position;
    if (position <= erased.end) return erased.start;
    if (position.row == erased.end.row) {
        return {erased.start.row, erased.start.col + (position.col - erased.end.col)};
    }
    return {position.row - (erased.end.row - erased.start.row), position.col};
}

// `position` cut to a place that exists in the document: past the last line means the end of
// the document, and past the end of a line means the end of that line.
BufferPosition clampedTo(BufferPosition position, const std::vector<std::string>& lines) {
    if (position.row >= lines.size()) {
        const std::size_t last = lines.size() - 1;
        return {last, codePointCount(lines[last])};
    }
    return {position.row, std::min(position.col, codePointCount(lines[position.row]))};
}

// Restores the Highlights rules within highlights[begin, end), which must already be in order and
// start no earlier than the highlight before `begin`: drops empty highlights, joins neighbours
// of the same color that overlap or touch, and where two of different colors overlap, lets the
// earlier one keep the overlap.
void tidy(std::vector<Highlight>& highlights, std::size_t begin, std::size_t end) {
    std::size_t write = begin;
    for (std::size_t read = begin; read < end; ++read) {
        Highlight highlight = highlights[read];
        if (highlight.range.empty()) continue;
        if (write > 0 && highlight.range.start <= highlights[write - 1].range.end) {
            Highlight& previous = highlights[write - 1];
            if (highlight.color == previous.color) {
                previous.range.end = std::max(previous.range.end, highlight.range.end);
                continue;
            }
            highlight.range.start = previous.range.end;
            if (highlight.range.empty()) continue;  // it was inside the earlier one
        }
        highlights[write++] = highlight;
    }
    highlights.erase(highlights.begin() + static_cast<std::ptrdiff_t>(write),
                     highlights.begin() + static_cast<std::ptrdiff_t>(end));
}

// The one way add, remove and recolor change the highlights. The text in `range` gets the
// color `rule` picks for it: the rule is given the color the text has now (none if it is not
// highlighted) and returns the color it should have (none for not highlighted). Text outside
// `range` is left as it is. Highlights are split where `range` cuts them, and neighbours that
// end up with the same color are joined.
//
// Only the highlights that overlap or touch `range` are looked at (a touching one may need to
// join with what the rule produces), and they are replaced by the rebuilt pieces.
template <typename Rule>
void rewrite(std::vector<Highlight>& highlights, const BufferRange& range, Rule rule) {
    if (range.empty()) return;
    const auto first = std::lower_bound(highlights.begin(), highlights.end(), range.start, endsBefore);
    const auto last = std::upper_bound(first, highlights.end(), range.end, startsAfter);

    std::vector<Highlight> pieces;
    const auto emit = [&pieces](const BufferRange& piece, const MaybeColor& color) {
        if (!color || piece.empty()) return;
        if (!pieces.empty() && pieces.back().range.end == piece.start && pieces.back().color == *color) {
            pieces.back().range.end = piece.end;
        } else {
            pieces.push_back({piece, *color});
        }
    };

    // Everything in `range` before `done` has been dealt with.
    BufferPosition done = range.start;
    for (auto it = first; it != last; ++it) {
        const BufferRange& old = it->range;
        emit({old.start, std::min(old.end, range.start)}, it->color);            // before `range`
        emit({done, std::min(old.start, range.end)}, rule(std::nullopt));         // the gap in front of it
        emit({std::max(old.start, range.start), std::min(old.end, range.end)},    // inside `range`
             rule(it->color));
        emit({std::max(old.start, range.end), old.end}, it->color);               // after `range`
        done = std::max(done, std::min(old.end, range.end));
    }
    emit({done, range.end}, rule(std::nullopt));  // the gap after the last one

    const auto at = highlights.erase(first, last);
    highlights.insert(at, pieces.begin(), pieces.end());
}

} // namespace

void Highlights::add(const BufferRange& range, HighlightColor color) {
    rewrite(highlights_, range, [color](const MaybeColor& now) { return now ? now : MaybeColor(color); });
}

void Highlights::remove(const BufferRange& range) {
    rewrite(highlights_, range, [](const MaybeColor&) { return MaybeColor(); });
}

void Highlights::recolor(const BufferRange& range, HighlightColor color) {
    rewrite(highlights_, range, [color](const MaybeColor& now) { return now ? MaybeColor(color) : MaybeColor(); });
}

std::vector<Highlight> Highlights::fitted(std::vector<Highlight> highlights,
                                          const std::vector<std::string>& lines) {
    if (lines.empty()) return {};
    for (Highlight& highlight : highlights) {
        highlight.range.start = clampedTo(highlight.range.start, lines);
        highlight.range.end = clampedTo(highlight.range.end, lines);
    }
    // A stable sort, so of two that start together the one that came first is the earlier one.
    std::stable_sort(highlights.begin(), highlights.end(), [](const Highlight& a, const Highlight& b) {
        return a.range.start < b.range.start;
    });
    tidy(highlights, 0, highlights.size());
    return highlights;
}

namespace {

// A test for the highlights a jump with `filter` visits.
auto passes(const ColorFilter& filter) {
    return [filter](const Highlight& highlight) { return !filter || highlight.color == *filter; };
}

// The place of `highlights[at]` among the highlights `filter` lets through, counting from 1.
std::size_t placeAmong(const std::vector<Highlight>& highlights, std::size_t at, const ColorFilter& filter) {
    const auto through = highlights.begin() + static_cast<std::ptrdiff_t>(at) + 1;
    return static_cast<std::size_t>(std::count_if(highlights.begin(), through, passes(filter)));
}

} // namespace

std::size_t Highlights::count(const ColorFilter& filter) const {
    return static_cast<std::size_t>(std::count_if(highlights_.begin(), highlights_.end(), passes(filter)));
}

std::optional<JumpTarget> Highlights::next(const BufferPosition& from, const ColorFilter& filter) const {
    // The highlights are sorted by start, so everything from `first` on starts after `from`.
    const auto first = std::upper_bound(highlights_.begin(), highlights_.end(), from, startsAfter);
    auto found = std::find_if(first, highlights_.end(), passes(filter));
    const bool wrapped = found == highlights_.end();
    if (wrapped) {
        found = std::find_if(highlights_.begin(), first, passes(filter));
        if (found == first) return std::nullopt;
    }
    const auto at = static_cast<std::size_t>(found - highlights_.begin());
    return JumpTarget{*found, placeAmong(highlights_, at, filter), wrapped};
}

std::optional<JumpTarget> Highlights::previous(const BufferPosition& from, const ColorFilter& filter) const {
    // Everything before `end` starts before `from`.
    const auto end = std::lower_bound(highlights_.begin(), highlights_.end(), from,
                                      [](const Highlight& h, const BufferPosition& position) { return h.range.start < position; });
    const auto matching = passes(filter);
    // Searching backwards: the reverse iterators run from the last highlight before `from` down to the first.
    auto found = std::find_if(std::make_reverse_iterator(end), highlights_.rend(), matching);
    const bool wrapped = found == highlights_.rend();
    if (wrapped) {
        found = std::find_if(highlights_.rbegin(), std::make_reverse_iterator(end), matching);
        if (found == std::make_reverse_iterator(end)) return std::nullopt;
    }
    const auto at = static_cast<std::size_t>(highlights_.rend() - found) - 1;
    return JumpTarget{*found, placeAmong(highlights_, at, filter), wrapped};
}

void Highlights::onInsert(BufferPosition at, BufferPosition end) {
    if (!(at < end)) return;
    const bool addsLines = end.row != at.row;
    // Highlights that end before `at` do not move, so start with the first one that reaches it.
    auto it = std::lower_bound(highlights_.begin(), highlights_.end(), at, endsBefore);
    for (; it != highlights_.end(); ++it) {
        // Typing within a line does not move anything on later lines, so stop there.
        if (!addsLines && it->range.start.row > at.row) break;
        // A start at `at` moves (the new text is in front of the highlight); an end at `at`
        // stays (the new text is after it). Only something strictly inside grows.
        if (at <= it->range.start) it->range.start = movedByInsert(it->range.start, at, end);
        if (at < it->range.end) it->range.end = movedByInsert(it->range.end, at, end);
    }
}

void Highlights::onErase(const BufferRange& erased) {
    if (erased.empty()) return;
    const bool removesLines = erased.end.row != erased.start.row;
    auto it = std::lower_bound(highlights_.begin(), highlights_.end(), erased.start, endsAtOrBefore);
    const std::size_t first = static_cast<std::size_t>(it - highlights_.begin());
    for (; it != highlights_.end(); ++it) {
        // Deleting within a line does not move anything on later lines, so stop there.
        if (!removesLines && it->range.start.row > erased.end.row) break;
        it->range.start = movedByErase(it->range.start, erased);
        it->range.end = movedByErase(it->range.end, erased);
    }
    // Moved highlights may now be empty or touch each other, or touch the one just before them.
    tidy(highlights_, first > 0 ? first - 1 : 0, static_cast<std::size_t>(it - highlights_.begin()));
}

} // namespace bnote
