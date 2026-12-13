#include <gtest/gtest.h>

#include "bnote/editor/viewport.h"

using bnote::Viewport;

TEST(ViewportTest, StartsAtTopLeftWithGivenSize) {
    Viewport viewport(10, 40);

    EXPECT_EQ(viewport.top(), 0u);
    EXPECT_EQ(viewport.left(), 0u);
    EXPECT_EQ(viewport.height(), 10u);
    EXPECT_EQ(viewport.width(), 40u);
}

TEST(ViewportTest, PositionInsideWindowDoesNotScroll) {
    Viewport viewport(3, 10);
    viewport.scrollTo(2, 5);

    EXPECT_EQ(viewport.top(), 0u);
    EXPECT_EQ(viewport.left(), 0u);
}

TEST(ViewportTest, RowJustBelowWindowScrollsDownByOneRow) {
    Viewport viewport(3, 10);
    viewport.scrollTo(3, 0);

    EXPECT_EQ(viewport.top(), 1u);
}

TEST(ViewportTest, RowFarBelowWindowLandsOnLastVisibleRow) {
    Viewport viewport(3, 10);
    viewport.scrollTo(7, 0);

    EXPECT_EQ(viewport.top(), 5u);
}

TEST(ViewportTest, RowAboveWindowScrollsUpToShowIt) {
    Viewport viewport(3, 10);
    viewport.scrollTo(9, 0);
    ASSERT_EQ(viewport.top(), 7u);

    viewport.scrollTo(4, 0);

    EXPECT_EQ(viewport.top(), 4u);
}

TEST(ViewportTest, ColumnJustBeyondRightEdgeScrollsRightByOneCell) {
    Viewport viewport(3, 5);
    viewport.scrollTo(0, 5);

    EXPECT_EQ(viewport.left(), 1u);
}

TEST(ViewportTest, ColumnLeftOfWindowScrollsLeftToShowIt) {
    Viewport viewport(3, 5);
    viewport.scrollTo(0, 9);
    ASSERT_EQ(viewport.left(), 5u);

    viewport.scrollTo(0, 2);

    EXPECT_EQ(viewport.left(), 2u);
}

TEST(ViewportTest, ZeroSizeIsTreatedAsOneCell) {
    Viewport viewport(0, 0);

    EXPECT_EQ(viewport.height(), 1u);
    EXPECT_EQ(viewport.width(), 1u);

    viewport.setSize(0, 0);
    EXPECT_EQ(viewport.height(), 1u);
    EXPECT_EQ(viewport.width(), 1u);
}

TEST(ViewportTest, ShrinkingHeightAndRescrollingKeepsRowVisible) {
    Viewport viewport(10, 10);
    viewport.scrollTo(4, 0);
    ASSERT_EQ(viewport.top(), 0u);

    viewport.setSize(2, 10);
    viewport.scrollTo(4, 0);

    EXPECT_EQ(viewport.top(), 3u);
}
