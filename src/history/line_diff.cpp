#include "bnote/history/line_diff.h"

#include <algorithm>
#include <cstddef>

namespace bnote {

namespace {

std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (true) {
        std::size_t nl = text.find('\n', start);
        if (nl == std::string::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, nl - start));
        start = nl + 1;
    }
    return lines;
}

}  // namespace

std::vector<DiffLine> diffLines(const std::string& before, const std::string& after) {
    const std::vector<std::string> a = splitLines(before);
    const std::vector<std::string> b = splitLines(after);

    // Lines shared at the start and at the end are unchanged; only the middle
    // goes through the LCS, which keeps a small edit in a long text cheap.
    std::size_t prefix = 0;
    while (prefix < a.size() && prefix < b.size() && a[prefix] == b[prefix]) ++prefix;
    std::size_t suffix = 0;
    while (suffix < a.size() - prefix && suffix < b.size() - prefix &&
           a[a.size() - 1 - suffix] == b[b.size() - 1 - suffix]) {
        ++suffix;
    }

    std::vector<DiffLine> result;
    for (std::size_t k = 0; k < prefix; ++k) result.push_back({DiffKind::Same, a[k]});

    const std::size_t n = a.size() - prefix - suffix;
    const std::size_t m = b.size() - prefix - suffix;
    auto A = [&](std::size_t i) -> const std::string& { return a[prefix + i]; };
    auto B = [&](std::size_t j) -> const std::string& { return b[prefix + j]; };

    // lcs[i][j] = LCS length of the middle of a from i and the middle of b from j.
    std::vector<std::vector<std::size_t>> lcs(n + 1, std::vector<std::size_t>(m + 1, 0));
    for (std::size_t i = n; i-- > 0;) {
        for (std::size_t j = m; j-- > 0;) {
            lcs[i][j] = A(i) == B(j) ? lcs[i + 1][j + 1] + 1
                                     : std::max(lcs[i + 1][j], lcs[i][j + 1]);
        }
    }

    std::size_t i = 0;
    std::size_t j = 0;
    while (i < n && j < m) {
        if (A(i) == B(j)) {
            result.push_back({DiffKind::Same, A(i)});
            ++i;
            ++j;
        } else if (lcs[i + 1][j] >= lcs[i][j + 1]) {
            result.push_back({DiffKind::Removed, A(i++)});
        } else {
            result.push_back({DiffKind::Added, B(j++)});
        }
    }
    while (i < n) result.push_back({DiffKind::Removed, A(i++)});
    while (j < m) result.push_back({DiffKind::Added, B(j++)});

    for (std::size_t k = a.size() - suffix; k < a.size(); ++k) {
        result.push_back({DiffKind::Same, a[k]});
    }
    return result;
}

}  // namespace bnote
