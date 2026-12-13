#include <gtest/gtest.h>

#include <string>

#include "bnote/editor/editor.h"
#include "bnote/text/utf8.h"

namespace {

using bnote::Editor;
using bnote::KeyEvent;
using bnote::KeyType;

void press(Editor& editor, KeyType type, char32_t ch = U'\0') {
    editor.handle(KeyEvent{type, ch});
}

void typeText(Editor& editor, const std::string& text) {
    for (char32_t cp : bnote::toCodePoints(text)) {
        press(editor, KeyType::Char, cp);
    }
}

} // namespace

TEST(EditorWrapTest, WrappingIsOnByDefault) {
    Editor editor;

    EXPECT_TRUE(editor.wrapping());
}

TEST(EditorWrapTest, ControlWTogglesWrapping) {
    Editor editor;
    press(editor, KeyType::ToggleWrap);
    EXPECT_FALSE(editor.wrapping());

    press(editor, KeyType::ToggleWrap);
    EXPECT_TRUE(editor.wrapping());
}

TEST(EditorWrapTest, LongLineIsWrappedToViewWidth) {
    Editor editor;
    editor.setViewSize(10, 5);
    typeText(editor, "abcdefghij");

    EXPECT_EQ(editor.layout().rows().size(), 2u);
}

TEST(EditorWrapTest, UpAndDownMoveByWrappedRows) {
    Editor editor;
    editor.setViewSize(10, 5);
    typeText(editor, "abcdefghij"); // cursor on the second screen row of the line

    press(editor, KeyType::Up);
    EXPECT_EQ(editor.buffer().row(), 0u);
    EXPECT_EQ(editor.buffer().col(), 4u);
    EXPECT_EQ(editor.layout().cursor().visualRow, 0u);

    press(editor, KeyType::Down);
    EXPECT_EQ(editor.buffer().row(), 0u);
    EXPECT_EQ(editor.buffer().col(), 9u);
    EXPECT_EQ(editor.layout().cursor().visualRow, 1u);
}

TEST(EditorWrapTest, UpAndDownStopAtTopAndBottomOfWrappedText) {
    Editor editor;
    editor.setViewSize(10, 5);
    typeText(editor, "abcdefghij");

    press(editor, KeyType::Down);
    EXPECT_EQ(editor.buffer().col(), 10u);

    press(editor, KeyType::Up);
    press(editor, KeyType::Up);
    EXPECT_EQ(editor.buffer().row(), 0u);
    EXPECT_EQ(editor.buffer().col(), 4u);
}

TEST(EditorWrapTest, WithoutWrappingUpAndDownMoveByLines) {
    Editor editor;
    editor.setViewSize(10, 5);
    typeText(editor, "abcdefghij");
    press(editor, KeyType::Enter);
    typeText(editor, "xy");
    press(editor, KeyType::ToggleWrap);

    press(editor, KeyType::Up);

    EXPECT_EQ(editor.buffer().row(), 0u);
    EXPECT_EQ(editor.buffer().col(), 2u);
}

TEST(EditorWrapTest, TurningWrapOffScrollsSidewaysToCursor) {
    Editor editor;
    editor.setViewSize(10, 5);
    typeText(editor, "abcdefghij"); // cursor at column 10

    press(editor, KeyType::ToggleWrap);

    EXPECT_EQ(editor.layout().rows().size(), 1u);
    EXPECT_EQ(editor.viewport().left(), 6u); // cells 6-10 are the last five visible
}

TEST(EditorWrapTest, LeftArrowScrollsBackWhenCursorLeavesLeftEdge) {
    Editor editor;
    editor.setViewSize(10, 5);
    typeText(editor, "abcdefghij");
    press(editor, KeyType::ToggleWrap);
    ASSERT_EQ(editor.viewport().left(), 6u);

    for (int i = 0; i < 6; ++i) {
        press(editor, KeyType::Left);
    }

    EXPECT_EQ(editor.buffer().col(), 4u);
    EXPECT_EQ(editor.viewport().left(), 4u);
}

TEST(EditorWrapTest, TurningWrapBackOnResetsHorizontalScroll) {
    Editor editor;
    editor.setViewSize(10, 5);
    typeText(editor, "abcdefghij");
    press(editor, KeyType::ToggleWrap);
    ASSERT_EQ(editor.viewport().left(), 6u);

    press(editor, KeyType::ToggleWrap);

    EXPECT_EQ(editor.viewport().left(), 0u);
    EXPECT_EQ(editor.layout().rows().size(), 2u);
}
