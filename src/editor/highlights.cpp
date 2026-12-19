#include "bnote/editor/highlights.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <utility>

#include "bnote/text/utf8.h"

namespace bnote {

namespace {

// Orderings for std::lower_bound and std::upper_bound over the stored ranges. The ranges are
// sorted and do not overlap, so their ends are sorted too. Each is true for the ranges the
// search skips, so the search stops at the first range it is false for.
// Skips ranges that end before `position`, so the search finds the first that ends at or after it.
bool endsBefore(const BufferRange& range, const BufferPosition& position) {
    return range.end < position;
}
// Skips ranges that end at or before `position`: finds the first that ends after it.
bool endsAtOrBefore(const BufferRange& range, const BufferPosition& position) {
    return range.end <= position;
}
// Skips ranges that start before `position`: finds the first that starts at or after it.
bool startsBefore(const BufferRange& range, const BufferPosition& position) {
    return range.start < position;
}
// (upper_bound) Stops at the first range that starts after `position`.
bool startsAfter(const BufferPosition& position, const BufferRange& range) {
    return position < range.start;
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

// Restores the Highlights rules within ranges[begin, end), which must already be in order and
// start no earlier than the range before `begin`: drops empty ranges and joins ranges that
// overlap or touch.
void tidy(std::vector<BufferRange>& ranges, std::size_t begin, std::size_t end) {
    std::size_t write = begin;
    for (std::size_t read = begin; read < end; ++read) {
        const BufferRange range = ranges[read];
        if (range.empty()) continue;
        if (write > 0 && range.start <= ranges[write - 1].end) {
            ranges[write - 1].end = std::max(ranges[write - 1].end, range.end);
        } else {
            ranges[write++] = range;
        }
    }
    ranges.erase(ranges.begin() + static_cast<std::ptrdiff_t>(write),
                 ranges.begin() + static_cast<std::ptrdiff_t>(end));
}

} // namespace

bool Highlights::covers(const BufferRange& range) const {
    if (range.empty()) return false;
    // Only one stored range can hold all of `range`: the first one that reaches its end.
    const auto it = std::lower_bound(ranges_.begin(), ranges_.end(), range.end, endsBefore);
    return it != ranges_.end() && it->start <= range.start;
}

void Highlights::add(const BufferRange& range) {
    if (range.empty()) return;
    // The stored ranges that overlap or touch `range` are [first, last); they all become one.
    const auto first = std::lower_bound(ranges_.begin(), ranges_.end(), range.start, endsBefore);
    const auto last = std::upper_bound(first, ranges_.end(), range.end, startsAfter);
    BufferRange joined = range;
    if (first != last) {
        joined.start = std::min(joined.start, first->start);
        joined.end = std::max(joined.end, std::prev(last)->end);
    }
    const auto at = ranges_.erase(first, last);
    ranges_.insert(at, joined);
}

void Highlights::remove(const BufferRange& range) {
    if (range.empty()) return;
    // The stored ranges that overlap `range` (touching does not count) are [first, last).
    const auto first = std::lower_bound(ranges_.begin(), ranges_.end(), range.start, endsAtOrBefore);
    const auto last = std::lower_bound(first, ranges_.end(), range.end, startsBefore);
    if (first == last) return;

    // Only the first and last of them can stick out of `range`; what sticks out stays highlighted.
    std::vector<BufferRange> kept;
    if (first->start < range.start) kept.push_back({first->start, range.start});
    if (range.end < std::prev(last)->end) kept.push_back({range.end, std::prev(last)->end});

    const auto at = ranges_.erase(first, last);
    ranges_.insert(at, kept.begin(), kept.end());
}

void Highlights::toggle(const BufferRange& range) {
    if (covers(range)) {
        remove(range);
    } else {
        add(range);
    }
}

std::vector<BufferRange> Highlights::fitted(std::vector<BufferRange> ranges,
                                            const std::vector<std::string>& lines) {
    if (lines.empty()) return {};
    for (BufferRange& range : ranges) {
        range.start = clampedTo(range.start, lines);
        range.end = clampedTo(range.end, lines);
    }
    std::sort(ranges.begin(), ranges.end(), [](const BufferRange& a, const BufferRange& b) {
        return a.start < b.start;
    });
    tidy(ranges, 0, ranges.size());
    return ranges;
}

void Highlights::onInsert(BufferPosition at, BufferPosition end) {
    if (!(at < end)) return;
    const bool addsLines = end.row != at.row;
    // Ranges that end before `at` do not move, so start with the first one that reaches it.
    auto it = std::lower_bound(ranges_.begin(), ranges_.end(), at, endsBefore);
    for (; it != ranges_.end(); ++it) {
        // Typing within a line does not move anything on later lines, so stop there.
        if (!addsLines && it->start.row > at.row) break;
        // A start at `at` moves (the new text is in front of the highlight); an end at `at`
        // stays (the new text is after it). Only something strictly inside grows.
        if (at <= it->start) it->start = movedByInsert(it->start, at, end);
        if (at < it->end) it->end = movedByInsert(it->end, at, end);
    }
}

void Highlights::onErase(const BufferRange& erased) {
    if (erased.empty()) return;
    const bool removesLines = erased.end.row != erased.start.row;
    auto it = std::lower_bound(ranges_.begin(), ranges_.end(), erased.start, endsAtOrBefore);
    const std::size_t first = static_cast<std::size_t>(it - ranges_.begin());
    for (; it != ranges_.end(); ++it) {
        // Deleting within a line does not move anything on later lines, so stop there.
        if (!removesLines && it->start.row > erased.end.row) break;
        it->start = movedByErase(it->start, erased);
        it->end = movedByErase(it->end, erased);
    }
    // Moved ranges may now be empty or touch each other, or touch the range just before them.
    tidy(ranges_, first > 0 ? first - 1 : 0, static_cast<std::size_t>(it - ranges_.begin()));
}

} // namespace bnote
