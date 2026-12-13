#include "bnote/history/line_diff.h"

#include <gtest/gtest.h>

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
