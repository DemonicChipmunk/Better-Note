#include "bnote/editor/highlights.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "../support/ranges.h"

namespace {

using bnote::Highlight;
using bnote::Highlights;
using bnote_test::Marked;
using bnote_test::mark;
using bnote_test::range;

using namespace bnote;  // the color constants: kRed, kGreen, ...

// A highlight set built from `marks` through add(), as the editor would build it.
Highlights make(const Marked& marks) {
    Highlights highlights;
    for (const Highlight& h : marks) highlights.add(h.range, h.color);
    return highlights;
}

} // namespace

// ---- colors ----

TEST(HighlightColorTest, TheChannelsAreOneBitEach) {
    EXPECT_EQ(kRedChannel, 1);
    EXPECT_EQ(kGreenChannel, 2);
    EXPECT_EQ(kBlueChannel, 4);
}

TEST(HighlightColorTest, TheEightColorsAreTheMixesOfTheChannels) {
    EXPECT_EQ(kBlack, 0);
    EXPECT_EQ(kRed, kRedChannel);
    EXPECT_EQ(kGreen, kGreenChannel);
    EXPECT_EQ(kBlue, kBlueChannel);
    EXPECT_EQ(kYellow, kRedChannel | kGreenChannel);
    EXPECT_EQ(kMagenta, kRedChannel | kBlueChannel);
    EXPECT_EQ(kCyan, kGreenChannel | kBlueChannel);
    EXPECT_EQ(kWhite, kRedChannel | kGreenChannel | kBlueChannel);
}

TEST(HighlightColorTest, TheDefaultIsYellowAndTheLargestIsWhite) {
    EXPECT_EQ(kDefaultHighlightColor, kYellow);
    EXPECT_EQ(kMaxHighlightColor, kWhite);
    EXPECT_EQ(kMaxHighlightColor, 7);
}

TEST(HighlightColorTest, EveryColorHasANameInWords) {
    const char* const expected[] = {"black", "red", "green", "yellow", "blue", "magenta", "cyan", "white"};
    for (int color = 0; color <= kMaxHighlightColor; ++color) {
        EXPECT_STREQ(highlightColorName(static_cast<HighlightColor>(color)), expected[color]);
    }
}

// ---- add, covers ----

TEST(HighlightsTest, StartsEmpty) {
    const Highlights highlights;
    EXPECT_TRUE(highlights.empty());
    EXPECT_TRUE(highlights.all().empty());
}

TEST(HighlightsTest, AddHighlightsARangeInTheGivenColor) {
    Highlights highlights;
    highlights.add(range(0, 2, 0, 5), kRed);
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 0, 5, kRed)}));
    EXPECT_FALSE(highlights.empty());
}

TEST(HighlightsTest, AddingAnEmptyRangeDoesNothing) {
    Highlights highlights;
    highlights.add(range(1, 3, 1, 3), kRed);
    EXPECT_TRUE(highlights.empty());
}

TEST(HighlightsTest, AddKeepsHighlightsInDocumentOrder) {
    const Highlights highlights = make({mark(2, 0, 2, 4), mark(0, 1, 0, 3), mark(1, 0, 1, 2)});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 1, 0, 3), mark(1, 0, 1, 2), mark(2, 0, 2, 4)}));
}

TEST(HighlightsTest, AddJoinsOverlappingHighlightsOfTheSameColor) {
    const Highlights highlights = make({mark(0, 1, 0, 5, kGreen), mark(0, 3, 0, 8, kGreen)});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 1, 0, 8, kGreen)}));
}

TEST(HighlightsTest, AddJoinsTouchingHighlightsOfTheSameColor) {
    const Highlights highlights = make({mark(0, 1, 0, 3, kBlue), mark(0, 3, 0, 6, kBlue)});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 1, 0, 6, kBlue)}));
}

TEST(HighlightsTest, AddKeepsTouchingHighlightsOfDifferentColorsApart) {
    const Highlights highlights = make({mark(0, 1, 0, 3, kRed), mark(0, 3, 0, 6, kGreen)});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 1, 0, 3, kRed), mark(0, 3, 0, 6, kGreen)}));
}

TEST(HighlightsTest, AddKeepsSeparateHighlightsWithAGapBetween) {
    const Highlights highlights = make({mark(0, 1, 0, 3), mark(0, 4, 0, 6)});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 1, 0, 3), mark(0, 4, 0, 6)}));
}

TEST(HighlightsTest, AddAroundHighlightsOfTheSameColorSwallowsThem) {
    Highlights highlights = make({mark(0, 2, 0, 3), mark(0, 5, 0, 6), mark(1, 1, 1, 2)});
    highlights.add(range(0, 0, 0, 9), kDefaultHighlightColor);
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 9), mark(1, 1, 1, 2)}));
}

TEST(HighlightsTest, AddAroundHighlightsOfOtherColorsKeepsThemAndFillsTheGaps) {
    Highlights highlights = make({mark(0, 2, 0, 3, kRed), mark(0, 5, 0, 6, kRed)});
    highlights.add(range(0, 0, 0, 9), kGreen);
    EXPECT_EQ(highlights.all(),
              (Marked{mark(0, 0, 0, 2, kGreen), mark(0, 2, 0, 3, kRed), mark(0, 3, 0, 5, kGreen),
                      mark(0, 5, 0, 6, kRed), mark(0, 6, 0, 9, kGreen)}));
}

TEST(HighlightsTest, AddInsideAHighlightChangesNothingEvenInAnotherColor) {
    Highlights highlights = make({mark(0, 0, 0, 9, kRed)});
    highlights.add(range(0, 2, 0, 4), kBlue);
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 9, kRed)}));
}

TEST(HighlightsTest, AddOverlappingTheEndOfAHighlightOnlyFillsThePartOutsideIt) {
    Highlights highlights = make({mark(0, 2, 0, 6, kRed)});
    highlights.add(range(0, 4, 0, 9), kGreen);
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 0, 6, kRed), mark(0, 6, 0, 9, kGreen)}));
}

TEST(HighlightsTest, AddOverlappingTheStartOfAHighlightOnlyFillsThePartOutsideIt) {
    Highlights highlights = make({mark(0, 2, 0, 6, kRed)});
    highlights.add(range(0, 0, 0, 4), kGreen);
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 2, kGreen), mark(0, 2, 0, 6, kRed)}));
}

TEST(HighlightsTest, AddJoinsTheFilledGapToNeighboursOfTheSameColor) {
    Highlights highlights = make({mark(0, 0, 0, 3, kGreen), mark(0, 5, 0, 8, kGreen)});
    highlights.add(range(0, 0, 0, 8), kGreen);
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 8, kGreen)}));
}

TEST(HighlightsTest, HighlightsCanSpanSeveralLines) {
    const Highlights highlights = make({mark(0, 3, 2, 1)});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 3, 2, 1)}));
}

TEST(HighlightsTest, RemoveClearsAnExactRange) {
    Highlights highlights = make({mark(0, 2, 0, 6)});
    highlights.remove(range(0, 2, 0, 6));
    EXPECT_TRUE(highlights.empty());
}

TEST(HighlightsTest, RemoveFromTheMiddleSplitsTheHighlightKeepingItsColor) {
    Highlights highlights = make({mark(0, 0, 0, 10, kMagenta)});
    highlights.remove(range(0, 3, 0, 6));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 3, kMagenta), mark(0, 6, 0, 10, kMagenta)}));
}

TEST(HighlightsTest, RemoveFromTheStartShortensTheHighlight) {
    Highlights highlights = make({mark(0, 2, 0, 8, kCyan)});
    highlights.remove(range(0, 0, 0, 5));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 5, 0, 8, kCyan)}));
}

TEST(HighlightsTest, RemoveFromTheEndShortensTheHighlight) {
    Highlights highlights = make({mark(0, 2, 0, 8, kCyan)});
    highlights.remove(range(0, 5, 0, 12));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 0, 5, kCyan)}));
}

TEST(HighlightsTest, RemoveAcrossSeveralHighlightsClearsThemAndTrimsTheEnds) {
    Highlights highlights = make({mark(0, 0, 0, 4, kRed), mark(1, 0, 1, 4, kGreen), mark(2, 0, 2, 4, kBlue)});
    highlights.remove(range(0, 2, 2, 2));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 2, kRed), mark(2, 2, 2, 4, kBlue)}));
}

TEST(HighlightsTest, RemoveOutsideAnyHighlightChangesNothing) {
    Highlights highlights = make({mark(0, 2, 0, 4)});
    highlights.remove(range(0, 5, 0, 9));
    highlights.remove(range(0, 0, 0, 2));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 0, 4)}));
}

TEST(HighlightsTest, RemovingAnEmptyRangeChangesNothing) {
    Highlights highlights = make({mark(0, 0, 0, 8)});
    highlights.remove(range(0, 3, 0, 3));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 8)}));
}

// ---- recolor ----

TEST(HighlightsTest, RecolorChangesTheColorOfAWholeHighlight) {
    Highlights highlights = make({mark(0, 2, 0, 6, kYellow)});
    highlights.recolor(range(0, 2, 0, 6), kRed);
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 0, 6, kRed)}));
}

TEST(HighlightsTest, RecolorInTheMiddleSplitsTheHighlightIntoThree) {
    Highlights highlights = make({mark(0, 0, 0, 10, kRed)});
    highlights.recolor(range(0, 3, 0, 6), kGreen);
    EXPECT_EQ(highlights.all(),
              (Marked{mark(0, 0, 0, 3, kRed), mark(0, 3, 0, 6, kGreen), mark(0, 6, 0, 10, kRed)}));
}

TEST(HighlightsTest, RecolorTheStartOfAHighlightSplitsItIntoTwo) {
    Highlights highlights = make({mark(0, 0, 0, 10, kRed)});
    highlights.recolor(range(0, 0, 0, 4), kBlue);
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 4, kBlue), mark(0, 4, 0, 10, kRed)}));
}

TEST(HighlightsTest, RecolorTheEndOfAHighlightSplitsItIntoTwo) {
    Highlights highlights = make({mark(0, 0, 0, 10, kRed)});
    highlights.recolor(range(0, 6, 0, 12), kBlue);
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 6, kRed), mark(0, 6, 0, 10, kBlue)}));
}

TEST(HighlightsTest, RecolorAcrossSeveralHighlightsChangesOnlyTheHighlightedText) {
    Highlights highlights = make({mark(0, 0, 0, 4, kRed), mark(0, 6, 0, 9, kGreen)});
    highlights.recolor(range(0, 2, 0, 8), kBlue);
    EXPECT_EQ(highlights.all(),
              (Marked{mark(0, 0, 0, 2, kRed), mark(0, 2, 0, 4, kBlue), mark(0, 6, 0, 8, kBlue),
                      mark(0, 8, 0, 9, kGreen)}));
}

TEST(HighlightsTest, RecolorAcrossLines) {
    Highlights highlights = make({mark(0, 3, 2, 2, kRed)});
    highlights.recolor(range(1, 0, 2, 0), kCyan);
    EXPECT_EQ(highlights.all(),
              (Marked{mark(0, 3, 1, 0, kRed), mark(1, 0, 2, 0, kCyan), mark(2, 0, 2, 2, kRed)}));
}

TEST(HighlightsTest, RecolorToTheSameColorChangesNothing) {
    Highlights highlights = make({mark(0, 0, 0, 10, kRed)});
    highlights.recolor(range(0, 3, 0, 6), kRed);
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 10, kRed)}));
}

TEST(HighlightsTest, RecolorJoinsWithNeighboursOfTheNewColor) {
    Highlights highlights = make({mark(0, 0, 0, 3, kRed), mark(0, 3, 0, 6, kGreen), mark(0, 6, 0, 9, kRed)});
    highlights.recolor(range(0, 3, 0, 6), kRed);
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 9, kRed)}));
}

TEST(HighlightsTest, RecolorOfUnhighlightedTextDoesNothing) {
    Highlights highlights = make({mark(0, 0, 0, 3, kRed)});
    highlights.recolor(range(0, 5, 0, 9), kGreen);
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 3, kRed)}));
}

TEST(HighlightsTest, RecolorOfAnEmptyRangeDoesNothing) {
    Highlights highlights = make({mark(0, 0, 0, 8, kRed)});
    highlights.recolor(range(0, 3, 0, 3), kGreen);
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 8, kRed)}));
}

TEST(HighlightsTest, RecolorReachesEveryOneOfTheEightColors) {
    for (int color = 0; color <= kMaxHighlightColor; ++color) {
        SCOPED_TRACE(color);
        Highlights highlights = make({mark(0, 0, 0, 5, kDefaultHighlightColor)});
        highlights.recolor(range(0, 0, 0, 5), static_cast<HighlightColor>(color));
        EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 5, static_cast<HighlightColor>(color))}));
    }
}

TEST(HighlightsTest, ClearRemovesEverything) {
    Highlights highlights = make({mark(0, 0, 0, 2), mark(1, 3, 1, 6)});
    highlights.clear();
    EXPECT_TRUE(highlights.empty());
}

// ---- onInsert ----

TEST(HighlightsInsertTest, InsertBeforeAHighlightOnTheSameLineMovesIt) {
    Highlights highlights = make({mark(0, 4, 0, 8, kRed)});
    highlights.onInsert({0, 1}, {0, 3});  // two characters typed at column 1
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 6, 0, 10, kRed)}));
}

TEST(HighlightsInsertTest, InsertAfterAHighlightLeavesIt) {
    Highlights highlights = make({mark(0, 1, 0, 4)});
    highlights.onInsert({0, 6}, {0, 7});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 1, 0, 4)}));
}

TEST(HighlightsInsertTest, InsertInsideAHighlightExtendsItKeepingItsColor) {
    Highlights highlights = make({mark(0, 2, 0, 6, kBlue)});
    highlights.onInsert({0, 4}, {0, 5});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 0, 7, kBlue)}));
}

TEST(HighlightsInsertTest, InsertAtTheStartOfAHighlightIsNotHighlighted) {
    Highlights highlights = make({mark(0, 2, 0, 6)});
    highlights.onInsert({0, 2}, {0, 3});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 3, 0, 7)}));
}

TEST(HighlightsInsertTest, InsertAtTheEndOfAHighlightIsNotHighlighted) {
    Highlights highlights = make({mark(0, 2, 0, 6)});
    highlights.onInsert({0, 6}, {0, 7});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 0, 6)}));
}

TEST(HighlightsInsertTest, InsertBetweenTouchingHighlightsOfDifferentColorsSeparatesThem) {
    Highlights highlights = make({mark(0, 0, 0, 3, kRed), mark(0, 3, 0, 6, kGreen)});
    highlights.onInsert({0, 3}, {0, 4});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 3, kRed), mark(0, 4, 0, 7, kGreen)}));
}

TEST(HighlightsInsertTest, InsertBetweenTwoHighlightsOnTheSameLineKeepsBoth) {
    Highlights highlights = make({mark(0, 0, 0, 2), mark(0, 3, 0, 5)});
    highlights.onInsert({0, 2}, {0, 3});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 2), mark(0, 4, 0, 6)}));
}

TEST(HighlightsInsertTest, InsertOnAnEarlierLineLeavesLaterLinesAlone) {
    Highlights highlights = make({mark(2, 3, 2, 7)});
    highlights.onInsert({0, 0}, {0, 4});
    EXPECT_EQ(highlights.all(), (Marked{mark(2, 3, 2, 7)}));
}

TEST(HighlightsInsertTest, InsertOnALaterLineLeavesEarlierLinesAlone) {
    Highlights highlights = make({mark(0, 3, 0, 7)});
    highlights.onInsert({2, 0}, {2, 4});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 3, 0, 7)}));
}

TEST(HighlightsInsertTest, NewlineBeforeAHighlightMovesItDownAWholeLine) {
    Highlights highlights = make({mark(2, 1, 2, 5)});
    highlights.onInsert({0, 3}, {1, 0});
    EXPECT_EQ(highlights.all(), (Marked{mark(3, 1, 3, 5)}));
}

TEST(HighlightsInsertTest, NewlineBeforeAHighlightOnTheSameLineMovesItToTheNewLine) {
    Highlights highlights = make({mark(0, 5, 0, 9)});
    highlights.onInsert({0, 3}, {1, 0});  // the text from column 3 on now starts line 1
    EXPECT_EQ(highlights.all(), (Marked{mark(1, 2, 1, 6)}));
}

TEST(HighlightsInsertTest, NewlineInsideAHighlightMakesItSpanBothLines) {
    Highlights highlights = make({mark(0, 2, 0, 8)});
    highlights.onInsert({0, 5}, {1, 0});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 1, 3)}));
}

TEST(HighlightsInsertTest, NewlineAtTheStartOfAHighlightPushesItOntoTheNextLine) {
    Highlights highlights = make({mark(0, 2, 0, 8)});
    highlights.onInsert({0, 2}, {1, 0});
    EXPECT_EQ(highlights.all(), (Marked{mark(1, 0, 1, 6)}));
}

TEST(HighlightsInsertTest, NewlineAtTheEndOfAHighlightLeavesItOnTheFirstLine) {
    Highlights highlights = make({mark(0, 2, 0, 8)});
    highlights.onInsert({0, 8}, {1, 0});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 0, 8)}));
}

TEST(HighlightsInsertTest, MultiLineInsertShiftsLaterLinesAndTheRestOfTheLine) {
    Highlights highlights = make({mark(0, 6, 0, 9, kRed), mark(3, 0, 3, 2, kGreen)});
    // Three lines pasted at (0, 2): the tail of line 0 continues at (2, 4).
    highlights.onInsert({0, 2}, {2, 4});
    EXPECT_EQ(highlights.all(), (Marked{mark(2, 8, 2, 11, kRed), mark(5, 0, 5, 2, kGreen)}));
}

TEST(HighlightsInsertTest, InsertIntoAHighlightSpanningLinesExtendsItOnTheRightLine) {
    Highlights highlights = make({mark(0, 4, 2, 3)});
    highlights.onInsert({2, 1}, {2, 2});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 4, 2, 4)}));
}

TEST(HighlightsInsertTest, InsertOnTheFirstLineOfASpanningHighlightMovesOnlyItsStart) {
    Highlights highlights = make({mark(0, 4, 2, 3)});
    highlights.onInsert({0, 1}, {0, 3});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 6, 2, 3)}));
}

TEST(HighlightsInsertTest, InsertWithNoHighlightsDoesNothing) {
    Highlights highlights;
    highlights.onInsert({0, 0}, {0, 1});
    EXPECT_TRUE(highlights.empty());
}

// ---- onErase ----

TEST(HighlightsEraseTest, EraseBeforeAHighlightOnTheSameLineMovesItBack) {
    Highlights highlights = make({mark(0, 5, 0, 9, kRed)});
    highlights.onErase(range(0, 1, 0, 3));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 3, 0, 7, kRed)}));
}

TEST(HighlightsEraseTest, EraseAfterAHighlightLeavesIt) {
    Highlights highlights = make({mark(0, 1, 0, 4)});
    highlights.onErase(range(0, 6, 0, 8));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 1, 0, 4)}));
}

TEST(HighlightsEraseTest, EraseInsideAHighlightShrinksIt) {
    Highlights highlights = make({mark(0, 2, 0, 9, kGreen)});
    highlights.onErase(range(0, 4, 0, 6));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 0, 7, kGreen)}));
}

TEST(HighlightsEraseTest, EraseOverlappingTheStartShortensItFromTheFront) {
    Highlights highlights = make({mark(0, 4, 0, 9)});
    highlights.onErase(range(0, 2, 0, 6));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 0, 5)}));
}

TEST(HighlightsEraseTest, EraseOverlappingTheEndShortensItFromTheBack) {
    Highlights highlights = make({mark(0, 4, 0, 9)});
    highlights.onErase(range(0, 7, 0, 12));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 4, 0, 7)}));
}

TEST(HighlightsEraseTest, EraseOfTheWholeHighlightRemovesIt) {
    Highlights highlights = make({mark(0, 4, 0, 9)});
    highlights.onErase(range(0, 4, 0, 9));
    EXPECT_TRUE(highlights.empty());
}

TEST(HighlightsEraseTest, EraseSpanningMoreThanTheHighlightRemovesIt) {
    Highlights highlights = make({mark(0, 4, 0, 9, kRed), mark(0, 12, 0, 14, kBlue)});
    highlights.onErase(range(0, 2, 0, 10));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 4, 0, 6, kBlue)}));
}

TEST(HighlightsEraseTest, EraseAcrossLinesPullsLaterLinesUp) {
    Highlights highlights = make({mark(4, 1, 4, 5)});
    highlights.onErase(range(1, 2, 3, 0));
    EXPECT_EQ(highlights.all(), (Marked{mark(2, 1, 2, 5)}));
}

TEST(HighlightsEraseTest, EraseAcrossLinesMovesTheRestOfTheLastLineOntoTheFirst) {
    Highlights highlights = make({mark(3, 4, 3, 8)});
    highlights.onErase(range(1, 2, 3, 1));  // line 3 from column 1 on now continues line 1 at column 2
    EXPECT_EQ(highlights.all(), (Marked{mark(1, 5, 1, 9)}));
}

TEST(HighlightsEraseTest, JoiningLinesMovesTheSecondLinesHighlightsOntoTheFirst) {
    Highlights highlights = make({mark(1, 0, 1, 3)});
    highlights.onErase(range(0, 5, 1, 0));  // Backspace at the start of line 1; line 0 had 5 characters
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 5, 0, 8)}));
}

TEST(HighlightsEraseTest, JoiningLinesKeepsAHighlightThatSpansTheBreak) {
    Highlights highlights = make({mark(0, 3, 1, 2)});
    highlights.onErase(range(0, 5, 1, 0));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 3, 0, 7)}));
}

TEST(HighlightsEraseTest, EraseThatJoinsTwoHighlightsOfTheSameColorMergesThem) {
    Highlights highlights = make({mark(0, 0, 0, 3, kRed), mark(0, 5, 0, 8, kRed)});
    highlights.onErase(range(0, 3, 0, 5));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 6, kRed)}));
}

TEST(HighlightsEraseTest, EraseThatBringsTwoHighlightsOfDifferentColorsTogetherKeepsBoth) {
    Highlights highlights = make({mark(0, 0, 0, 3, kRed), mark(0, 5, 0, 8, kGreen)});
    highlights.onErase(range(0, 3, 0, 5));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 3, kRed), mark(0, 3, 0, 6, kGreen)}));
}

TEST(HighlightsEraseTest, EraseOfTheLineBreakBetweenHighlightsOfTheSameColorMergesThem) {
    Highlights highlights = make({mark(0, 2, 0, 6), mark(1, 0, 1, 3)});
    highlights.onErase(range(0, 6, 1, 0));  // the line break after line 0's last character
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 0, 9)}));
}

TEST(HighlightsEraseTest, EraseKeepsEachRemainingHighlightsColor) {
    Highlights highlights = make({mark(0, 0, 0, 2, kRed), mark(0, 4, 0, 6, kGreen), mark(0, 8, 0, 10, kBlue)});
    highlights.onErase(range(0, 3, 0, 5));
    EXPECT_EQ(highlights.all(),
              (Marked{mark(0, 0, 0, 2, kRed), mark(0, 3, 0, 4, kGreen), mark(0, 6, 0, 8, kBlue)}));
}

TEST(HighlightsEraseTest, EraseWithNoHighlightsDoesNothing) {
    Highlights highlights;
    highlights.onErase(range(0, 0, 1, 1));
    EXPECT_TRUE(highlights.empty());
}

TEST(HighlightsEraseTest, ErasingAnEmptyRangeChangesNothing) {
    Highlights highlights = make({mark(0, 2, 0, 6)});
    highlights.onErase(range(0, 4, 0, 4));
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 0, 6)}));
}

// ---- set, fitted ----

TEST(HighlightsSetTest, KeepsHighlightsThatFitTheDocumentWithTheirColors) {
    Highlights highlights;
    highlights.set({mark(0, 1, 0, 3, kRed), mark(1, 0, 1, 2, kBlue)}, {"hello", "world"});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 1, 0, 3, kRed), mark(1, 0, 1, 2, kBlue)}));
}

TEST(HighlightsSetTest, ReplacesWhatWasThere) {
    Highlights highlights = make({mark(0, 0, 0, 4)});
    highlights.set({mark(1, 0, 1, 2)}, {"hello", "world"});
    EXPECT_EQ(highlights.all(), (Marked{mark(1, 0, 1, 2)}));
}

TEST(HighlightsSetTest, CutsColumnsToTheEndOfTheLine) {
    Highlights highlights;
    highlights.set({mark(0, 2, 0, 50)}, {"hello"});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 2, 0, 5)}));
}

TEST(HighlightsSetTest, CountsCharactersNotBytes) {
    Highlights highlights;
    highlights.set({mark(0, 0, 0, 3)}, {"日本語 and more"});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 3)}));
    highlights.set({mark(0, 0, 0, 9)}, {"日本語"});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 3)}));
}

TEST(HighlightsSetTest, CutsRowsToTheEndOfTheDocument) {
    Highlights highlights;
    highlights.set({mark(0, 3, 9, 4)}, {"hello", "world"});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 3, 1, 5)}));
}

TEST(HighlightsSetTest, DropsHighlightsThatStartPastTheEndOfTheDocument) {
    Highlights highlights;
    highlights.set({mark(5, 0, 5, 3), mark(0, 0, 0, 2)}, {"hello", "world"});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 2)}));
}

TEST(HighlightsSetTest, DropsHighlightsThatEndUpEmpty) {
    Highlights highlights;
    highlights.set({mark(0, 7, 0, 9), mark(0, 2, 0, 2), mark(0, 1, 0, 3)}, {"hello"});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 1, 0, 3)}));
}

TEST(HighlightsSetTest, DropsHighlightsThatRunBackwards) {
    Highlights highlights;
    highlights.set({mark(0, 4, 0, 1)}, {"hello"});
    EXPECT_TRUE(highlights.empty());
}

TEST(HighlightsSetTest, SortsAndJoinsOverlappingAndTouchingHighlightsOfTheSameColor) {
    Highlights highlights;
    highlights.set({mark(1, 0, 1, 2), mark(0, 3, 0, 5), mark(0, 0, 0, 3), mark(0, 4, 0, 5)},
                   {"hello", "world"});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 5), mark(1, 0, 1, 2)}));
}

TEST(HighlightsSetTest, TouchingHighlightsOfDifferentColorsStaySeparate) {
    Highlights highlights;
    highlights.set({mark(0, 0, 0, 2, kRed), mark(0, 2, 0, 4, kGreen)}, {"hello"});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 2, kRed), mark(0, 2, 0, 4, kGreen)}));
}

TEST(HighlightsSetTest, WhereDifferentColorsOverlapTheEarlierOneKeepsTheOverlap) {
    Highlights highlights;
    highlights.set({mark(0, 3, 0, 8, kGreen), mark(0, 0, 0, 5, kRed)}, {"hello world"});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 5, kRed), mark(0, 5, 0, 8, kGreen)}));
}

TEST(HighlightsSetTest, AHighlightInsideAnEarlierOneOfAnotherColorIsDropped) {
    Highlights highlights;
    highlights.set({mark(0, 0, 0, 9, kRed), mark(0, 2, 0, 4, kGreen)}, {"hello world"});
    EXPECT_EQ(highlights.all(), (Marked{mark(0, 0, 0, 9, kRed)}));
}

TEST(HighlightsSetTest, AnEmptyListClearsTheHighlights) {
    Highlights highlights = make({mark(0, 0, 0, 4)});
    highlights.set({}, {"hello"});
    EXPECT_TRUE(highlights.empty());
}

TEST(HighlightsSetTest, FittedGivesTheSameResultWithoutChangingAnything) {
    const Marked fitted = Highlights::fitted({mark(0, 2, 0, 50, kRed)}, {"hello"});
    EXPECT_EQ(fitted, (Marked{mark(0, 2, 0, 5, kRed)}));
}

// ---- jumping: count, next, previous ----

namespace {

using bnote::BufferPosition;
using bnote::ColorFilter;
using bnote::JumpTarget;

// The highlights of the three examples below, in the default color:
//   row 0: columns 2-4, row 1: columns 0-3, rows 3-4: from (3, 1) to (4, 2).
Highlights threeHighlights() { return make({mark(0, 2, 0, 4), mark(1, 0, 1, 3), mark(3, 1, 4, 2)}); }

// One highlight per color, color N on row N + 1 (columns 1-3), so the first row is free to start from.
Highlights oneOfEachColor() {
    Highlights highlights;
    for (int color = 0; color <= kMaxHighlightColor; ++color) {
        const auto row = static_cast<std::size_t>(color) + 1;
        highlights.add(range(row, 1, row, 3), static_cast<HighlightColor>(color));
    }
    return highlights;
}

// Where `target` starts, as (row, column), to keep the expectations short.
std::pair<std::size_t, std::size_t> startOf(const std::optional<JumpTarget>& target) {
    return {target->highlight.range.start.row, target->highlight.range.start.col};
}

using Place = std::pair<std::size_t, std::size_t>;

} // namespace

TEST(HighlightsJumpTest, NothingToJumpToInAnEmptySet) {
    const Highlights highlights;
    EXPECT_EQ(highlights.count(std::nullopt), 0u);
    EXPECT_FALSE(highlights.next({0, 0}, std::nullopt).has_value());
    EXPECT_FALSE(highlights.previous({0, 0}, std::nullopt).has_value());
}

TEST(HighlightsJumpTest, CountsEveryHighlightWithoutAFilter) {
    EXPECT_EQ(threeHighlights().count(std::nullopt), 3u);
}

TEST(HighlightsJumpTest, CountsOnlyTheHighlightsOfTheFilterColor) {
    const Highlights highlights = make({mark(0, 0, 0, 2, kRed), mark(1, 0, 1, 2, kGreen), mark(2, 0, 2, 2 + 1, kRed)});
    EXPECT_EQ(highlights.count(ColorFilter(kRed)), 2u);
    EXPECT_EQ(highlights.count(ColorFilter(kGreen)), 1u);
    EXPECT_EQ(highlights.count(ColorFilter(kBlue)), 0u);
}

TEST(HighlightsJumpTest, NextFromBeforeEverythingIsTheFirstHighlight) {
    const std::optional<JumpTarget> target = threeHighlights().next({0, 0}, std::nullopt);
    ASSERT_TRUE(target.has_value());
    EXPECT_EQ(target->highlight, mark(0, 2, 0, 4));
    EXPECT_EQ(target->index, 1u);
    EXPECT_FALSE(target->wrapped);
}

TEST(HighlightsJumpTest, NextIsTheFirstHighlightThatStartsAfterThePosition) {
    const Highlights highlights = threeHighlights();
    EXPECT_EQ(startOf(highlights.next({0, 1}, std::nullopt)), Place(0, 2));
    EXPECT_EQ(startOf(highlights.next({0, 2}, std::nullopt)), Place(1, 0));   // on a start: moves on
    EXPECT_EQ(startOf(highlights.next({0, 3}, std::nullopt)), Place(1, 0));   // inside a highlight
    EXPECT_EQ(startOf(highlights.next({0, 4}, std::nullopt)), Place(1, 0));   // right after one
    EXPECT_EQ(startOf(highlights.next({1, 0}, std::nullopt)), Place(3, 1));
    EXPECT_EQ(startOf(highlights.next({2, 5}, std::nullopt)), Place(3, 1));   // between highlights
}

TEST(HighlightsJumpTest, NextReportsItsPlaceAmongTheHighlights) {
    const Highlights highlights = threeHighlights();
    EXPECT_EQ(highlights.next({0, 0}, std::nullopt)->index, 1u);
    EXPECT_EQ(highlights.next({0, 2}, std::nullopt)->index, 2u);
    EXPECT_EQ(highlights.next({1, 0}, std::nullopt)->index, 3u);
}

TEST(HighlightsJumpTest, NextFromTheLastHighlightWrapsToTheFirst) {
    const Highlights highlights = threeHighlights();
    for (const BufferPosition& from : {BufferPosition{3, 1}, BufferPosition{3, 9}, BufferPosition{4, 2}, BufferPosition{9, 0}}) {
        SCOPED_TRACE(from.row * 100 + from.col);
        const std::optional<JumpTarget> target = highlights.next(from, std::nullopt);
        ASSERT_TRUE(target.has_value());
        EXPECT_EQ(startOf(target), Place(0, 2));
        EXPECT_EQ(target->index, 1u);
        EXPECT_TRUE(target->wrapped);
    }
}

TEST(HighlightsJumpTest, PreviousFromAfterEverythingIsTheLastHighlight) {
    const std::optional<JumpTarget> target = threeHighlights().previous({9, 0}, std::nullopt);
    ASSERT_TRUE(target.has_value());
    EXPECT_EQ(target->highlight, mark(3, 1, 4, 2));
    EXPECT_EQ(target->index, 3u);
    EXPECT_FALSE(target->wrapped);
}

TEST(HighlightsJumpTest, PreviousIsTheLastHighlightThatStartsBeforeThePosition) {
    const Highlights highlights = threeHighlights();
    EXPECT_EQ(startOf(highlights.previous({3, 2}, std::nullopt)), Place(3, 1));  // inside one: its own start
    EXPECT_EQ(startOf(highlights.previous({3, 1}, std::nullopt)), Place(1, 0));  // on a start: moves back
    EXPECT_EQ(startOf(highlights.previous({2, 0}, std::nullopt)), Place(1, 0));
    EXPECT_EQ(startOf(highlights.previous({1, 0}, std::nullopt)), Place(0, 2));
    EXPECT_EQ(startOf(highlights.previous({0, 3}, std::nullopt)), Place(0, 2));
}

TEST(HighlightsJumpTest, PreviousReportsItsPlaceAmongTheHighlights) {
    const Highlights highlights = threeHighlights();
    EXPECT_EQ(highlights.previous({9, 0}, std::nullopt)->index, 3u);
    EXPECT_EQ(highlights.previous({3, 1}, std::nullopt)->index, 2u);
    EXPECT_EQ(highlights.previous({1, 0}, std::nullopt)->index, 1u);
}

TEST(HighlightsJumpTest, PreviousFromTheFirstHighlightWrapsToTheLast) {
    const Highlights highlights = threeHighlights();
    for (const BufferPosition& from : {BufferPosition{0, 0}, BufferPosition{0, 1}, BufferPosition{0, 2}}) {
        SCOPED_TRACE(from.col);
        const std::optional<JumpTarget> target = highlights.previous(from, std::nullopt);
        ASSERT_TRUE(target.has_value());
        EXPECT_EQ(startOf(target), Place(3, 1));
        EXPECT_EQ(target->index, 3u);
        EXPECT_TRUE(target->wrapped);
    }
}

TEST(HighlightsJumpTest, ASingleHighlightIsItsOwnNextAndPreviousOnceYouAreOnIt) {
    const Highlights highlights = make({mark(2, 3, 2, 6)});
    const auto before = highlights.next({0, 0}, std::nullopt);
    EXPECT_FALSE(before->wrapped);
    const auto again = highlights.next({2, 3}, std::nullopt);
    EXPECT_EQ(again->highlight, mark(2, 3, 2, 6));
    EXPECT_TRUE(again->wrapped);
    const auto back = highlights.previous({2, 3}, std::nullopt);
    EXPECT_EQ(back->highlight, mark(2, 3, 2, 6));
    EXPECT_TRUE(back->wrapped);
    EXPECT_EQ(back->index, 1u);
}

TEST(HighlightsJumpTest, AHighlightIsOrderedByItsStartEvenWhenItSpansRows) {
    // Starts: (0,5), (1,2), (4,0). The first one spans two rows and touches the second.
    const Highlights highlights = make({mark(0, 5, 1, 2, kRed), mark(1, 2, 1, 6, kGreen), mark(4, 0, 4, 1, kBlue)});
    EXPECT_EQ(startOf(highlights.next({0, 5}, std::nullopt)), Place(1, 2));
    EXPECT_EQ(startOf(highlights.next({1, 0}, std::nullopt)), Place(1, 2));  // inside the first
    EXPECT_EQ(startOf(highlights.next({2, 0}, std::nullopt)), Place(4, 0));
    EXPECT_EQ(startOf(highlights.previous({3, 0}, std::nullopt)), Place(1, 2));
    EXPECT_EQ(startOf(highlights.previous({1, 1}, std::nullopt)), Place(0, 5));  // inside the first
}

TEST(HighlightsJumpTest, TouchingHighlightsOfDifferentColorsAreBothReachable) {
    const Highlights highlights = make({mark(0, 1, 0, 3, kRed), mark(0, 3, 0, 6, kGreen)});
    const auto first = highlights.next({0, 0}, std::nullopt);
    EXPECT_EQ(first->highlight, mark(0, 1, 0, 3, kRed));
    const auto second = highlights.next(first->highlight.range.start, std::nullopt);
    EXPECT_EQ(second->highlight, mark(0, 3, 0, 6, kGreen));
    EXPECT_EQ(second->index, 2u);
    EXPECT_FALSE(second->wrapped);
}

TEST(HighlightsJumpTest, NeighboursOfTheSameColorAreOneJump) {
    const Highlights highlights = make({mark(0, 1, 0, 3, kRed), mark(0, 3, 0, 6, kRed)});
    EXPECT_EQ(highlights.count(std::nullopt), 1u);
    EXPECT_EQ(highlights.next({0, 0}, std::nullopt)->highlight, mark(0, 1, 0, 6, kRed));
    EXPECT_TRUE(highlights.next({0, 1}, std::nullopt)->wrapped);
}

// ---- jumping with a color filter ----

TEST(HighlightsJumpFilterTest, EachOfTheEightColorsFindsExactlyItsOwnHighlight) {
    const Highlights highlights = oneOfEachColor();
    for (int color = 0; color <= kMaxHighlightColor; ++color) {
        SCOPED_TRACE(color);
        const ColorFilter filter = static_cast<HighlightColor>(color);
        const auto forward = highlights.next({0, 0}, filter);
        ASSERT_TRUE(forward.has_value());
        EXPECT_EQ(forward->highlight.color, color);
        EXPECT_EQ(startOf(forward), Place(static_cast<std::size_t>(color) + 1, 1));
        EXPECT_EQ(forward->index, 1u);  // the only one of its color
        EXPECT_FALSE(forward->wrapped);
        const auto backward = highlights.previous({20, 0}, filter);
        ASSERT_TRUE(backward.has_value());
        EXPECT_EQ(backward->highlight.color, color);
        EXPECT_FALSE(backward->wrapped);
        EXPECT_EQ(highlights.count(filter), 1u);
    }
}

TEST(HighlightsJumpFilterTest, TheFilterIsAnExactMatchNotAContainsMatch) {
    // Yellow is red and green mixed, white is all three, but a red filter finds neither.
    const Highlights highlights = make({mark(0, 1, 0, 2, kYellow), mark(1, 1, 1, 2, kWhite), mark(2, 1, 2, 2, kMagenta)});
    EXPECT_FALSE(highlights.next({0, 0}, ColorFilter(kRed)).has_value());
    EXPECT_FALSE(highlights.previous({9, 0}, ColorFilter(kRed)).has_value());
    EXPECT_EQ(highlights.count(ColorFilter(kRed)), 0u);
}

TEST(HighlightsJumpFilterTest, AFilterWithNoMatchFindsNothingEvenWhenOtherColorsExist) {
    const Highlights highlights = make({mark(0, 1, 0, 3, kRed), mark(2, 0, 2, 4, kBlue)});
    EXPECT_FALSE(highlights.next({0, 0}, ColorFilter(kGreen)).has_value());
    EXPECT_FALSE(highlights.previous({5, 0}, ColorFilter(kGreen)).has_value());
}

TEST(HighlightsJumpFilterTest, NextSkipsHighlightsOfOtherColors) {
    const Highlights highlights = make({mark(0, 1, 0, 2, kRed), mark(1, 1, 1, 2, kGreen), mark(2, 1, 2, 2, kRed),
                                        mark(3, 1, 3, 2, kBlue)});
    EXPECT_EQ(startOf(highlights.next({0, 1}, ColorFilter(kRed))), Place(2, 1));
    EXPECT_EQ(startOf(highlights.next({0, 0}, ColorFilter(kGreen))), Place(1, 1));
    EXPECT_EQ(startOf(highlights.next({1, 1}, ColorFilter(kBlue))), Place(3, 1));
}

TEST(HighlightsJumpFilterTest, PreviousSkipsHighlightsOfOtherColors) {
    const Highlights highlights = make({mark(0, 1, 0, 2, kRed), mark(1, 1, 1, 2, kGreen), mark(2, 1, 2, 2, kRed),
                                        mark(3, 1, 3, 2, kBlue)});
    EXPECT_EQ(startOf(highlights.previous({3, 1}, ColorFilter(kRed))), Place(2, 1));
    EXPECT_EQ(startOf(highlights.previous({2, 1}, ColorFilter(kRed))), Place(0, 1));
    EXPECT_EQ(startOf(highlights.previous({9, 0}, ColorFilter(kGreen))), Place(1, 1));
}

TEST(HighlightsJumpFilterTest, TheIndexAndCountAreAmongTheMatchingHighlightsOnly) {
    const Highlights highlights = make({mark(0, 1, 0, 2, kRed), mark(1, 1, 1, 2, kGreen), mark(2, 1, 2, 2, kRed),
                                        mark(3, 1, 3, 2, kGreen), mark(4, 1, 4, 2, kRed)});
    EXPECT_EQ(highlights.count(ColorFilter(kRed)), 3u);
    EXPECT_EQ(highlights.next({0, 1}, ColorFilter(kRed))->index, 2u);
    EXPECT_EQ(highlights.next({2, 1}, ColorFilter(kRed))->index, 3u);
    EXPECT_EQ(highlights.next({1, 1}, ColorFilter(kGreen))->index, 2u);
    EXPECT_EQ(highlights.previous({9, 0}, ColorFilter(kRed))->index, 3u);
    EXPECT_EQ(highlights.previous({3, 0}, ColorFilter(kRed))->index, 2u);
}

TEST(HighlightsJumpFilterTest, WrappingWorksAmongTheMatchesOnly) {
    const Highlights highlights = make({mark(0, 1, 0, 2, kRed), mark(1, 1, 1, 2, kGreen), mark(2, 1, 2, 2, kRed)});
    const auto forward = highlights.next({2, 1}, ColorFilter(kRed));
    EXPECT_EQ(startOf(forward), Place(0, 1));
    EXPECT_TRUE(forward->wrapped);
    EXPECT_EQ(forward->index, 1u);
    const auto backward = highlights.previous({0, 1}, ColorFilter(kRed));
    EXPECT_EQ(startOf(backward), Place(2, 1));
    EXPECT_TRUE(backward->wrapped);
    EXPECT_EQ(backward->index, 2u);
    // From the green one in the middle the next red is simply the later one: no wrap.
    EXPECT_FALSE(highlights.next({1, 1}, ColorFilter(kRed))->wrapped);
}

TEST(HighlightsJumpFilterTest, WrappingToTheOnlyMatchWhenStandingOnIt) {
    const Highlights highlights = make({mark(0, 1, 0, 2, kRed), mark(1, 1, 1, 2, kGreen)});
    const auto target = highlights.next({1, 1}, ColorFilter(kGreen));
    EXPECT_EQ(startOf(target), Place(1, 1));
    EXPECT_TRUE(target->wrapped);
}

TEST(HighlightsJumpFilterTest, TheFilterBlackIsARealFilterAndNotTheSameAsNoFilter) {
    const Highlights highlights = make({mark(0, 1, 0, 2, kYellow), mark(1, 1, 1, 2, kBlack), mark(2, 1, 2, 2, kYellow)});
    EXPECT_EQ(startOf(highlights.next({0, 0}, std::nullopt)), Place(0, 1));
    EXPECT_EQ(startOf(highlights.next({0, 0}, ColorFilter(kBlack))), Place(1, 1));
    EXPECT_EQ(highlights.count(std::nullopt), 3u);
    EXPECT_EQ(highlights.count(ColorFilter(kBlack)), 1u);
}

TEST(HighlightsJumpFilterTest, NoFilterVisitsEveryColor) {
    const Highlights highlights = oneOfEachColor();
    EXPECT_EQ(highlights.count(std::nullopt), 8u);
    EXPECT_EQ(highlights.next({0, 0}, std::nullopt)->highlight.color, kBlack);
    EXPECT_EQ(highlights.previous({20, 0}, std::nullopt)->highlight.color, kWhite);
}

// ---- jumping: walking through every highlight ----

namespace {

// Highlights on rows 0..count-1 (columns 1-3), colored in turn so every third one is red.
Highlights manyHighlights(std::size_t count) {
    Highlights highlights;
    const HighlightColor colors[] = {kRed, kGreen, kBlue};
    for (std::size_t row = 0; row < count; ++row) highlights.add(range(row, 1, row, 3), colors[row % 3]);
    return highlights;
}

} // namespace

TEST(HighlightsJumpWalkTest, PressingNextRepeatedlyVisitsEveryHighlightOnceThenReturnsToTheFirst) {
    const Highlights highlights = manyHighlights(7);
    BufferPosition at{0, 0};
    for (std::size_t step = 0; step < 7; ++step) {
        SCOPED_TRACE(step);
        const auto target = highlights.next(at, std::nullopt);
        ASSERT_TRUE(target.has_value());
        EXPECT_EQ(startOf(target), Place(step, 1));
        EXPECT_EQ(target->index, step + 1);
        EXPECT_FALSE(target->wrapped);
        at = target->highlight.range.start;
    }
    const auto around = highlights.next(at, std::nullopt);
    EXPECT_EQ(startOf(around), Place(0, 1));
    EXPECT_EQ(around->index, 1u);
    EXPECT_TRUE(around->wrapped);
}

TEST(HighlightsJumpWalkTest, PressingPreviousRepeatedlyVisitsEveryHighlightOnceInReverseThenReturnsToTheLast) {
    const Highlights highlights = manyHighlights(7);
    BufferPosition at{9, 0};
    for (std::size_t step = 0; step < 7; ++step) {
        SCOPED_TRACE(step);
        const auto target = highlights.previous(at, std::nullopt);
        ASSERT_TRUE(target.has_value());
        EXPECT_EQ(startOf(target), Place(6 - step, 1));
        EXPECT_EQ(target->index, 7 - step);
        EXPECT_FALSE(target->wrapped);
        at = target->highlight.range.start;
    }
    const auto around = highlights.previous(at, std::nullopt);
    EXPECT_EQ(startOf(around), Place(6, 1));
    EXPECT_TRUE(around->wrapped);
}

TEST(HighlightsJumpWalkTest, WalkingWithAFilterVisitsEveryMatchOnceAndOnlyMatches) {
    const Highlights highlights = manyHighlights(10);  // red on rows 0, 3, 6, 9
    const ColorFilter red = kRed;
    ASSERT_EQ(highlights.count(red), 4u);
    BufferPosition at{0, 0};
    std::vector<std::size_t> rows;
    std::size_t wraps = 0;
    for (int step = 0; step < 8; ++step) {
        const auto target = highlights.next(at, red);
        ASSERT_TRUE(target.has_value());
        EXPECT_EQ(target->highlight.color, kRed);
        rows.push_back(target->highlight.range.start.row);
        if (target->wrapped) ++wraps;
        at = target->highlight.range.start;
    }
    EXPECT_EQ(rows, (std::vector<std::size_t>{0, 3, 6, 9, 0, 3, 6, 9}));
    EXPECT_EQ(wraps, 1u);  // from the last red back to the first, once in eight steps
}

TEST(HighlightsJumpWalkTest, WalkingBackwardWithAFilterVisitsEveryMatchOnceInReverse) {
    const Highlights highlights = manyHighlights(10);
    const ColorFilter blue = kBlue;  // rows 2, 5, 8
    BufferPosition at{20, 0};
    std::vector<std::size_t> rows;
    for (int step = 0; step < 6; ++step) {
        const auto target = highlights.previous(at, blue);
        ASSERT_TRUE(target.has_value());
        rows.push_back(target->highlight.range.start.row);
        at = target->highlight.range.start;
    }
    EXPECT_EQ(rows, (std::vector<std::size_t>{8, 5, 2, 8, 5, 2}));
}

TEST(HighlightsJumpWalkTest, NextThenPreviousComesBackToTheStart) {
    const Highlights highlights = manyHighlights(5);
    const auto forward = highlights.next({0, 0}, std::nullopt);
    const auto onward = highlights.next(forward->highlight.range.start, std::nullopt);
    const auto back = highlights.previous(onward->highlight.range.start, std::nullopt);
    EXPECT_EQ(back->highlight, forward->highlight);
}

TEST(HighlightsJumpWalkTest, AHundredsOfHighlightsAreAllVisitedInOrder) {
    const Highlights highlights = manyHighlights(600);
    BufferPosition at{0, 0};
    for (std::size_t step = 0; step < 600; ++step) {
        const auto target = highlights.next(at, std::nullopt);
        ASSERT_TRUE(target.has_value());
        ASSERT_EQ(target->highlight.range.start.row, step);
        ASSERT_EQ(target->index, step + 1);
        at = target->highlight.range.start;
    }
    EXPECT_TRUE(highlights.next(at, std::nullopt)->wrapped);
}

TEST(HighlightsJumpWalkTest, JumpingDoesNotChangeTheHighlights) {
    const Highlights highlights = threeHighlights();
    const Marked before = highlights.all();
    highlights.next({0, 0}, std::nullopt);
    highlights.previous({0, 0}, ColorFilter(kRed));
    EXPECT_EQ(highlights.all(), before);
}
