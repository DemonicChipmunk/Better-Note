#include "bnote/storage/document_file.h"

#include <gtest/gtest.h>

using namespace bnote;

TEST(DocumentFileTest, RoundTripsCurrentTextAndVersions) {
    StoredDocument doc{"hello\nworld", {{100, "a"}, {200, "b\nc"}}};
    auto parsed = parseDocument(serializeDocument(doc));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->current, "hello\nworld");
    ASSERT_EQ(parsed->versions.size(), 2u);
    EXPECT_EQ(parsed->versions[0].text, "a");
    EXPECT_EQ(parsed->versions[1].text, "b\nc");
    EXPECT_EQ(parsed->versions[1].unixSeconds, 200);
}

TEST(DocumentFileTest, TextThatLooksLikeMarkersRoundTrips) {
    StoredDocument doc{"VERSIONS 9\nVERSION 1 0 0\n", {}};
    auto parsed = parseDocument(serializeDocument(doc));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->current, doc.current);
}

TEST(DocumentFileTest, MultiByteUtf8RoundTrips) {
    StoredDocument doc{"日本語 😀 é", {}};
    auto parsed = parseDocument(serializeDocument(doc));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->current, doc.current);
}

TEST(DocumentFileTest, RejectsWrongHeader) {
    EXPECT_FALSE(parseDocument("NOT A BNOTE FILE").has_value());
}

TEST(DocumentFileTest, RejectsTruncatedBlock) {
    std::string bytes = serializeDocument({"abcdef", {}});
    bytes.resize(bytes.size() - 3);
    EXPECT_FALSE(parseDocument(bytes).has_value());
}

TEST(DocumentFileTest, SerializesVersionIndexAsPosition) {
    std::string bytes = serializeDocument({"", {{5, "x"}, {6, "y"}}});
    EXPECT_NE(bytes.find("VERSION 0 5 1\nx"), std::string::npos);
    EXPECT_NE(bytes.find("VERSION 1 6 1\ny"), std::string::npos);
}

TEST(DocumentFileTest, RejectsVersionIndexNotMatchingPosition) {
    std::string bytes = "BNOTE 1\nCURRENT 0\nVERSIONS 1\nVERSION 3 5 1\nx";
    EXPECT_FALSE(parseDocument(bytes).has_value());
}

TEST(DocumentFileTest, RejectsTrailingBytes) {
    std::string bytes = serializeDocument({"abc", {}}) + "junk";
    EXPECT_FALSE(parseDocument(bytes).has_value());
}

TEST(DocumentFileTest, RejectsHugeLength) {
    EXPECT_FALSE(parseDocument("BNOTE 1\nCURRENT 99999999999999999999\nabc").has_value());
}

// ---- highlights ----

namespace {

// The color is 3 (yellow, the default) unless given.
StoredHighlight highlight(std::int64_t row1, std::int64_t col1, std::int64_t row2, std::int64_t col2,
                          std::int64_t color = 3) {
    return StoredHighlight{row1, col1, row2, col2, color};
}

}  // namespace

TEST(DocumentFileTest, HighlightsRoundTrip) {
    StoredDocument doc{"hello\nworld", {{100, "a"}}, {highlight(0, 1, 0, 3, 1), highlight(0, 4, 1, 2, 6)}};
    auto parsed = parseDocument(serializeDocument(doc));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->highlights, doc.highlights);
    EXPECT_EQ(parsed->current, doc.current);
    ASSERT_EQ(parsed->versions.size(), 1u);
    EXPECT_EQ(parsed->versions[0].text, "a");
}

TEST(DocumentFileTest, HighlightsRoundTripWithoutVersions) {
    StoredDocument doc{"abc", {}, {highlight(0, 0, 0, 3)}};
    auto parsed = parseDocument(serializeDocument(doc));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->highlights, doc.highlights);
}

TEST(DocumentFileTest, LargePositionsRoundTrip) {
    StoredDocument doc{"x", {}, {highlight(12345, 678, 23456, 9)}};
    auto parsed = parseDocument(serializeDocument(doc));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->highlights, doc.highlights);
}

TEST(DocumentFileTest, DocumentsWithoutHighlightsAreWrittenAsBefore) {
    // No HIGHLIGHTS block at all, so the file is byte for byte what older versions wrote.
    const std::string bytes = serializeDocument({"abc", {{5, "x"}}});
    EXPECT_EQ(bytes, "BNOTE 1\nCURRENT 3\nabcVERSIONS 1\nVERSION 0 5 1\nx");
    EXPECT_EQ(bytes.find("HIGHLIGHTS"), std::string::npos);
}

TEST(DocumentFileTest, HighlightsAreWrittenAfterTheVersionsOneLineEach) {
    const std::string bytes = serializeDocument({"abc", {{5, "x"}}, {highlight(0, 1, 2, 3, 3), highlight(4, 0, 4, 9, 1)}});
    EXPECT_EQ(bytes,
              "BNOTE 1\nCURRENT 3\nabcVERSIONS 1\nVERSION 0 5 1\nx"
              "HIGHLIGHTS 2\n0 1 2 3 3\n4 0 4 9 1\n");
}

TEST(DocumentFileTest, FilesWithoutAHighlightsBlockStillParseWithNoHighlights) {
    auto parsed = parseDocument("BNOTE 1\nCURRENT 3\nabcVERSIONS 1\nVERSION 0 5 1\nx");
    ASSERT_TRUE(parsed.has_value());
    EXPECT_TRUE(parsed->highlights.empty());
}

TEST(DocumentFileTest, AnExplicitEmptyHighlightsBlockIsAccepted) {
    auto parsed = parseDocument("BNOTE 1\nCURRENT 0\nVERSIONS 0\nHIGHLIGHTS 0\n");
    ASSERT_TRUE(parsed.has_value());
    EXPECT_TRUE(parsed->highlights.empty());
}

TEST(DocumentFileTest, TextThatLooksLikeAHighlightsBlockIsNotMistakenForOne) {
    StoredDocument doc{"HIGHLIGHTS 1\n0 0 0 1 3\n", {{1, "HIGHLIGHTS 5\n"}}, {highlight(0, 2, 0, 4)}};
    auto parsed = parseDocument(serializeDocument(doc));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->current, doc.current);
    EXPECT_EQ(parsed->versions[0].text, "HIGHLIGHTS 5\n");
    EXPECT_EQ(parsed->highlights, doc.highlights);
}

namespace {

// A valid file with the given text after the versions block.
std::string withTail(const std::string& tail) {
    return "BNOTE 1\nCURRENT 0\nVERSIONS 0\n" + tail;
}

}  // namespace

TEST(DocumentFileTest, RejectsHighlightCountLargerThanTheLinesPresent) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 2\n0 0 0 1 3\n")).has_value());
}

TEST(DocumentFileTest, RejectsHugeHighlightCount) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 99999999999999999999\n")).has_value());
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 9000000000000000000\n0 0 0 1 3\n")).has_value());
}

TEST(DocumentFileTest, RejectsNegativeHighlightCount) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS -1\n")).has_value());
}

TEST(DocumentFileTest, RejectsMoreHighlightLinesThanTheCount) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1 3\n0 2 0 3 3\n")).has_value());
}

TEST(DocumentFileTest, RejectsTruncatedHighlightLine) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0")).has_value());
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1 3")).has_value());
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 1\n")).has_value());
}

TEST(DocumentFileTest, RejectsHighlightLineWithTooManyNumbers) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1 3 4\n")).has_value());
}

TEST(DocumentFileTest, RejectsNegativeHighlightPositions) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n-1 0 0 1 3\n")).has_value());
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 -1 0 1 3\n")).has_value());
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 -1 1 3\n")).has_value());
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 -1 3\n")).has_value());
}

TEST(DocumentFileTest, RejectsHugeHighlightPositions) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 99999999999999999999 3\n")).has_value());
}

TEST(DocumentFileTest, RejectsNonNumericHighlightPositions) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 a 0 1 3\n")).has_value());
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0,0,0,1\n")).has_value());
}

TEST(DocumentFileTest, RejectsHighlightThatEndsBeforeItStarts) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 5 0 2 3\n")).has_value());
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n3 0 1 9 3\n")).has_value());
}

TEST(DocumentFileTest, RejectsEmptyHighlight) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n2 3 2 3 3\n")).has_value());
}

TEST(DocumentFileTest, RejectsTrailingBytesAfterTheHighlightsBlock) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1 3\njunk")).has_value());
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 0\njunk")).has_value());
}

TEST(DocumentFileTest, RejectsAHighlightsBlockWithAWrongKeyword) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHT 1\n0 0 0 1 3\n")).has_value());
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS1\n0 0 0 1 3\n")).has_value());
}

TEST(DocumentFileTest, RejectsTwoHighlightsBlocks) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1 3\nHIGHLIGHTS 1\n0 0 0 1 3\n")).has_value());
}

// ---- highlight colors ----

TEST(DocumentFileTest, EveryHighlightColorRoundTrips) {
    for (std::int64_t color = 0; color <= 7; ++color) {
        SCOPED_TRACE(color);
        StoredDocument doc{"hello", {}, {highlight(0, 1, 0, 4, color)}};
        auto parsed = parseDocument(serializeDocument(doc));
        ASSERT_TRUE(parsed.has_value());
        EXPECT_EQ(parsed->highlights, doc.highlights);
    }
}

TEST(DocumentFileTest, HighlightsWithDifferentColorsRoundTripInOrder) {
    StoredDocument doc{"hello world", {}, {highlight(0, 0, 0, 5, 1), highlight(0, 5, 0, 8, 2), highlight(0, 9, 0, 11, 4)}};
    auto parsed = parseDocument(serializeDocument(doc));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->highlights, doc.highlights);
}

TEST(DocumentFileTest, TheColorIsTheFifthNumberOnTheLine) {
    EXPECT_EQ(serializeDocument({"abc", {}, {highlight(0, 1, 0, 2, 5)}}),
              "BNOTE 1\nCURRENT 3\nabcVERSIONS 0\nHIGHLIGHTS 1\n0 1 0 2 5\n");
}

TEST(DocumentFileTest, RejectsAColorAboveSeven) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1 8\n")).has_value());
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1 255\n")).has_value());
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1 99999999999999999999\n")).has_value());
}

TEST(DocumentFileTest, RejectsANegativeOrNonNumericColor) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1 -1\n")).has_value());
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1 red\n")).has_value());
}


TEST(DocumentFileTest, AcceptsTheLargestColor) {
    auto parsed = parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1 7\n"));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->highlights, (std::vector<StoredHighlight>{highlight(0, 0, 0, 1, 7)}));
}

// ---- files written by earlier versions ----
//
// Before highlights existed, a file ended after its versions. The first highlights had four numbers a
// line and no color; they were all drawn the same, in yellow. Both must still open, and the colors that
// older files lack are filled in with that yellow.

namespace {

// A file as the first version of highlights wrote it: four numbers on each highlight line.
const char* const kHighlightsWithoutColors =
    "BNOTE 1\nCURRENT 11\nhello worldVERSIONS 1\nVERSION 0 5 1\nx"
    "HIGHLIGHTS 2\n0 1 0 3\n0 6 1 0\n";

}  // namespace

TEST(DocumentFileLegacyTest, AFileWithNoHighlightsBlockAtAllStillOpens) {
    auto parsed = parseDocument("BNOTE 1\nCURRENT 3\nabcVERSIONS 1\nVERSION 0 5 1\nx");
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->current, "abc");
    EXPECT_TRUE(parsed->highlights.empty());
    ASSERT_EQ(parsed->versions.size(), 1u);
}

TEST(DocumentFileLegacyTest, HighlightLinesWithoutAColorOpenAsYellow) {
    auto parsed = parseDocument(kHighlightsWithoutColors);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->current, "hello world");
    EXPECT_EQ(parsed->highlights, (std::vector<StoredHighlight>{highlight(0, 1, 0, 3, 3), highlight(0, 6, 1, 0, 3)}));
}

TEST(DocumentFileLegacyTest, AFileMayMixLinesWithAndWithoutAColor) {
    auto parsed = parseDocument(withTail("HIGHLIGHTS 3\n0 0 0 1\n0 2 0 3 4\n0 4 0 5\n"));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->highlights,
              (std::vector<StoredHighlight>{highlight(0, 0, 0, 1, 3), highlight(0, 2, 0, 3, 4), highlight(0, 4, 0, 5, 3)}));
}

TEST(DocumentFileLegacyTest, AnOldFileIsWrittenInTheCurrentFormatWhenItIsSavedAgain) {
    auto parsed = parseDocument(kHighlightsWithoutColors);
    ASSERT_TRUE(parsed.has_value());
    const std::string rewritten = serializeDocument(*parsed);
    EXPECT_NE(rewritten.find("HIGHLIGHTS 2\n0 1 0 3 3\n0 6 1 0 3\n"), std::string::npos);
    auto again = parseDocument(rewritten);
    ASSERT_TRUE(again.has_value());
    EXPECT_EQ(again->highlights, parsed->highlights);
    EXPECT_EQ(again->current, parsed->current);
}

TEST(DocumentFileLegacyTest, AnOldLineWithoutAColorStillHasToBeWellFormed) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1")).has_value());       // no line end
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 1\n")).has_value());       // too few numbers
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n-1 0 0 1\n")).has_value());    // negative
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n2 3 2 3\n")).has_value());     // empty
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 5 0 2\n")).has_value());     // backwards
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1\njunk")).has_value()); // trailing bytes
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 2\n0 0 0 1\n")).has_value());     // missing line
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1 \n")).has_value());    // empty color
}

TEST(DocumentFileLegacyTest, ALineWithMoreThanFiveNumbersIsStillRejected) {
    EXPECT_FALSE(parseDocument(withTail("HIGHLIGHTS 1\n0 0 0 1 3 4\n")).has_value());
}
