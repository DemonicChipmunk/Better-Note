#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "bnote/editor/editor.h"
#include "bnote/text/utf8.h"
#include "../support/ranges.h"

namespace {

using bnote::Editor;
using bnote::KeyEvent;
using bnote::KeyType;
using namespace bnote;  // the color constants: kRed, kGreen, ...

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

// ---- highlights ----

namespace {

using bnote_test::Marked;
using bnote_test::mark;

void pressTimes(Editor& editor, KeyType type, int times) {
    for (int i = 0; i < times; ++i) press(editor, type);
}

// On the cursor's line, highlights characters [from, to) with F4 and leaves the cursor at `to`
// with nothing selected.
void markOnLine(Editor& editor, int from, int to) {
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::Right, from);
    pressTimes(editor, KeyType::ShiftRight, to - from);
    editor.highlightSelection();
    press(editor, KeyType::Escape);
}

} // namespace

TEST(EditorHighlightTest, StartsWithNoHighlights) {
    Editor editor;
    EXPECT_TRUE(editor.highlights().empty());
}

TEST(EditorHighlightTest, HighlightSelectionHighlightsItInTheDefaultColor) {
    Editor editor;
    editor.setText("hello world");
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::ShiftRight, 5);
    editor.highlightSelection();

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 5, kDefaultHighlightColor)}));
}

TEST(EditorHighlightTest, TheThreeSelectionCommandsReportWhetherThereWasASelection) {
    Editor editor;
    editor.setText("hello");
    EXPECT_FALSE(editor.highlightSelection());
    EXPECT_FALSE(editor.recolorSelection(kRed));
    EXPECT_FALSE(editor.removeHighlightsInSelection());
    EXPECT_TRUE(editor.highlights().empty());

    press(editor, KeyType::ShiftLeft);
    EXPECT_TRUE(editor.highlightSelection());
    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 4, 0, 5)}));
    EXPECT_TRUE(editor.recolorSelection(kRed));
    EXPECT_TRUE(editor.removeHighlightsInSelection());
}

TEST(EditorHighlightTest, TheSelectionStaysAfterTheSelectionCommands) {
    Editor editor;
    editor.setText("hello world");
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::ShiftRight, 5);

    editor.highlightSelection();
    EXPECT_EQ(editor.selectedText(), "hello");
    editor.recolorSelection(kBlue);
    EXPECT_EQ(editor.selectedText(), "hello");
    editor.removeHighlightsInSelection();
    EXPECT_EQ(editor.selectedText(), "hello");
}

TEST(EditorHighlightTest, HighlightSelectionKeepsTheColorsOfTextThatIsAlreadyHighlighted) {
    Editor editor;
    editor.setText("hello world");
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::ShiftRight, 5);
    editor.highlightSelection();
    editor.recolorSelection(kRed);

    press(editor, KeyType::Escape);
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::ShiftRight, 8);  // "hello wo": the first five are already red
    editor.highlightSelection();

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 5, kRed), mark(0, 5, 0, 8, kYellow)}));
}

TEST(EditorHighlightTest, HighlightSelectionOnAnAlreadyHighlightedSelectionChangesNothing) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 0, 5);
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::ShiftRight, 5);
    editor.highlightSelection();

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 5)}));
}

TEST(EditorHighlightTest, RecolorSelectionRecolorsOnlyTheSelectedHighlightedText) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 0, 8);  // "hello wo"
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::Right, 2);
    pressTimes(editor, KeyType::ShiftRight, 9);  // "llo world": overlaps the end of the highlight
    editor.recolorSelection(kBlue);

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 2), mark(0, 2, 0, 8, kBlue)}));
}

TEST(EditorHighlightTest, RecolorSelectionWithNoHighlightedTextChangesNothing) {
    Editor editor;
    editor.setText("hello world");
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::ShiftRight, 5);
    editor.recolorSelection(kGreen);

    EXPECT_TRUE(editor.highlights().empty());
}

TEST(EditorHighlightTest, RemoveHighlightsInSelectionRemovesThemAndLeavesTheRest) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 0, 11);
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::Right, 3);
    pressTimes(editor, KeyType::ShiftRight, 4);  // "lo w"
    editor.removeHighlightsInSelection();

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 3), mark(0, 7, 0, 11)}));
}

TEST(EditorHighlightTest, HighlightsSpanLines) {
    Editor editor;
    editor.setText("one\ntwo\nthree");
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::Up, 2);
    pressTimes(editor, KeyType::Right, 1);
    pressTimes(editor, KeyType::ShiftDown, 2);
    editor.highlightSelection();

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 1, 2, 1)}));
}

TEST(EditorHighlightTest, MovingTheCursorLeavesHighlightsAlone) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 2, 7);
    press(editor, KeyType::Home);
    press(editor, KeyType::End);
    press(editor, KeyType::ToggleWrap);
    press(editor, KeyType::WordLeft);

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 2, 0, 7)}));
}

TEST(EditorHighlightTest, TypingBeforeAHighlightMovesIt) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 6, 11);
    press(editor, KeyType::Home);
    typeText(editor, "ab");

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 8, 0, 13)}));
    EXPECT_EQ(editor.buffer().lines(), std::vector<std::string>{"abhello world"});
}

TEST(EditorHighlightTest, TypingInsideAHighlightExtendsIt) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 0, 5);
    pressTimes(editor, KeyType::Left, 2);
    typeText(editor, "XY");

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 7)}));
}

TEST(EditorHighlightTest, TypingRightAfterAHighlightDoesNotExtendIt) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 0, 5);
    typeText(editor, "!!");

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 5)}));
}

TEST(EditorHighlightTest, TypingRightBeforeAHighlightDoesNotExtendIt) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 0, 5);
    press(editor, KeyType::Home);
    typeText(editor, "!");

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 1, 0, 6)}));
}

TEST(EditorHighlightTest, TypingAfterAHighlightLeavesItAlone) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 0, 5);
    press(editor, KeyType::End);
    typeText(editor, "xyz");

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 5)}));
}

TEST(EditorHighlightTest, TypingOnAnotherLineLeavesAHighlightAlone) {
    Editor editor;
    editor.setText("first\nsecond");
    markOnLine(editor, 1, 4);  // on line 1
    press(editor, KeyType::Up);
    press(editor, KeyType::End);
    typeText(editor, "more");

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(1, 1, 1, 4)}));
}

TEST(EditorHighlightTest, EnterBeforeAHighlightMovesItDown) {
    Editor editor;
    editor.setText("one\ntwo");
    markOnLine(editor, 0, 3);  // "two" on line 1
    press(editor, KeyType::Up);
    press(editor, KeyType::Home);
    press(editor, KeyType::Enter);

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(2, 0, 2, 3)}));
}

TEST(EditorHighlightTest, EnterInsideAHighlightSplitsTheLineButKeepsItWhole) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 0, 11);
    pressTimes(editor, KeyType::Left, 6);
    press(editor, KeyType::Enter);

    EXPECT_EQ(editor.buffer().lines(), (std::vector<std::string>{"hello", " world"}));
    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 1, 6)}));
}

TEST(EditorHighlightTest, EnterBeforeAHighlightOnTheSameLineMovesItToTheNewLine) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 6, 11);
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::Right, 5);
    press(editor, KeyType::Enter);

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(1, 1, 1, 6)}));
}

TEST(EditorHighlightTest, BackspaceBeforeAHighlightMovesItBack) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 6, 11);
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::Right, 3);
    press(editor, KeyType::Backspace);

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 5, 0, 10)}));
}

TEST(EditorHighlightTest, BackspaceInsideAHighlightShrinksIt) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 0, 5);
    pressTimes(editor, KeyType::Left, 2);
    press(editor, KeyType::Backspace);

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 4)}));
}

TEST(EditorHighlightTest, BackspaceOverTheLastHighlightedCharacterRemovesTheHighlight) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 2, 3);
    press(editor, KeyType::Backspace);

    EXPECT_TRUE(editor.highlights().empty());
    EXPECT_EQ(editor.text(), "helo world");
}

TEST(EditorHighlightTest, BackspaceAtTheStartOfALineMovesItsHighlightsUpOntoThePreviousLine) {
    Editor editor;
    editor.setText("ab\ncd");
    markOnLine(editor, 0, 2);  // "cd" on line 1
    press(editor, KeyType::Home);
    press(editor, KeyType::Backspace);

    EXPECT_EQ(editor.text(), "abcd");
    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 2, 0, 4)}));
}

TEST(EditorHighlightTest, BackspaceBeforeALaterLineDoesNotTouchItsHighlight) {
    Editor editor;
    editor.setText("ab\ncd\nef");
    markOnLine(editor, 0, 2);  // "ef" on line 2
    press(editor, KeyType::Up);
    press(editor, KeyType::Home);
    press(editor, KeyType::Backspace);  // joins lines 0 and 1

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(1, 0, 1, 2)}));
}

TEST(EditorHighlightTest, DeletingTheSelectionRemovesItsHighlight) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 0, 5);
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::ShiftRight, 5);
    press(editor, KeyType::Backspace);

    EXPECT_EQ(editor.text(), " world");
    EXPECT_TRUE(editor.highlights().empty());
}

TEST(EditorHighlightTest, TypingOverPartOfAHighlightKeepsTheRest) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 0, 5);
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::Right, 3);
    pressTimes(editor, KeyType::ShiftRight, 5);  // "lo wo", overlapping the end of the highlight
    typeText(editor, "X");

    EXPECT_EQ(editor.text(), "helXrld");
    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 3)}));
}

TEST(EditorHighlightTest, DeletingAcrossLinesPullsLaterHighlightsUp) {
    Editor editor;
    editor.setText("aaa\nbbb\nccc");
    markOnLine(editor, 0, 3);  // "ccc" on line 2
    press(editor, KeyType::Home);
    press(editor, KeyType::Up);
    press(editor, KeyType::ShiftUp);  // selects line 0 and its line break: (0,0)-(1,0)
    press(editor, KeyType::Backspace);

    EXPECT_EQ(editor.text(), "bbb\nccc");
    EXPECT_EQ(editor.highlights().all(), (Marked{mark(1, 0, 1, 3)}));
}

TEST(EditorHighlightTest, TabInsertsSpacesAndMovesAHighlightOnTheLine) {
    Editor editor;
    editor.setText("ab");
    markOnLine(editor, 0, 2);
    press(editor, KeyType::Home);
    press(editor, KeyType::Tab);

    EXPECT_EQ(editor.text(), "    ab");
    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 4, 0, 6)}));
}

TEST(EditorHighlightTest, TabInsideAHighlightExtendsIt) {
    Editor editor;
    editor.setText("abcd");
    markOnLine(editor, 0, 4);
    pressTimes(editor, KeyType::Left, 2);
    press(editor, KeyType::Tab);  // two spaces to reach column 4

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 6)}));
}

TEST(EditorHighlightTest, IndentingSelectedLinesMovesTheirHighlightsAndOutdentingMovesThemBack) {
    Editor editor;
    editor.setText("a\nb");
    markOnLine(editor, 0, 1);  // "b" on line 1
    press(editor, KeyType::Home);
    press(editor, KeyType::Up);
    pressTimes(editor, KeyType::ShiftDown, 1);
    press(editor, KeyType::ShiftRight);  // selects from (0,0) to (1,1): both lines

    press(editor, KeyType::Tab);
    EXPECT_EQ(editor.text(), "    a\n    b");
    EXPECT_EQ(editor.highlights().all(), (Marked{mark(1, 4, 1, 5)}));

    press(editor, KeyType::BackTab);
    EXPECT_EQ(editor.text(), "a\nb");
    EXPECT_EQ(editor.highlights().all(), (Marked{mark(1, 0, 1, 1)}));
}

TEST(EditorHighlightTest, OutdentingMovesAHighlightStartingAfterTheIndentBack) {
    Editor editor;
    editor.setText("    word");
    markOnLine(editor, 4, 8);
    press(editor, KeyType::BackTab);

    EXPECT_EQ(editor.text(), "word");
    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 4)}));
}

TEST(EditorHighlightTest, SetTextClearsHighlights) {
    Editor editor;
    editor.setText("hello");
    markOnLine(editor, 0, 3);
    editor.setText("something else");

    EXPECT_TRUE(editor.highlights().empty());
}

TEST(EditorHighlightTest, SetHighlightsInstallsHighlightsCutToTheDocumentKeepingTheirColors) {
    Editor editor;
    editor.setText("hello\nworld");
    editor.setHighlights({mark(0, 2, 0, 50, kRed), mark(1, 0, 9, 9, kBlue)});

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 2, 0, 5, kRed), mark(1, 0, 1, 5, kBlue)}));
}

TEST(EditorHighlightTest, FindingTextLeavesHighlightsAlone) {
    Editor editor;
    editor.setText("hello world");
    markOnLine(editor, 0, 5);
    editor.selectMatch("world", true);

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 5)}));
}

TEST(EditorHighlightTest, HighlightsKeepTheirColorsAsTextIsEdited) {
    Editor editor;
    editor.setText("hello world");
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::ShiftRight, 5);
    editor.highlightSelection();
    editor.recolorSelection(kRed);
    press(editor, KeyType::End);
    pressTimes(editor, KeyType::ShiftLeft, 5);
    editor.highlightSelection();
    editor.recolorSelection(kBlue);
    press(editor, KeyType::Escape);

    press(editor, KeyType::Home);
    typeText(editor, ">>");
    press(editor, KeyType::Enter);

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(1, 0, 1, 5, kRed), mark(1, 6, 1, 11, kBlue)}));
}

TEST(EditorHighlightTest, TypingInsideAHighlightKeepsItsColor) {
    Editor editor;
    editor.setText("hello world");
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::ShiftRight, 5);
    editor.highlightSelection();
    editor.recolorSelection(kMagenta);
    press(editor, KeyType::Escape);  // the cursor is at the end of the highlight
    pressTimes(editor, KeyType::Left, 2);
    typeText(editor, "XY");

    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 0, 0, 7, kMagenta)}));
}

// ---- jumping to highlights ----

namespace {

using bnote::ColorFilter;
using bnote::JumpTarget;

// An editor holding `text` with `highlights` installed and the cursor at the start of the document.
Editor editorWith(const std::string& text, const Marked& highlights) {
    Editor editor;
    editor.setText(text);
    editor.setHighlights(highlights);
    press(editor, KeyType::Home);
    pressTimes(editor, KeyType::Up, 50);
    return editor;
}

// True when the cursor's screen row is inside the viewport.
bool cursorVisible(const Editor& editor) {
    const std::size_t row = editor.layout().cursor().visualRow;
    return row >= editor.viewport().top() && row < editor.viewport().top() + editor.viewport().height();
}

} // namespace

TEST(EditorJumpTest, JumpingForwardSelectsTheWholeHighlight) {
    Editor editor = editorWith("hello big world", {mark(0, 6, 0, 9, kRed)});
    const std::optional<JumpTarget> target = editor.jumpToHighlight(true, std::nullopt);

    ASSERT_TRUE(target.has_value());
    EXPECT_EQ(target->highlight, mark(0, 6, 0, 9, kRed));
    EXPECT_EQ(editor.selectedText(), "big");
    EXPECT_EQ(editor.selectionRange(), std::optional<bnote::BufferRange>(bnote_test::range(0, 6, 0, 9)));
}

TEST(EditorJumpTest, TheCursorEndsAtTheEndOfTheHighlight) {
    Editor editor = editorWith("hello big world", {mark(0, 6, 0, 9)});
    editor.jumpToHighlight(true, std::nullopt);
    EXPECT_EQ(editor.buffer().row(), 0u);
    EXPECT_EQ(editor.buffer().col(), 9u);
}

TEST(EditorJumpTest, JumpingBackwardAlsoPutsTheCursorAtTheEnd) {
    Editor editor = editorWith("hello big world", {mark(0, 6, 0, 9)});
    press(editor, KeyType::End);
    editor.jumpToHighlight(false, std::nullopt);
    EXPECT_EQ(editor.selectedText(), "big");
    EXPECT_EQ(editor.buffer().col(), 9u);
}

TEST(EditorJumpTest, StartsFromTheCursorWhenNothingIsSelected) {
    Editor editor = editorWith("aa bb cc dd", {mark(0, 0, 0, 2), mark(0, 3, 0, 5), mark(0, 6, 0, 8)});
    pressTimes(editor, KeyType::Right, 4);  // inside "bb"
    editor.jumpToHighlight(true, std::nullopt);
    EXPECT_EQ(editor.selectedText(), "cc");
}

TEST(EditorJumpTest, StartsFromTheStartOfTheSelectionWhenThereIsOne) {
    Editor editor = editorWith("aa bb cc dd", {mark(0, 0, 0, 2), mark(0, 3, 0, 5), mark(0, 6, 0, 8)});
    pressTimes(editor, KeyType::Right, 4);
    pressTimes(editor, KeyType::ShiftRight, 5);  // from 4 to 9: the cursor is past "cc"
    editor.jumpToHighlight(true, std::nullopt);
    // The selection starts at column 4, inside "bb", so the next highlight is "cc", not one after the cursor.
    EXPECT_EQ(editor.selectedText(), "cc");
}

TEST(EditorJumpTest, ABackwardsSelectionStartsFromItsEarlierEnd) {
    Editor editor = editorWith("aa bb cc dd", {mark(0, 0, 0, 2), mark(0, 3, 0, 5), mark(0, 6, 0, 8)});
    press(editor, KeyType::End);
    pressTimes(editor, KeyType::ShiftLeft, 3);  // the selection is columns 8-11 with the cursor at its start
    editor.jumpToHighlight(false, std::nullopt);
    EXPECT_EQ(editor.selectedText(), "cc");
}

TEST(EditorJumpTest, TheFromArgumentOverridesTheCursor) {
    Editor editor = editorWith("aa bb cc dd", {mark(0, 0, 0, 2), mark(0, 3, 0, 5), mark(0, 6, 0, 8)});
    press(editor, KeyType::End);
    editor.jumpToHighlight(true, std::nullopt, bnote::BufferPosition{0, 1});
    EXPECT_EQ(editor.selectedText(), "bb");
}

TEST(EditorJumpTest, JumpingAgainMovesOnFromTheSelectedHighlight) {
    Editor editor = editorWith("aa bb cc dd", {mark(0, 0, 0, 2), mark(0, 3, 0, 5), mark(0, 6, 0, 8)});
    editor.jumpToHighlight(true, std::nullopt);
    EXPECT_EQ(editor.selectedText(), "bb");  // from column 0, the one at column 0 is not "after"
    editor.jumpToHighlight(true, std::nullopt);
    EXPECT_EQ(editor.selectedText(), "cc");
    editor.jumpToHighlight(false, std::nullopt);
    EXPECT_EQ(editor.selectedText(), "bb");
}

TEST(EditorJumpTest, WalkingForwardVisitsEveryHighlightAndWraps) {
    Editor editor = editorWith("one\ntwo\nthree\nfour", {mark(0, 0, 0, 3), mark(1, 0, 1, 3), mark(3, 0, 3, 4)});
    std::vector<std::string> seen;
    std::vector<bool> wrapped;
    for (int i = 0; i < 4; ++i) {
        const auto target = editor.jumpToHighlight(true, std::nullopt);
        ASSERT_TRUE(target.has_value());
        seen.push_back(editor.selectedText());
        wrapped.push_back(target->wrapped);
    }
    // The first jump from the very start skips the highlight that starts there.
    EXPECT_EQ(seen, (std::vector<std::string>{"two", "four", "one", "two"}));
    EXPECT_EQ(wrapped, (std::vector<bool>{false, false, true, false}));
}

TEST(EditorJumpTest, AHighlightSpanningLinesIsSelectedWhole) {
    Editor editor = editorWith("one\ntwo\nthree", {mark(0, 1, 2, 2)});
    editor.jumpToHighlight(true, std::nullopt);
    EXPECT_EQ(editor.selectedText(), "ne\ntwo\nth");
    EXPECT_EQ(editor.buffer().row(), 2u);
    EXPECT_EQ(editor.buffer().col(), 2u);
}

TEST(EditorJumpTest, TheFilterPicksOnlyHighlightsOfThatColor) {
    Editor editor = editorWith("aa bb cc dd", {mark(0, 0, 0, 2, kRed), mark(0, 3, 0, 5, kGreen), mark(0, 6, 0, 8, kRed),
                                              mark(0, 9, 0, 11, kBlue)});
    editor.jumpToHighlight(true, ColorFilter(kBlue));
    EXPECT_EQ(editor.selectedText(), "dd");
    editor.jumpToHighlight(true, ColorFilter(kRed));
    EXPECT_EQ(editor.selectedText(), "aa");  // wrapped
    editor.jumpToHighlight(true, ColorFilter(kRed));
    EXPECT_EQ(editor.selectedText(), "cc");
}

TEST(EditorJumpTest, NothingMatchingChangesNothing) {
    Editor editor = editorWith("aa bb cc", {mark(0, 0, 0, 2, kRed)});
    pressTimes(editor, KeyType::Right, 4);
    pressTimes(editor, KeyType::ShiftRight, 2);
    const auto selection = editor.selectionRange();
    const std::size_t col = editor.buffer().col();

    EXPECT_FALSE(editor.jumpToHighlight(true, ColorFilter(kGreen)).has_value());
    EXPECT_FALSE(editor.jumpToHighlight(false, ColorFilter(kGreen)).has_value());
    EXPECT_EQ(editor.selectionRange(), selection);
    EXPECT_EQ(editor.buffer().col(), col);
}

TEST(EditorJumpTest, NoHighlightsAtAllChangesNothing) {
    Editor editor;
    editor.setText("hello");
    EXPECT_FALSE(editor.jumpToHighlight(true, std::nullopt).has_value());
    EXPECT_FALSE(editor.hasSelection());
    EXPECT_EQ(editor.buffer().col(), 5u);
}

TEST(EditorJumpTest, JumpingDoesNotChangeTheTextOrTheHighlights) {
    Editor editor = editorWith("aa bb cc", {mark(0, 0, 0, 2, kRed), mark(0, 3, 0, 5, kBlue)});
    const auto before = editor.highlights().all();
    editor.jumpToHighlight(true, std::nullopt);
    editor.jumpToHighlight(false, ColorFilter(kRed));
    EXPECT_EQ(editor.text(), "aa bb cc");
    EXPECT_EQ(editor.highlights().all(), before);
}

TEST(EditorJumpTest, ScrollsAHighlightBelowTheViewIntoView) {
    Editor editor = editorWith("0\n1\n2\n3\n4\n5\n6\n7\n8\n9", {mark(8, 0, 8, 1)});
    editor.setViewSize(3, 40);
    pressTimes(editor, KeyType::Up, 50);
    ASSERT_EQ(editor.viewport().top(), 0u);
    editor.jumpToHighlight(true, std::nullopt);
    EXPECT_EQ(editor.selectedText(), "8");
    EXPECT_TRUE(cursorVisible(editor));
    EXPECT_EQ(editor.viewport().top(), 6u);
}

TEST(EditorJumpTest, ScrollsAHighlightAboveTheViewIntoView) {
    Editor editor = editorWith("0\n1\n2\n3\n4\n5\n6\n7\n8\n9", {mark(1, 0, 1, 1)});
    editor.setViewSize(3, 40);
    pressTimes(editor, KeyType::Down, 50);
    ASSERT_GT(editor.viewport().top(), 1u);
    editor.jumpToHighlight(false, std::nullopt);
    EXPECT_EQ(editor.selectedText(), "1");
    EXPECT_TRUE(cursorVisible(editor));
}

TEST(EditorJumpTest, ScrollsToAHighlightOnAWrappedRow) {
    const std::string longLine(100, 'x');
    Editor editor = editorWith("first\n" + longLine + "\nlast", {mark(1, 85, 1, 90)});
    editor.setViewSize(2, 20);  // the long line wraps onto five rows
    pressTimes(editor, KeyType::Up, 50);
    editor.jumpToHighlight(true, std::nullopt);
    EXPECT_EQ(editor.selectedText(), "xxxxx");
    EXPECT_TRUE(cursorVisible(editor));
}

TEST(EditorJumpTest, ScrollsSidewaysToAHighlightFarToTheRightWhenNotWrapping) {
    const std::string longLine(100, 'x');
    Editor editor = editorWith(longLine, {mark(0, 90, 0, 95)});
    editor.setViewSize(3, 20);
    press(editor, KeyType::ToggleWrap);
    pressTimes(editor, KeyType::Up, 50);
    press(editor, KeyType::Home);
    ASSERT_EQ(editor.viewport().left(), 0u);
    editor.jumpToHighlight(true, std::nullopt);
    const std::size_t column = editor.layout().cursor().column;
    EXPECT_GE(column, editor.viewport().left());
    EXPECT_LT(column, editor.viewport().left() + editor.viewport().width());
}

TEST(EditorJumpTest, WideCharactersAreCountedAsCharacters) {
    Editor editor = editorWith("日本語 and 日本", {mark(0, 1, 0, 3), mark(0, 8, 0, 10)});
    editor.jumpToHighlight(true, std::nullopt);
    EXPECT_EQ(editor.selectedText(), "本語");
    editor.jumpToHighlight(true, std::nullopt);
    EXPECT_EQ(editor.selectedText(), "日本");
    EXPECT_EQ(editor.buffer().col(), 10u);
}

TEST(EditorJumpTest, TypingAfterAJumpReplacesTheHighlightedText) {
    Editor editor = editorWith("hello big world", {mark(0, 6, 0, 9)});
    editor.jumpToHighlight(true, std::nullopt);
    typeText(editor, "small");
    EXPECT_EQ(editor.text(), "hello small world");
}

TEST(EditorJumpTest, TheJumpedToHighlightCanBeRecoloredAtOnce) {
    Editor editor = editorWith("hello big world", {mark(0, 6, 0, 9)});
    editor.jumpToHighlight(true, std::nullopt);
    editor.recolorSelection(kBlue);
    EXPECT_EQ(editor.highlights().all(), (Marked{mark(0, 6, 0, 9, kBlue)}));
}
