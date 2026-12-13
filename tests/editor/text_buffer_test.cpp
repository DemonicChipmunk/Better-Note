#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "bnote/editor/text_buffer.h"

namespace {

using bnote::TextBuffer;

void typeText(TextBuffer& buffer, const std::string& text) {
    for (char c : text) {
        buffer.insert(c);
    }
}

} // namespace

TEST(TextBufferTest, StartsWithOneEmptyLineAndCursorAtOrigin) {
    TextBuffer buffer;

    EXPECT_EQ(buffer.lines(), std::vector<std::string>{""});
    EXPECT_EQ(buffer.row(), 0u);
    EXPECT_EQ(buffer.col(), 0u);
}

TEST(TextBufferTest, InsertAddsCharactersAtCursorAndAdvancesIt) {
    TextBuffer buffer;
    typeText(buffer, "hi");

    EXPECT_EQ(buffer.lines(), std::vector<std::string>{"hi"});
    EXPECT_EQ(buffer.col(), 2u);
}

TEST(TextBufferTest, InsertInMiddleOfLineShiftsTextAfterCursor) {
    TextBuffer buffer;
    typeText(buffer, "abc");
    buffer.moveLeft();
    buffer.insert('X');

    EXPECT_EQ(buffer.lines(), std::vector<std::string>{"abXc"});
    EXPECT_EQ(buffer.col(), 3u);
}

TEST(TextBufferTest, NewlineSplitsLineAtCursor) {
    TextBuffer buffer;
    typeText(buffer, "ab");
    buffer.moveLeft();
    buffer.newline();

    EXPECT_EQ(buffer.lines(), (std::vector<std::string>{"a", "b"}));
    EXPECT_EQ(buffer.row(), 1u);
    EXPECT_EQ(buffer.col(), 0u);
}

TEST(TextBufferTest, BackspaceDeletesCharacterBeforeCursor) {
    TextBuffer buffer;
    typeText(buffer, "abc");
    buffer.backspace();

    EXPECT_EQ(buffer.lines(), std::vector<std::string>{"ab"});
    EXPECT_EQ(buffer.col(), 2u);
}

TEST(TextBufferTest, BackspaceAtStartOfLineJoinsWithPreviousLine) {
    TextBuffer buffer;
    typeText(buffer, "ab");
    buffer.newline();
    typeText(buffer, "cd");
    buffer.moveLeft();
    buffer.moveLeft();
    buffer.backspace();

    EXPECT_EQ(buffer.lines(), std::vector<std::string>{"abcd"});
    EXPECT_EQ(buffer.row(), 0u);
    EXPECT_EQ(buffer.col(), 2u);
}

TEST(TextBufferTest, BackspaceAtStartOfFirstLineDoesNothing) {
    TextBuffer buffer;
    typeText(buffer, "ab");
    buffer.moveLeft();
    buffer.moveLeft();
    buffer.backspace();

    EXPECT_EQ(buffer.lines(), std::vector<std::string>{"ab"});
    EXPECT_EQ(buffer.col(), 0u);
}

TEST(TextBufferTest, MoveLeftAtStartOfLineWrapsToEndOfPreviousLine) {
    TextBuffer buffer;
    typeText(buffer, "ab");
    buffer.newline();
    buffer.moveLeft();

    EXPECT_EQ(buffer.row(), 0u);
    EXPECT_EQ(buffer.col(), 2u);
}

TEST(TextBufferTest, MoveLeftAtStartOfBufferDoesNothing) {
    TextBuffer buffer;
    typeText(buffer, "ab");
    buffer.moveLeft();
    buffer.moveLeft();
    buffer.moveLeft();

    EXPECT_EQ(buffer.row(), 0u);
    EXPECT_EQ(buffer.col(), 0u);
}

TEST(TextBufferTest, MoveRightAtEndOfLineWrapsToStartOfNextLine) {
    TextBuffer buffer;
    typeText(buffer, "ab");
    buffer.newline();
    typeText(buffer, "cd");
    buffer.moveUp();
    buffer.moveRight();

    EXPECT_EQ(buffer.row(), 1u);
    EXPECT_EQ(buffer.col(), 0u);
}

TEST(TextBufferTest, MoveRightAtEndOfBufferDoesNothing) {
    TextBuffer buffer;
    typeText(buffer, "ab");
    buffer.moveRight();

    EXPECT_EQ(buffer.row(), 0u);
    EXPECT_EQ(buffer.col(), 2u);
}

TEST(TextBufferTest, MoveUpClampsColumnToShorterLine) {
    TextBuffer buffer;
    typeText(buffer, "ab");
    buffer.newline();
    typeText(buffer, "long line");
    buffer.moveUp();

    EXPECT_EQ(buffer.row(), 0u);
    EXPECT_EQ(buffer.col(), 2u);
}

TEST(TextBufferTest, MoveDownClampsColumnToShorterLine) {
    TextBuffer buffer;
    typeText(buffer, "long line");
    buffer.newline();
    typeText(buffer, "ab");
    buffer.moveUp();
    for (int i = 0; i < 7; ++i) {
        buffer.moveRight(); // column 2 -> 9, the end of "long line"
    }
    ASSERT_EQ(buffer.col(), 9u);

    buffer.moveDown();

    EXPECT_EQ(buffer.row(), 1u);
    EXPECT_EQ(buffer.col(), 2u);
}

TEST(TextBufferTest, MoveUpOnFirstLineAndDownOnLastLineDoNothing) {
    TextBuffer buffer;
    typeText(buffer, "ab");
    buffer.moveUp();

    EXPECT_EQ(buffer.row(), 0u);
    EXPECT_EQ(buffer.col(), 2u);

    buffer.moveDown();

    EXPECT_EQ(buffer.row(), 0u);
    EXPECT_EQ(buffer.col(), 2u);
}
