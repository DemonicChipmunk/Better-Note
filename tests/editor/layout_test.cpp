#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "bnote/editor/layout.h"
#include "bnote/editor/text_buffer.h"

namespace {

using bnote::BufferPosition;
using bnote::CursorPosition;
using bnote::Layout;
using bnote::TextBuffer;

// One line of ASCII text, with the cursor moved to `cursorCol`.
TextBuffer singleLine(const std::string& text, std::size_t cursorCol) {
    TextBuffer buffer;
    for (char c : text) {
        buffer.insert(static_cast<char32_t>(c));
    }
    buffer.moveTo(0, cursorCol);
    return buffer;
}

std::vector<std::string> rowTexts(const Layout& layout) {
    std::vector<std::string> texts;
    for (const auto& row : layout.rows()) {
        texts.push_back(row.text);
    }
    return texts;
}

} // namespace

TEST(LayoutTest, WithoutWrappingEachLineIsOneRowEvenWhenWiderThanWidth) {
    const Layout layout(singleLine("abcdefg", 0), 3, false);

    EXPECT_EQ(rowTexts(layout), std::vector<std::string>{"abcdefg"});
}

TEST(LayoutTest, WrappingSplitsLongLineIntoRowsOfWidth) {
    const Layout layout(singleLine("abcdefg", 0), 3, true);

    EXPECT_EQ(rowTexts(layout), (std::vector<std::string>{"abc", "def", "g"}));
    EXPECT_EQ(layout.rows()[1].bufferRow, 0u);
    EXPECT_EQ(layout.rows()[1].startCol, 3u);
    EXPECT_EQ(layout.rows()[2].startCol, 6u);
}

TEST(LayoutTest, WideCharacterMovesToNextRowWhenItDoesNotFit) {
    TextBuffer buffer;
    buffer.insert(U'a');
    buffer.insert(U'b');
    buffer.insert(U'中'); // two cells wide; only one cell left on the first row

    const Layout layout(buffer, 3, true);

    EXPECT_EQ(rowTexts(layout), (std::vector<std::string>{"ab", "\xE4\xB8\xAD"}));
}

TEST(LayoutTest, EmptyLinesAreOneRowEach) {
    TextBuffer buffer;
    buffer.newline();
    const Layout layout(buffer, 3, true);

    EXPECT_EQ(rowTexts(layout), (std::vector<std::string>{"", ""}));
    EXPECT_EQ(layout.rows()[1].bufferRow, 1u);
}

TEST(LayoutTest, CursorOnWrappedRowIsReportedWithColumnWithinRow) {
    const Layout layout(singleLine("abcdefg", 4), 3, true);

    EXPECT_EQ(layout.cursor().visualRow, 1u);
    EXPECT_EQ(layout.cursor().column, 1u);
}

TEST(LayoutTest, CursorAtWrapBoundaryBelongsToNextRow) {
    const Layout layout(singleLine("abcdefg", 3), 3, true);

    EXPECT_EQ(layout.cursor().visualRow, 1u);
    EXPECT_EQ(layout.cursor().column, 0u);
}

TEST(LayoutTest, CursorAtEndOfFullRowStaysInsideTheWidth) {
    const Layout layout(singleLine("abc", 3), 3, true);

    EXPECT_EQ(layout.cursor().visualRow, 0u);
    EXPECT_EQ(layout.cursor().column, 2u);
}

TEST(LayoutTest, CursorWithoutWrappingUsesWholeLineColumn) {
    const Layout layout(singleLine("abcdefg", 5), 3, false);

    EXPECT_EQ(layout.cursor().visualRow, 0u);
    EXPECT_EQ(layout.cursor().column, 5u);
}

TEST(LayoutTest, CursorOnLaterLineFollowsEarlierWrappedRows) {
    TextBuffer buffer = singleLine("abcdefg", 7);
    buffer.newline();
    buffer.insert(U'x');

    const Layout layout(buffer, 3, true);

    EXPECT_EQ(layout.cursor().visualRow, 3u); // "abc", "def", "g", then "x"
    EXPECT_EQ(layout.cursor().column, 1u);
}

TEST(LayoutTest, PositionAtMovesWithinWrappedLine) {
    const Layout layout(singleLine("abcdefg", 0), 3, true);

    EXPECT_EQ(layout.positionAt(1, 1), (BufferPosition{0, 4}));
}

TEST(LayoutTest, PositionAtEndOfContinuedRowStaysOnItsLastCharacter) {
    const Layout layout(singleLine("abcdefg", 0), 3, true);

    EXPECT_EQ(layout.positionAt(0, 3), (BufferPosition{0, 2}));
}

TEST(LayoutTest, PositionAtEndOfLastRowIsEndOfLine) {
    const Layout layout(singleLine("abcdefg", 0), 3, true);

    EXPECT_EQ(layout.positionAt(2, 5), (BufferPosition{0, 7}));
}

TEST(LayoutTest, PositionAtBeyondLastRowClampsToIt) {
    const Layout layout(singleLine("abcdefg", 0), 3, true);

    EXPECT_EQ(layout.positionAt(99, 0), (BufferPosition{0, 6}));
}

TEST(LayoutTest, PositionAtWithoutWrappingUsesCellColumn) {
    const Layout layout(singleLine("abcdefg", 0), 3, false);

    EXPECT_EQ(layout.positionAt(0, 2), (BufferPosition{0, 2}));
}
