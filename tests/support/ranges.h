#pragma once

#include <cstddef>
#include <vector>

#include "bnote/editor/highlight_color.h"
#include "bnote/editor/highlights.h"
#include "bnote/editor/layout.h"

namespace bnote_test {

using Ranges = std::vector<bnote::BufferRange>;
using Marked = std::vector<bnote::Highlight>;

// The range from (row1, col1) up to, not including, (row2, col2).
inline bnote::BufferRange range(std::size_t row1, std::size_t col1, std::size_t row2, std::size_t col2) {
    return bnote::BufferRange{{row1, col1}, {row2, col2}};
}

// The same range as a highlight, in the default color unless another is given.
inline bnote::Highlight mark(std::size_t row1, std::size_t col1, std::size_t row2, std::size_t col2,
                             bnote::HighlightColor color = bnote::kDefaultHighlightColor) {
    return bnote::Highlight{range(row1, col1, row2, col2), color};
}

} // namespace bnote_test
