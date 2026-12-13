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
    const std::size_t n = a.size();
    const std::size_t m = b.size();

    // lcs[i][j] = LCS length of a[i..] and b[j..].
    std::vector<std::vector<std::size_t>> lcs(n + 1, std::vector<std::size_t>(m + 1, 0));
    for (std::size_t i = n; i-- > 0;) {
        for (std::size_t j = m; j-- > 0;) {
            lcs[i][j] = a[i] == b[j] ? lcs[i + 1][j + 1] + 1
                                     : std::max(lcs[i + 1][j], lcs[i][j + 1]);
        }
    }

    std::vector<DiffLine> result;
    std::size_t i = 0;
    std::size_t j = 0;
    while (i < n && j < m) {
        if (a[i] == b[j]) {
            result.push_back({DiffKind::Same, a[i]});
            ++i;
            ++j;
        } else if (lcs[i + 1][j] >= lcs[i][j + 1]) {
            result.push_back({DiffKind::Removed, a[i++]});
        } else {
            result.push_back({DiffKind::Added, b[j++]});
        }
    }
    while (i < n) result.push_back({DiffKind::Removed, a[i++]});
    while (j < m) result.push_back({DiffKind::Added, b[j++]});
    return result;
}

}  // namespace bnote
