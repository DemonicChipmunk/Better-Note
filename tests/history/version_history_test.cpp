#include "bnote/history/version_history.h"

#include <gtest/gtest.h>

using namespace bnote;

TEST(VersionHistoryTest, RecordAppendsInOrder) {
    VersionHistory h;
    h.record("a", 1);
    h.record("b", 2);
    EXPECT_EQ(h.size(), 2u);
    EXPECT_EQ(h.at(1).text, "b");
}

TEST(VersionHistoryTest, ChangesInShowsDiffAgainstPreviousVersion) {
    VersionHistory h;
    h.record("a\nb", 1);
    h.record("a\nc", 2);
    auto changes = h.changesIn(1);
    EXPECT_EQ(changes.back(), (DiffLine{DiffKind::Added, "c"}));
}

TEST(VersionHistoryTest, ChangesInFirstVersionIsAllAdded) {
    VersionHistory h;
    h.record("a\nb", 1);
    auto changes = h.changesIn(0);
    ASSERT_FALSE(changes.empty());
    for (const auto& line : changes) EXPECT_EQ(line.kind, DiffKind::Added);
}

TEST(VersionHistoryTest, RevertAddsNewVersionAndKeepsOldOnes) {
    VersionHistory h;
    h.record("one", 1);
    h.record("two", 2);
    h.revertTo(0, 3);
    EXPECT_EQ(h.size(), 3u);
    EXPECT_EQ(h.at(0).text, "one");
    EXPECT_EQ(h.at(2).text, "one");
    EXPECT_EQ(h.at(2).unixSeconds, 3);
}
