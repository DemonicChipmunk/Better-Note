#include "bnote/storage/document_file.h"

#include <gtest/gtest.h>

#include <string>

#include "bnote/version.h"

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

TEST(DocumentFileTest, DocumentsWithoutHighlightsHaveNoHighlightsBlock) {
    const std::string bytes = serializeDocument({"abc", {{5, "x"}}});
    EXPECT_EQ(bytes, "BNOTE 2\nOLDEST 0.2.0\nCURRENT 3\nabcVERSIONS 1\nVERSION 0 5 1\nx");
    EXPECT_EQ(bytes.find("HIGHLIGHTS"), std::string::npos);
}

TEST(DocumentFileTest, HighlightsAreWrittenAfterTheVersionsOneLineEach) {
    const std::string bytes = serializeDocument({"abc", {{5, "x"}}, {highlight(0, 1, 2, 3, 3), highlight(4, 0, 4, 9, 1)}});
    EXPECT_EQ(bytes,
              "BNOTE 2\nOLDEST 0.2.0\nCURRENT 3\nabcVERSIONS 1\nVERSION 0 5 1\nx"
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
              "BNOTE 2\nOLDEST 0.2.0\nCURRENT 3\nabcVERSIONS 0\nHIGHLIGHTS 1\n0 1 0 2 5\n");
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

// ---- the format version and the oldest bnote that can open a file ----

namespace {

// A document in the current format, whose header lines are replaced by `header`.
std::string withHeader(const std::string& header) {
    const std::string bytes = serializeDocument({"abc", {{5, "x"}}});
    return header + bytes.substr(bytes.find("CURRENT"));
}

}  // namespace

TEST(DocumentFileVersionTest, FilesStartWithTheirFormatAndTheOldestBnoteThatCanOpenThem) {
    const std::string bytes = serializeDocument({"abc", {}});
    EXPECT_EQ(bytes.rfind("BNOTE 2\nOLDEST 0.2.0\nCURRENT 3\n", 0), 0u);
    EXPECT_EQ(kFormatVersion, 2);
    EXPECT_STREQ(kOldestCompatibleVersion, "0.2.0");
}

TEST(DocumentFileVersionTest, ThisProgramCanAlwaysOpenWhatItWrites) {
    EXPECT_FALSE(versionNeededToOpen(serializeDocument({"abc", {}})).has_value());
    const auto parsed = parseDocument(serializeDocument({"abc", {}}));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->format, kFormatVersion);
}

TEST(DocumentFileVersionTest, AFileSaysWhichFormatItWasInWhenOpened) {
    EXPECT_EQ(parseDocument("BNOTE 1\nCURRENT 3\nabcVERSIONS 0\n")->format, 1);
    EXPECT_EQ(parseDocument(serializeDocument({"abc", {}}))->format, 2);
}

TEST(DocumentFileVersionTest, TheOldestVersionMayBeOlderThanOrTheSameAsThisProgram) {
    EXPECT_TRUE(parseDocument(withHeader("BNOTE 2\nOLDEST 0.1.0\n")).has_value());
    EXPECT_TRUE(parseDocument(withHeader("BNOTE 2\nOLDEST 0.0.0\n")).has_value());
    EXPECT_TRUE(parseDocument(withHeader(std::string("BNOTE 2\nOLDEST ") + kVersion + "\n")).has_value());
    EXPECT_FALSE(versionNeededToOpen(withHeader(std::string("BNOTE 2\nOLDEST ") + kVersion + "\n")).has_value());
}

TEST(DocumentFileVersionTest, AFileThatNeedsANewerBnoteIsRefusedAndSaysWhich) {
    const std::string bytes = withHeader("BNOTE 2\nOLDEST 9.9.9\n");
    EXPECT_FALSE(parseDocument(bytes).has_value());
    ASSERT_TRUE(versionNeededToOpen(bytes).has_value());
    EXPECT_EQ(*versionNeededToOpen(bytes), "9.9.9");
}

TEST(DocumentFileVersionTest, OnlyTheNextPatchReleaseCountsAsNewer) {
    EXPECT_TRUE(versionNeededToOpen(withHeader("BNOTE 2\nOLDEST 0.2.1\n")).has_value());
    EXPECT_TRUE(versionNeededToOpen(withHeader("BNOTE 2\nOLDEST 0.10.0\n")).has_value());
    EXPECT_TRUE(versionNeededToOpen(withHeader("BNOTE 2\nOLDEST 1.0.0\n")).has_value());
}

TEST(DocumentFileVersionTest, ANewerFileIsReportedEvenWhenTheRestOfItCannotBeRead) {
    // The header is all a program needs to know it is too old, whatever the newer format puts after it.
    EXPECT_EQ(versionNeededToOpen("BNOTE 7\nOLDEST 3.0.0\n\x01\x02 not a layout this program knows"),
              std::optional<std::string>("3.0.0"));
    EXPECT_FALSE(parseDocument("BNOTE 7\nOLDEST 3.0.0\n\x01\x02 not a layout this program knows").has_value());
}

TEST(DocumentFileVersionTest, FilesThatAreNotBnoteDocumentsNeedNoNewerVersion) {
    EXPECT_FALSE(versionNeededToOpen("").has_value());
    EXPECT_FALSE(versionNeededToOpen("NOT A BNOTE FILE").has_value());
    EXPECT_FALSE(versionNeededToOpen("BNOTE 1\nCURRENT 0\nVERSIONS 0\n").has_value());  // before versions were recorded
    EXPECT_FALSE(versionNeededToOpen("BNOTE 2\n").has_value());
    EXPECT_FALSE(versionNeededToOpen("BNOTE 2\nOLDEST soon\n").has_value());
}

TEST(DocumentFileVersionTest, AMissingOrBrokenOldestLineIsADamagedFile) {
    EXPECT_FALSE(parseDocument(withHeader("BNOTE 2\n")).has_value());
    EXPECT_FALSE(parseDocument(withHeader("BNOTE 2\nOLDEST\n")).has_value());
    EXPECT_FALSE(parseDocument(withHeader("BNOTE 2\nOLDEST 0.2\n")).has_value());
    EXPECT_FALSE(parseDocument(withHeader("BNOTE 2\nOLDEST -0.2.0\n")).has_value());
    EXPECT_FALSE(parseDocument(withHeader("BNOTE 2\nOLDEST 0.2.0 \n")).has_value());
    EXPECT_FALSE(parseDocument(withHeader("BNOTE 2\nOLDEST 0.2.0")).has_value());
}

TEST(DocumentFileVersionTest, FormatNumbersThatMakeNoSenseAreDamaged) {
    EXPECT_FALSE(parseDocument(withHeader("BNOTE 0\nOLDEST 0.2.0\n")).has_value());
    EXPECT_FALSE(parseDocument(withHeader("BNOTE -2\nOLDEST 0.2.0\n")).has_value());
    EXPECT_FALSE(parseDocument(withHeader("BNOTE x\nOLDEST 0.2.0\n")).has_value());
    EXPECT_FALSE(parseDocument(withHeader("BNOTE \nOLDEST 0.2.0\n")).has_value());
}

TEST(DocumentFileVersionTest, FormatOneHasNoOldestLineAndStillOpens) {
    // Every file saved before this line existed is format 1 and has none.
    EXPECT_FALSE(parseDocument("BNOTE 1\nOLDEST 0.1.0\nCURRENT 3\nabcVERSIONS 0\n").has_value());
    EXPECT_TRUE(parseDocument("BNOTE 1\nCURRENT 3\nabcVERSIONS 0\n").has_value());
}

TEST(DocumentFileVersionTest, ANewerFormatThatStaysCompatibleIsReadAndTheRestIgnored) {
    const std::string bytes = "BNOTE 9\nOLDEST 0.2.0\nCURRENT 3\nabcVERSIONS 1\nVERSION 0 5 1\nx"
                              "HIGHLIGHTS 1\n0 0 0 2 4\nSOMETHING FROM THE FUTURE 1\nmore\n";
    const auto parsed = parseDocument(bytes);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->format, 9);
    EXPECT_EQ(parsed->current, "abc");
    ASSERT_EQ(parsed->versions.size(), 1u);
    EXPECT_EQ(parsed->highlights, (std::vector<StoredHighlight>{highlight(0, 0, 0, 2, 4)}));
}

TEST(DocumentFileVersionTest, ANewerFormatWithNothingAfterTheVersionsIsReadToo) {
    const auto parsed = parseDocument("BNOTE 3\nOLDEST 0.2.0\nCURRENT 3\nabcVERSIONS 0\nsome new block\n");
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->format, 3);
    EXPECT_TRUE(parsed->highlights.empty());
}

TEST(DocumentFileVersionTest, ANewerFormatStillHasToStartWithTheLayoutThisProgramKnows) {
    EXPECT_FALSE(parseDocument("BNOTE 3\nOLDEST 0.2.0\nsurprise").has_value());
    EXPECT_FALSE(parseDocument("BNOTE 3\nOLDEST 0.2.0\nCURRENT 99\nabc").has_value());
}

TEST(DocumentFileVersionTest, ExtraBytesAreStillRefusedInTheCurrentFormat) {
    EXPECT_FALSE(parseDocument(serializeDocument({"abc", {}}) + "junk").has_value());
}
