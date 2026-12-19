#pragma once

#include <cstddef>
#include <vector>

#include "bnote/editor/layout.h"

namespace bnote_test {

using Ranges = std::vector<bnote::BufferRange>;

// The range from (row1, col1) up to, not including, (row2, col2).
inline bnote::BufferRange range(std::size_t row1, std::size_t col1, std::size_t row2, std::size_t col2) {
    return bnote::BufferRange{{row1, col1}, {row2, col2}};
}

} // namespace bnote_test
