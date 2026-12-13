#include "bnote/history/line_diff.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <string>

using namespace bnote;

TEST(LineDiffTest, IdenticalTextIsAllSame) {
    for (const auto& line : diffLines("a\nb", "a\nb")) EXPECT_EQ(line.kind, DiffKind::Same);
}

TEST(LineDiffTest, ReportsAddedAndRemovedLines) {
    auto diff = diffLines("a\nb\nc", "a\nx\nc");
    ASSERT_EQ(diff.size(), 4u);
    EXPECT_EQ(diff[1], (DiffLine{DiffKind::Removed, "b"}));
    EXPECT_EQ(diff[2], (DiffLine{DiffKind::Added, "x"}));
}

TEST(LineDiffTest, EmptyBeforeIsAllAdded) {
    auto diff = diffLines("", "one");
    ASSERT_FALSE(diff.empty());
    EXPECT_EQ(diff.back().kind, DiffKind::Added);
}

TEST(LineDiffTest, NoTrailingNewlineAddsNoEmptyLine) {
    EXPECT_EQ(diffLines("a\nb", "a\nb").size(), 2u);
    EXPECT_EQ(diffLines("a\nb\n", "a\nb\n").size(), 3u);
}

TEST(LineDiffTest, LongDocumentWithOneChangedLineDiffsOnlyThatLine) {
    std::string before;
    std::string after;
    for (int k = 0; k < 3000; ++k) {
        if (k > 0) {
            before += '\n';
            after += '\n';
        }
        const std::string line = "line " + std::to_string(k);
        before += line;
        after += k == 1500 ? std::string("changed") : line;
    }
    const auto diff = diffLines(before, after);
    ASSERT_EQ(diff.size(), 3001u);
    std::size_t removed = 0;
    std::size_t added = 0;
    for (const auto& line : diff) {
        if (line.kind == DiffKind::Removed) ++removed;
        if (line.kind == DiffKind::Added) ++added;
    }
    EXPECT_EQ(removed, 1u);
    EXPECT_EQ(added, 1u);
    EXPECT_EQ(diff[1500], (DiffLine{DiffKind::Removed, "line 1500"}));
    EXPECT_EQ(diff[1501], (DiffLine{DiffKind::Added, "changed"}));
    EXPECT_EQ(diff.front(), (DiffLine{DiffKind::Same, "line 0"}));
    EXPECT_EQ(diff.back(), (DiffLine{DiffKind::Same, "line 2999"}));
}

TEST(LineDiffTest, PrefixAndSuffixTrimKeepsChangesInPlace) {
    auto diff = diffLines("a\nb\nc\nd", "a\nx\ny\nd");
    ASSERT_EQ(diff.size(), 6u);
    EXPECT_EQ(diff[0], (DiffLine{DiffKind::Same, "a"}));
    EXPECT_EQ(diff[1], (DiffLine{DiffKind::Removed, "b"}));
    EXPECT_EQ(diff[2], (DiffLine{DiffKind::Removed, "c"}));
    EXPECT_EQ(diff[3], (DiffLine{DiffKind::Added, "x"}));
    EXPECT_EQ(diff[4], (DiffLine{DiffKind::Added, "y"}));
    EXPECT_EQ(diff[5], (DiffLine{DiffKind::Same, "d"}));
}
