#include <gtest/gtest.h>

#include "bnote/editor/editor.h"

namespace {

using bnote::Editor;
using bnote::KeyEvent;
using bnote::KeyType;

void press(Editor& editor, KeyType type, char32_t ch = U'\0') {
    editor.handle(KeyEvent{type, ch});
}

// Types `lines` lines of text, pressing Enter between them. The cursor ends on the last line.
void typeLines(Editor& editor, int lines) {
    for (int i = 0; i < lines; ++i) {
        if (i > 0) {
            press(editor, KeyType::Enter);
        }
        press(editor, KeyType::Char, 'x');
    }
}

} // namespace

TEST(EditorScrollingTest, ViewportStartsAtTopOfDocument) {
    Editor editor;
    editor.setViewSize(3, 80);

    EXPECT_EQ(editor.viewport().top(), 0u);
}

TEST(EditorScrollingTest, TypingPastWindowHeightScrollsToKeepCursorVisible) {
    Editor editor;
    editor.setViewSize(3, 80);
    typeLines(editor, 5); // cursor on row 4

    EXPECT_EQ(editor.viewport().top(), 2u);
    EXPECT_EQ(editor.viewport().height(), 3u);
}

TEST(EditorScrollingTest, ArrowUpScrollsBackWhenCursorLeavesTopOfWindow) {
    Editor editor;
    editor.setViewSize(3, 80);
    typeLines(editor, 5);
    ASSERT_EQ(editor.viewport().top(), 2u);

    press(editor, KeyType::Up);
    press(editor, KeyType::Up);
    press(editor, KeyType::Up); // cursor on row 1

    EXPECT_EQ(editor.buffer().row(), 1u);
    EXPECT_EQ(editor.viewport().top(), 1u);
}

TEST(EditorScrollingTest, ShrinkingWindowKeepsCursorVisible) {
    Editor editor;
    editor.setViewSize(10, 80);
    typeLines(editor, 5); // cursor on row 4
    ASSERT_EQ(editor.viewport().top(), 0u);

    editor.setViewSize(2, 80);

    EXPECT_EQ(editor.viewport().top(), 3u);
}

TEST(EditorScrollingTest, DocumentShorterThanWindowNeverScrolls) {
    Editor editor;
    editor.setViewSize(10, 80);
    typeLines(editor, 3);

    EXPECT_EQ(editor.viewport().top(), 0u);
}
