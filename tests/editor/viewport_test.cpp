#include <gtest/gtest.h>

#include <cstddef>

#include "bnote/editor/text_buffer.h"
#include "bnote/editor/viewport.h"

namespace {

using bnote::TextBuffer;
using bnote::Viewport;

// Builds a buffer with `lines` empty lines and moves the cursor to `row`.
TextBuffer bufferWithCursorAt(std::size_t lines, std::size_t row) {
    TextBuffer buffer;
    for (std::size_t i = 1; i < lines; ++i) {
        buffer.newline();
    }
    while (buffer.row() > row) {
        buffer.moveUp();
    }
    return buffer;
}

} // namespace

TEST(ViewportTest, StartsAtTopOfDocumentWithGivenHeight) {
    Viewport viewport(10);

    EXPECT_EQ(viewport.top(), 0u);
    EXPECT_EQ(viewport.height(), 10u);
}

TEST(ViewportTest, CursorInsideWindowDoesNotScroll) {
    Viewport viewport(3);
    viewport.scrollToCursor(bufferWithCursorAt(10, 2));

    EXPECT_EQ(viewport.top(), 0u);
}

TEST(ViewportTest, CursorJustBelowWindowScrollsDownByOneLine) {
    Viewport viewport(3);
    viewport.scrollToCursor(bufferWithCursorAt(10, 3));

    EXPECT_EQ(viewport.top(), 1u);
}

TEST(ViewportTest, CursorFarBelowWindowLandsOnLastVisibleRow) {
    Viewport viewport(3);
    viewport.scrollToCursor(bufferWithCursorAt(10, 7));

    EXPECT_EQ(viewport.top(), 5u);
}

TEST(ViewportTest, CursorAboveWindowScrollsUpToShowIt) {
    Viewport viewport(3);
    viewport.scrollToCursor(bufferWithCursorAt(10, 9)); // top becomes 7
    ASSERT_EQ(viewport.top(), 7u);

    viewport.scrollToCursor(bufferWithCursorAt(10, 4));

    EXPECT_EQ(viewport.top(), 4u);
}

TEST(ViewportTest, ZeroHeightIsTreatedAsOneLine) {
    Viewport viewport(0);
    EXPECT_EQ(viewport.height(), 1u);

    viewport.setHeight(0);
    EXPECT_EQ(viewport.height(), 1u);
}

TEST(ViewportTest, ShrinkingHeightAndRescrollingKeepsCursorVisible) {
    Viewport viewport(10);
    viewport.scrollToCursor(bufferWithCursorAt(10, 4));
    ASSERT_EQ(viewport.top(), 0u);

    viewport.setHeight(2);
    viewport.scrollToCursor(bufferWithCursorAt(10, 4));

    EXPECT_EQ(viewport.top(), 3u);
}
