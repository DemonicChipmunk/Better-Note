#include <gtest/gtest.h>

#include <string>
#include <vector>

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

TEST(EditorTest, StartsRunningWithEmptyBuffer) {
    Editor editor;

    EXPECT_TRUE(editor.running());
    EXPECT_EQ(editor.buffer().lines(), std::vector<std::string>{""});
}

TEST(EditorTest, TypedCharactersAppearInBuffer) {
    Editor editor;
    typeText(editor, "hello");

    EXPECT_EQ(editor.buffer().lines(), std::vector<std::string>{"hello"});
    EXPECT_EQ(editor.buffer().col(), 5u);
}

TEST(EditorTest, EnterStartsNewLine) {
    Editor editor;
    typeText(editor, "ab");
    press(editor, KeyType::Enter);
    typeText(editor, "cd");

    EXPECT_EQ(editor.buffer().lines(), (std::vector<std::string>{"ab", "cd"}));
}

TEST(EditorTest, BackspaceDeletesPreviousCharacter) {
    Editor editor;
    typeText(editor, "abc");
    press(editor, KeyType::Backspace);

    EXPECT_EQ(editor.buffer().lines(), std::vector<std::string>{"ab"});
}

TEST(EditorTest, ArrowKeysMoveCursorWithoutChangingText) {
    Editor editor;
    typeText(editor, "abc");
    press(editor, KeyType::Left);
    EXPECT_EQ(editor.buffer().col(), 2u);

    press(editor, KeyType::Left);
    press(editor, KeyType::Left);
    EXPECT_EQ(editor.buffer().col(), 0u);

    press(editor, KeyType::Right);
    EXPECT_EQ(editor.buffer().col(), 1u);

    EXPECT_EQ(editor.buffer().lines(), std::vector<std::string>{"abc"});
}

TEST(EditorTest, UpAndDownArrowsMoveBetweenLines) {
    Editor editor;
    typeText(editor, "one");
    press(editor, KeyType::Enter);
    typeText(editor, "two");

    press(editor, KeyType::Up);
    EXPECT_EQ(editor.buffer().row(), 0u);

    press(editor, KeyType::Down);
    EXPECT_EQ(editor.buffer().row(), 1u);
}

TEST(EditorTest, TypingAfterMovingInsertsAtCursor) {
    Editor editor;
    typeText(editor, "ac");
    press(editor, KeyType::Left);
    typeText(editor, "b");

    EXPECT_EQ(editor.buffer().lines(), std::vector<std::string>{"abc"});
}

TEST(EditorTest, TypedUtf8CharactersAreInsertedAndCursorStepsOverThem) {
    Editor editor;
    press(editor, KeyType::Char, U'é');
    press(editor, KeyType::Char, U'\U0001F600');
    press(editor, KeyType::Left);

    EXPECT_EQ(editor.buffer().lines(), std::vector<std::string>{"\xC3\xA9\xF0\x9F\x98\x80"});
    EXPECT_EQ(editor.buffer().col(), 1u);
}

TEST(EditorTest, QuitStopsEditor) {
    Editor editor;
    press(editor, KeyType::Quit);

    EXPECT_FALSE(editor.running());
}

TEST(EditorTest, UnknownKeysAreIgnored) {
    Editor editor;
    typeText(editor, "a");
    press(editor, KeyType::Unknown);

    EXPECT_EQ(editor.buffer().lines(), std::vector<std::string>{"a"});
    EXPECT_TRUE(editor.running());
}

TEST(EditorTest, TextJoinsLinesWithNewline) {
    Editor editor;
    typeText(editor, "ab");
    press(editor, KeyType::Enter);
    press(editor, KeyType::Enter);
    typeText(editor, "c");

    EXPECT_EQ(editor.text(), "ab\n\nc");
}

TEST(EditorTest, TextOfEmptyDocumentIsEmpty) {
    Editor editor;
    EXPECT_EQ(editor.text(), "");
}

TEST(EditorTest, SetTextReplacesDocumentAndPutsCursorAtEnd) {
    Editor editor;
    typeText(editor, "old");
    editor.setText("x\nh\xC3\xA9llo\n");

    EXPECT_EQ(editor.text(), "x\nh\xC3\xA9llo\n");
    ASSERT_EQ(editor.buffer().lines().size(), 3u);
    EXPECT_EQ(editor.buffer().row(), 2u);
    EXPECT_EQ(editor.buffer().col(), 0u);

    editor.setText("ab\ncd");
    EXPECT_EQ(editor.buffer().row(), 1u);
    EXPECT_EQ(editor.buffer().col(), 2u);
}

TEST(EditorTest, SetTextScrollsCursorIntoView) {
    Editor editor;
    editor.setViewSize(2, 80);
    editor.setText("1\n2\n3\n4\n5");

    EXPECT_EQ(editor.viewport().top(), 3u);
}

TEST(EditorTest, ShiftLeftSelectsBackwardsAndSelectedTextReturnsIt) {
    Editor editor;
    editor.setText("abc");
    press(editor, KeyType::ShiftLeft);
    press(editor, KeyType::ShiftLeft);
    EXPECT_TRUE(editor.hasSelection());
    EXPECT_EQ(editor.selectedText(), "bc");
}

TEST(EditorTest, SelectionRangeIsOrderedEvenWhenSelectedBackwards) {
    Editor editor;
    editor.setText("abc");
    press(editor, KeyType::ShiftLeft);
    press(editor, KeyType::ShiftLeft);
    const auto range = editor.selectionRange();
    ASSERT_TRUE(range.has_value());
    EXPECT_EQ(range->start.col, 1u);
    EXPECT_EQ(range->end.col, 3u);
}

TEST(EditorTest, SelectionRangeIsEmptyWithoutSelection) {
    Editor editor;
    editor.setText("abc");
    EXPECT_FALSE(editor.selectionRange().has_value());
}

TEST(EditorTest, HomeAndEndMoveToTheEdgesOfTheLine) {
    Editor editor;
    editor.setText("abc");
    press(editor, KeyType::Home);
    press(editor, KeyType::Char, U'X');
    EXPECT_EQ(editor.text(), "Xabc");
    press(editor, KeyType::End);
    press(editor, KeyType::Char, U'Y');
    EXPECT_EQ(editor.text(), "XabcY");
}

TEST(EditorTest, ShiftHomeSelectsBackToTheLineStart) {
    Editor editor;
    editor.setText("abc");
    press(editor, KeyType::ShiftLeft);
    press(editor, KeyType::ShiftHome);
    EXPECT_EQ(editor.selectedText(), "abc");
}

TEST(EditorTest, CtrlRightMovesToTheStartOfTheNextWord) {
    Editor editor;
    editor.setText("foo bar baz");
    press(editor, KeyType::Home);
    press(editor, KeyType::WordRight);
    press(editor, KeyType::Char, U'X');
    EXPECT_EQ(editor.text(), "foo Xbar baz");
}

TEST(EditorTest, CtrlLeftMovesToTheStartOfThePreviousWord) {
    Editor editor;
    editor.setText("foo bar");
    press(editor, KeyType::WordLeft);
    press(editor, KeyType::Char, U'X');
    EXPECT_EQ(editor.text(), "foo Xbar");
}

TEST(EditorTest, CtrlLeftAtLineStartMovesToTheEndOfThePreviousLine) {
    Editor editor;
    editor.setText("ab\ncd");
    press(editor, KeyType::WordLeft);
    press(editor, KeyType::WordLeft);
    press(editor, KeyType::Char, U'X');
    EXPECT_EQ(editor.text(), "abX\ncd");
}

TEST(EditorTest, CtrlShiftRightSelectsByWord) {
    Editor editor;
    editor.setText("foo bar");
    press(editor, KeyType::Home);
    press(editor, KeyType::ShiftWordRight);
    EXPECT_EQ(editor.selectedText(), "foo ");
}

TEST(EditorTest, TabInsertsSpacesToTheNextTabStop) {
    Editor editor;
    editor.setText("ab");
    press(editor, KeyType::Tab);
    EXPECT_EQ(editor.text(), "ab  ");
}

TEST(EditorTest, TabAtLineStartIndentsByFourSpaces) {
    Editor editor;
    editor.setText("x");
    press(editor, KeyType::Home);
    press(editor, KeyType::Tab);
    EXPECT_EQ(editor.text(), "    x");
}

TEST(EditorTest, TabIndentsEverySelectedLineAndShiftTabOutdentsThem) {
    Editor editor;
    editor.setText("a\nb\nc");
    press(editor, KeyType::ShiftUp);
    press(editor, KeyType::ShiftUp);
    press(editor, KeyType::Tab);
    EXPECT_EQ(editor.text(), "    a\n    b\n    c");
    press(editor, KeyType::BackTab);
    EXPECT_EQ(editor.text(), "a\nb\nc");
}

TEST(EditorTest, ShiftTabRemovesUpToFourLeadingSpaces) {
    Editor editor;
    editor.setText("  x");
    press(editor, KeyType::Home);
    press(editor, KeyType::BackTab);
    EXPECT_EQ(editor.text(), "x");
}

TEST(EditorTest, TypingReplacesTheSelection) {
    Editor editor;
    editor.setText("abc");
    press(editor, KeyType::ShiftLeft);
    press(editor, KeyType::ShiftLeft);
    press(editor, KeyType::Char, U'X');
    EXPECT_EQ(editor.text(), "aX");
    EXPECT_FALSE(editor.hasSelection());
}

TEST(EditorTest, BackspaceDeletesOnlyTheSelection) {
    Editor editor;
    editor.setText("abc");
    press(editor, KeyType::ShiftLeft);
    press(editor, KeyType::Backspace);
    EXPECT_EQ(editor.text(), "ab");
    press(editor, KeyType::Backspace);
    EXPECT_EQ(editor.text(), "a");
}

TEST(EditorTest, PlainArrowAndEscapeClearTheSelection) {
    Editor editor;
    editor.setText("abc");
    press(editor, KeyType::ShiftLeft);
    press(editor, KeyType::Left);
    EXPECT_FALSE(editor.hasSelection());

    press(editor, KeyType::ShiftLeft);
    press(editor, KeyType::Escape);
    EXPECT_FALSE(editor.hasSelection());
    EXPECT_EQ(editor.text(), "abc");
}

TEST(EditorTest, SelectionAcrossLinesCopiesTheNewline) {
    Editor editor;
    editor.setText("ab\ncd");
    press(editor, KeyType::ShiftUp);
    EXPECT_EQ(editor.selectedText(), "\ncd");
}

TEST(EditorTest, SelectMatchSelectsTheFirstMatchAfterTheCursor) {
    Editor editor;
    editor.setText("cat dog cat");
    editor.buffer();  // cursor is at the end
    press(editor, KeyType::Left, U'\0');
    while (editor.buffer().col() > 0) press(editor, KeyType::Left);
    EXPECT_EQ(editor.selectMatch("cat", true), Editor::FindResult::Found);
    EXPECT_EQ(editor.selectedText(), "cat");
    EXPECT_EQ(editor.buffer().col(), 3u);
}

TEST(EditorTest, SelectMatchWithSkipCurrentMovesOnToTheNextMatch) {
    Editor editor;
    editor.setText("cat dog cat");
    while (editor.buffer().col() > 0) press(editor, KeyType::Left);
    ASSERT_EQ(editor.selectMatch("cat", true), Editor::FindResult::Found);
    EXPECT_EQ(editor.selectMatch("cat", true), Editor::FindResult::Found);
    EXPECT_EQ(editor.buffer().col(), 11u);
}

TEST(EditorTest, SelectMatchWrapsToTheTopAndSaysSo) {
    Editor editor;
    editor.setText("cat dog");
    EXPECT_EQ(editor.selectMatch("cat", true), Editor::FindResult::Wrapped);
    EXPECT_EQ(editor.selectedText(), "cat");
}

TEST(EditorTest, SelectMatchFindsAcrossLinesOnlyWithinEachLine) {
    Editor editor;
    editor.setText("ab\ncd");
    EXPECT_EQ(editor.selectMatch("bc", true), Editor::FindResult::NotFound);
    EXPECT_FALSE(editor.hasSelection());
}

TEST(EditorTest, SelectMatchReportsNoMatchAndEmptyQuery) {
    Editor editor;
    editor.setText("hello");
    EXPECT_EQ(editor.selectMatch("xyz", true), Editor::FindResult::NotFound);
    EXPECT_EQ(editor.selectMatch("", true), Editor::FindResult::NotFound);
}

TEST(EditorTest, SelectMatchCountsCharactersNotBytes) {
    Editor editor;
    editor.setText("héllo wörld");
    EXPECT_EQ(editor.selectMatch("wörld", true), Editor::FindResult::Wrapped);
    EXPECT_EQ(editor.buffer().col(), 11u);
    EXPECT_EQ(editor.selectedText(), "wörld");
}
