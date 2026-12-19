#include "bnote/editor/highlights.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "../support/ranges.h"

namespace {

using bnote::BufferRange;
using bnote::Highlights;
using bnote_test::Ranges;
using bnote_test::range;

// A highlight set built from `ranges` through add(), as the editor would build it.
Highlights make(const Ranges& ranges) {
    Highlights highlights;
    for (const BufferRange& r : ranges) highlights.add(r);
    return highlights;
}

} // namespace

// ---- add, covers ----

TEST(HighlightsTest, StartsEmpty) {
    const Highlights highlights;
    EXPECT_TRUE(highlights.empty());
    EXPECT_TRUE(highlights.ranges().empty());
}

TEST(HighlightsTest, AddHighlightsARange) {
    Highlights highlights;
    highlights.add(range(0, 2, 0, 5));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 2, 0, 5)}));
    EXPECT_FALSE(highlights.empty());
}

TEST(HighlightsTest, AddingAnEmptyRangeDoesNothing) {
    Highlights highlights;
    highlights.add(range(1, 3, 1, 3));
    EXPECT_TRUE(highlights.empty());
}

TEST(HighlightsTest, AddKeepsRangesInDocumentOrder) {
    const Highlights highlights = make({range(2, 0, 2, 4), range(0, 1, 0, 3), range(1, 0, 1, 2)});
    EXPECT_EQ(highlights.ranges(),
              (Ranges{range(0, 1, 0, 3), range(1, 0, 1, 2), range(2, 0, 2, 4)}));
}

TEST(HighlightsTest, AddJoinsOverlappingRanges) {
    const Highlights highlights = make({range(0, 1, 0, 5), range(0, 3, 0, 8)});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 1, 0, 8)}));
}

TEST(HighlightsTest, AddJoinsTouchingRanges) {
    const Highlights highlights = make({range(0, 1, 0, 3), range(0, 3, 0, 6)});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 1, 0, 6)}));
}

TEST(HighlightsTest, AddKeepsSeparateRangesWithAGapBetween) {
    const Highlights highlights = make({range(0, 1, 0, 3), range(0, 4, 0, 6)});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 1, 0, 3), range(0, 4, 0, 6)}));
}

TEST(HighlightsTest, AddAroundExistingRangesSwallowsThem) {
    Highlights highlights = make({range(0, 2, 0, 3), range(0, 5, 0, 6), range(1, 1, 1, 2)});
    highlights.add(range(0, 0, 0, 9));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 9), range(1, 1, 1, 2)}));
}

TEST(HighlightsTest, AddInsideAnExistingRangeChangesNothing) {
    Highlights highlights = make({range(0, 0, 0, 9)});
    highlights.add(range(0, 2, 0, 4));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 9)}));
}

TEST(HighlightsTest, RangesCanSpanSeveralLines) {
    const Highlights highlights = make({range(0, 3, 2, 1)});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 3, 2, 1)}));
}

TEST(HighlightsTest, CoversTheWholeOfAHighlightedRange) {
    const Highlights highlights = make({range(0, 2, 0, 8)});
    EXPECT_TRUE(highlights.covers(range(0, 2, 0, 8)));
    EXPECT_TRUE(highlights.covers(range(0, 3, 0, 5)));
}

TEST(HighlightsTest, DoesNotCoverARangeThatSticksOut) {
    const Highlights highlights = make({range(0, 2, 0, 8)});
    EXPECT_FALSE(highlights.covers(range(0, 1, 0, 5)));
    EXPECT_FALSE(highlights.covers(range(0, 5, 0, 9)));
    EXPECT_FALSE(highlights.covers(range(0, 0, 1, 0)));
}

TEST(HighlightsTest, DoesNotCoverARangeSpanningAGap) {
    const Highlights highlights = make({range(0, 0, 0, 3), range(0, 4, 0, 8)});
    EXPECT_FALSE(highlights.covers(range(0, 1, 0, 6)));
}

TEST(HighlightsTest, NeverCoversAnEmptyRange) {
    const Highlights highlights = make({range(0, 0, 0, 8)});
    EXPECT_FALSE(highlights.covers(range(0, 3, 0, 3)));
}

TEST(HighlightsTest, CoversAcrossLines) {
    const Highlights highlights = make({range(0, 4, 3, 2)});
    EXPECT_TRUE(highlights.covers(range(1, 0, 2, 7)));
    EXPECT_FALSE(highlights.covers(range(0, 3, 1, 0)));
}

// ---- remove ----

TEST(HighlightsTest, RemoveClearsAnExactRange) {
    Highlights highlights = make({range(0, 2, 0, 6)});
    highlights.remove(range(0, 2, 0, 6));
    EXPECT_TRUE(highlights.empty());
}

TEST(HighlightsTest, RemoveFromTheMiddleSplitsTheRange) {
    Highlights highlights = make({range(0, 0, 0, 10)});
    highlights.remove(range(0, 3, 0, 6));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 3), range(0, 6, 0, 10)}));
}

TEST(HighlightsTest, RemoveFromTheStartShortensTheRange) {
    Highlights highlights = make({range(0, 2, 0, 8)});
    highlights.remove(range(0, 0, 0, 5));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 5, 0, 8)}));
}

TEST(HighlightsTest, RemoveFromTheEndShortensTheRange) {
    Highlights highlights = make({range(0, 2, 0, 8)});
    highlights.remove(range(0, 5, 0, 12));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 2, 0, 5)}));
}

TEST(HighlightsTest, RemoveAcrossSeveralRangesClearsThemAndTrimsTheEnds) {
    Highlights highlights = make({range(0, 0, 0, 4), range(1, 0, 1, 4), range(2, 0, 2, 4)});
    highlights.remove(range(0, 2, 2, 2));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 2), range(2, 2, 2, 4)}));
}

TEST(HighlightsTest, RemoveOutsideAnyRangeChangesNothing) {
    Highlights highlights = make({range(0, 2, 0, 4)});
    highlights.remove(range(0, 5, 0, 9));
    highlights.remove(range(0, 0, 0, 2));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 2, 0, 4)}));
}

TEST(HighlightsTest, RemovingAnEmptyRangeChangesNothing) {
    Highlights highlights = make({range(0, 0, 0, 8)});
    highlights.remove(range(0, 3, 0, 3));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 8)}));
}

// ---- toggle ----

TEST(HighlightsTest, ToggleHighlightsUnhighlightedText) {
    Highlights highlights;
    highlights.toggle(range(0, 1, 0, 4));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 1, 0, 4)}));
}

TEST(HighlightsTest, ToggleRemovesAFullyHighlightedRange) {
    Highlights highlights = make({range(0, 1, 0, 4)});
    highlights.toggle(range(0, 1, 0, 4));
    EXPECT_TRUE(highlights.empty());
}

TEST(HighlightsTest, ToggleInsideAHighlightSplitsIt) {
    Highlights highlights = make({range(0, 0, 0, 10)});
    highlights.toggle(range(0, 3, 0, 6));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 3), range(0, 6, 0, 10)}));
}

TEST(HighlightsTest, ToggleOverAPartlyHighlightedRangeHighlightsAllOfIt) {
    Highlights highlights = make({range(0, 2, 0, 4)});
    highlights.toggle(range(0, 0, 0, 6));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 6)}));
}

TEST(HighlightsTest, ToggleOverTwoHighlightsAndTheGapBetweenJoinsThem) {
    Highlights highlights = make({range(0, 0, 0, 3), range(0, 5, 0, 8)});
    highlights.toggle(range(0, 0, 0, 8));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 8)}));
}

TEST(HighlightsTest, ToggleOfAnEmptyRangeDoesNothing) {
    Highlights highlights = make({range(0, 0, 0, 4)});
    highlights.toggle(range(0, 2, 0, 2));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 4)}));
}

TEST(HighlightsTest, TogglingAPartlyHighlightedRangeTwiceLeavesOnlyTheTextOutsideIt) {
    Highlights highlights = make({range(0, 0, 0, 2), range(1, 3, 1, 6)});
    highlights.toggle(range(0, 1, 1, 4));  // highlights all of it, joining both ends
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 1, 6)}));
    highlights.toggle(range(0, 1, 1, 4));  // now fully highlighted, so it is removed
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 1), range(1, 4, 1, 6)}));
}

TEST(HighlightsTest, ClearRemovesEverything) {
    Highlights highlights = make({range(0, 0, 0, 2), range(1, 3, 1, 6)});
    highlights.clear();
    EXPECT_TRUE(highlights.empty());
}

// ---- onInsert ----

TEST(HighlightsInsertTest, InsertBeforeAHighlightOnTheSameLineMovesIt) {
    Highlights highlights = make({range(0, 4, 0, 8)});
    highlights.onInsert({0, 1}, {0, 3});  // two characters typed at column 1
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 6, 0, 10)}));
}

TEST(HighlightsInsertTest, InsertAfterAHighlightLeavesIt) {
    Highlights highlights = make({range(0, 1, 0, 4)});
    highlights.onInsert({0, 6}, {0, 7});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 1, 0, 4)}));
}

TEST(HighlightsInsertTest, InsertInsideAHighlightExtendsIt) {
    Highlights highlights = make({range(0, 2, 0, 6)});
    highlights.onInsert({0, 4}, {0, 5});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 2, 0, 7)}));
}

TEST(HighlightsInsertTest, InsertAtTheStartOfAHighlightIsNotHighlighted) {
    Highlights highlights = make({range(0, 2, 0, 6)});
    highlights.onInsert({0, 2}, {0, 3});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 3, 0, 7)}));
}

TEST(HighlightsInsertTest, InsertAtTheEndOfAHighlightIsNotHighlighted) {
    Highlights highlights = make({range(0, 2, 0, 6)});
    highlights.onInsert({0, 6}, {0, 7});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 2, 0, 6)}));
}

TEST(HighlightsInsertTest, InsertBetweenTwoTouchingColumnsOfSeparateHighlightsKeepsBoth) {
    Highlights highlights = make({range(0, 0, 0, 2), range(0, 3, 0, 5)});
    highlights.onInsert({0, 2}, {0, 3});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 2), range(0, 4, 0, 6)}));
}

TEST(HighlightsInsertTest, InsertOnAnEarlierLineLeavesLaterLinesAlone) {
    Highlights highlights = make({range(2, 3, 2, 7)});
    highlights.onInsert({0, 0}, {0, 4});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(2, 3, 2, 7)}));
}

TEST(HighlightsInsertTest, InsertOnALaterLineLeavesEarlierLinesAlone) {
    Highlights highlights = make({range(0, 3, 0, 7)});
    highlights.onInsert({2, 0}, {2, 4});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 3, 0, 7)}));
}

TEST(HighlightsInsertTest, NewlineBeforeAHighlightMovesItDownAWholeLine) {
    Highlights highlights = make({range(2, 1, 2, 5)});
    highlights.onInsert({0, 3}, {1, 0});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(3, 1, 3, 5)}));
}

TEST(HighlightsInsertTest, NewlineBeforeAHighlightOnTheSameLineMovesItToTheNewLine) {
    Highlights highlights = make({range(0, 5, 0, 9)});
    highlights.onInsert({0, 3}, {1, 0});  // the text from column 3 on now starts line 1
    EXPECT_EQ(highlights.ranges(), (Ranges{range(1, 2, 1, 6)}));
}

TEST(HighlightsInsertTest, NewlineInsideAHighlightMakesItSpanBothLines) {
    Highlights highlights = make({range(0, 2, 0, 8)});
    highlights.onInsert({0, 5}, {1, 0});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 2, 1, 3)}));
}

TEST(HighlightsInsertTest, NewlineAtTheStartOfAHighlightPushesItOntoTheNextLine) {
    Highlights highlights = make({range(0, 2, 0, 8)});
    highlights.onInsert({0, 2}, {1, 0});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(1, 0, 1, 6)}));
}

TEST(HighlightsInsertTest, NewlineAtTheEndOfAHighlightLeavesItOnTheFirstLine) {
    Highlights highlights = make({range(0, 2, 0, 8)});
    highlights.onInsert({0, 8}, {1, 0});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 2, 0, 8)}));
}

TEST(HighlightsInsertTest, MultiLineInsertShiftsLaterLinesAndTheRestOfTheLine) {
    Highlights highlights = make({range(0, 6, 0, 9), range(3, 0, 3, 2)});
    // Three lines pasted at (0, 2): the tail of line 0 continues at (2, 4).
    highlights.onInsert({0, 2}, {2, 4});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(2, 8, 2, 11), range(5, 0, 5, 2)}));
}

TEST(HighlightsInsertTest, InsertIntoAHighlightSpanningLinesExtendsItOnTheRightLine) {
    Highlights highlights = make({range(0, 4, 2, 3)});
    highlights.onInsert({2, 1}, {2, 2});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 4, 2, 4)}));
}

TEST(HighlightsInsertTest, InsertOnTheFirstLineOfASpanningHighlightMovesOnlyItsStart) {
    Highlights highlights = make({range(0, 4, 2, 3)});
    highlights.onInsert({0, 1}, {0, 3});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 6, 2, 3)}));
}

TEST(HighlightsInsertTest, InsertWithNoHighlightsDoesNothing) {
    Highlights highlights;
    highlights.onInsert({0, 0}, {0, 1});
    EXPECT_TRUE(highlights.empty());
}

// ---- onErase ----

TEST(HighlightsEraseTest, EraseBeforeAHighlightOnTheSameLineMovesItBack) {
    Highlights highlights = make({range(0, 5, 0, 9)});
    highlights.onErase(range(0, 1, 0, 3));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 3, 0, 7)}));
}

TEST(HighlightsEraseTest, EraseAfterAHighlightLeavesIt) {
    Highlights highlights = make({range(0, 1, 0, 4)});
    highlights.onErase(range(0, 6, 0, 8));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 1, 0, 4)}));
}

TEST(HighlightsEraseTest, EraseInsideAHighlightShrinksIt) {
    Highlights highlights = make({range(0, 2, 0, 9)});
    highlights.onErase(range(0, 4, 0, 6));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 2, 0, 7)}));
}

TEST(HighlightsEraseTest, EraseOverlappingTheStartShortensItFromTheFront) {
    Highlights highlights = make({range(0, 4, 0, 9)});
    highlights.onErase(range(0, 2, 0, 6));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 2, 0, 5)}));
}

TEST(HighlightsEraseTest, EraseOverlappingTheEndShortensItFromTheBack) {
    Highlights highlights = make({range(0, 4, 0, 9)});
    highlights.onErase(range(0, 7, 0, 12));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 4, 0, 7)}));
}

TEST(HighlightsEraseTest, EraseOfTheWholeHighlightRemovesIt) {
    Highlights highlights = make({range(0, 4, 0, 9)});
    highlights.onErase(range(0, 4, 0, 9));
    EXPECT_TRUE(highlights.empty());
}

TEST(HighlightsEraseTest, EraseSpanningMoreThanTheHighlightRemovesIt) {
    Highlights highlights = make({range(0, 4, 0, 9), range(0, 12, 0, 14)});
    highlights.onErase(range(0, 2, 0, 10));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 4, 0, 6)}));
}

TEST(HighlightsEraseTest, EraseAcrossLinesPullsLaterLinesUp) {
    Highlights highlights = make({range(4, 1, 4, 5)});
    highlights.onErase(range(1, 2, 3, 0));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(2, 1, 2, 5)}));
}

TEST(HighlightsEraseTest, EraseAcrossLinesMovesTheRestOfTheLastLineOntoTheFirst) {
    Highlights highlights = make({range(3, 4, 3, 8)});
    highlights.onErase(range(1, 2, 3, 1));  // line 3 from column 1 on now continues line 1 at column 2
    EXPECT_EQ(highlights.ranges(), (Ranges{range(1, 5, 1, 9)}));
}

TEST(HighlightsEraseTest, JoiningLinesMovesTheSecondLinesHighlightsOntoTheFirst) {
    Highlights highlights = make({range(1, 0, 1, 3)});
    highlights.onErase(range(0, 5, 1, 0));  // Backspace at the start of line 1; line 0 had 5 characters
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 5, 0, 8)}));
}

TEST(HighlightsEraseTest, JoiningLinesKeepsAHighlightThatSpansTheBreak) {
    Highlights highlights = make({range(0, 3, 1, 2)});
    highlights.onErase(range(0, 5, 1, 0));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 3, 0, 7)}));
}

TEST(HighlightsEraseTest, EraseThatJoinsTwoHighlightsMergesThem) {
    Highlights highlights = make({range(0, 0, 0, 3), range(0, 5, 0, 8)});
    highlights.onErase(range(0, 3, 0, 5));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 6)}));
}

TEST(HighlightsEraseTest, EraseOfTheGapBetweenHighlightsOnSeparateLinesMergesThem) {
    Highlights highlights = make({range(0, 2, 0, 6), range(1, 0, 1, 3)});
    highlights.onErase(range(0, 6, 1, 0));  // the line break after line 0's last character
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 2, 0, 9)}));
}

TEST(HighlightsEraseTest, EraseWithNoHighlightsDoesNothing) {
    Highlights highlights;
    highlights.onErase(range(0, 0, 1, 1));
    EXPECT_TRUE(highlights.empty());
}

TEST(HighlightsEraseTest, ErasingAnEmptyRangeChangesNothing) {
    Highlights highlights = make({range(0, 2, 0, 6)});
    highlights.onErase(range(0, 4, 0, 4));
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 2, 0, 6)}));
}

// ---- set ----

TEST(HighlightsSetTest, KeepsRangesThatFitTheDocument) {
    Highlights highlights;
    highlights.set({range(0, 1, 0, 3), range(1, 0, 1, 2)}, {"hello", "world"});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 1, 0, 3), range(1, 0, 1, 2)}));
}

TEST(HighlightsSetTest, ReplacesWhatWasThere) {
    Highlights highlights = make({range(0, 0, 0, 4)});
    highlights.set({range(1, 0, 1, 2)}, {"hello", "world"});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(1, 0, 1, 2)}));
}

TEST(HighlightsSetTest, CutsColumnsToTheEndOfTheLine) {
    Highlights highlights;
    highlights.set({range(0, 2, 0, 50)}, {"hello"});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 2, 0, 5)}));
}

TEST(HighlightsSetTest, CountsCharactersNotBytes) {
    Highlights highlights;
    highlights.set({range(0, 0, 0, 3)}, {"日本語 and more"});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 3)}));
    highlights.set({range(0, 0, 0, 9)}, {"日本語"});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 3)}));
}

TEST(HighlightsSetTest, CutsRowsToTheEndOfTheDocument) {
    Highlights highlights;
    highlights.set({range(0, 3, 9, 4)}, {"hello", "world"});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 3, 1, 5)}));
}

TEST(HighlightsSetTest, DropsRangesThatStartPastTheEndOfTheDocument) {
    Highlights highlights;
    highlights.set({range(5, 0, 5, 3), range(0, 0, 0, 2)}, {"hello", "world"});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 2)}));
}

TEST(HighlightsSetTest, DropsRangesThatEndUpEmpty) {
    Highlights highlights;
    highlights.set({range(0, 7, 0, 9), range(0, 2, 0, 2), range(0, 1, 0, 3)}, {"hello"});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 1, 0, 3)}));
}

TEST(HighlightsSetTest, DropsRangesThatRunBackwards) {
    Highlights highlights;
    highlights.set({range(0, 4, 0, 1)}, {"hello"});
    EXPECT_TRUE(highlights.empty());
}

TEST(HighlightsSetTest, SortsAndJoinsOverlappingAndTouchingRanges) {
    Highlights highlights;
    highlights.set({range(1, 0, 1, 2), range(0, 3, 0, 5), range(0, 0, 0, 3), range(0, 4, 0, 5)},
                   {"hello", "world"});
    EXPECT_EQ(highlights.ranges(), (Ranges{range(0, 0, 0, 5), range(1, 0, 1, 2)}));
}

TEST(HighlightsSetTest, AnEmptyListClearsTheHighlights) {
    Highlights highlights = make({range(0, 0, 0, 4)});
    highlights.set({}, {"hello"});
    EXPECT_TRUE(highlights.empty());
}
