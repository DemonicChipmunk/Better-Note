#include "bnote/storage/document_file.h"

#include <gtest/gtest.h>

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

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
    EXPECT_EQ(bytes, "BNOTE 2\nCURRENT 3\nabcVERSIONS 1\nVERSION 0 5 1\nx");
    EXPECT_EQ(bytes.find("HIGHLIGHTS"), std::string::npos);
}

TEST(DocumentFileTest, HighlightsAreWrittenAfterTheVersionsOneLineEach) {
    const std::string bytes = serializeDocument({"abc", {{5, "x"}}, {highlight(0, 1, 2, 3, 3), highlight(4, 0, 4, 9, 1)}});
    EXPECT_EQ(bytes,
              "BNOTE 2\nCURRENT 3\nabcVERSIONS 1\nVERSION 0 5 1\nx"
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
              "BNOTE 2\nCURRENT 3\nabcVERSIONS 0\nHIGHLIGHTS 1\n0 1 0 2 5\n");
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

// ---- the format number ----

namespace {

// A document in the current format, whose first line is replaced by `header`.
std::string withHeader(const std::string& header) {
    const std::string bytes = serializeDocument({"abc", {{5, "x"}}});
    return header + bytes.substr(bytes.find("CURRENT"));
}

}  // namespace

TEST(DocumentFileVersionTest, FilesStartWithTheirFormatNumberAndNothingElseBeforeTheText) {
    const std::string bytes = serializeDocument({"abc", {}});
    EXPECT_EQ(bytes.rfind("BNOTE 2\nCURRENT 3\n", 0), 0u);
    EXPECT_EQ(kFormatVersion, 2);
}

TEST(DocumentFileVersionTest, ThisProgramCanAlwaysOpenWhatItWrites) {
    EXPECT_FALSE(newerFormatOf(serializeDocument({"abc", {}})).has_value());
    const auto parsed = parseDocument(serializeDocument({"abc", {}}));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->format, kFormatVersion);
}

TEST(DocumentFileVersionTest, AFileSaysWhichFormatItWasInWhenOpened) {
    EXPECT_EQ(parseDocument("BNOTE 1\nCURRENT 3\nabcVERSIONS 0\n")->format, 1);
    EXPECT_EQ(parseDocument(serializeDocument({"abc", {}}))->format, 2);
}

TEST(DocumentFileVersionTest, AFileInANewerFormatIsRefusedAndSaysWhichFormatItIs) {
    const std::string bytes = withHeader("BNOTE 3\n");
    EXPECT_FALSE(parseDocument(bytes).has_value());
    EXPECT_EQ(newerFormatOf(bytes), std::optional<int>(3));
}

TEST(DocumentFileVersionTest, ANewerFormatIsRefusedHoweverMuchOfItLooksFamiliar) {
    // Nothing about a format this program does not know says it can be read safely, even when the
    // start of it looks just like what this program writes.
    const std::string additive = "BNOTE 9\nCURRENT 3\nabcVERSIONS 1\nVERSION 0 5 1\nx"
                                 "HIGHLIGHTS 1\n0 0 0 2 4\nSOMETHING FROM THE FUTURE 1\nmore\n";
    EXPECT_FALSE(parseDocument(additive).has_value());
    EXPECT_EQ(newerFormatOf(additive), std::optional<int>(9));
}

TEST(DocumentFileVersionTest, ANewerFileIsReportedEvenWhenTheRestOfItCannotBeRead) {
    // The first line is all a program needs to know it is too old, whatever the newer format puts after it.
    const std::string bytes = "BNOTE 7\n\x01\x02 not a layout this program knows";
    EXPECT_EQ(newerFormatOf(bytes), std::optional<int>(7));
    EXPECT_FALSE(parseDocument(bytes).has_value());
}

TEST(DocumentFileVersionTest, OnlyAFormatBeyondTheOnesThisProgramKnowsIsNewer) {
    EXPECT_FALSE(newerFormatOf(withHeader("BNOTE 1\n")).has_value());
    EXPECT_FALSE(newerFormatOf(withHeader("BNOTE " + std::to_string(kFormatVersion) + "\n")).has_value());
    EXPECT_EQ(newerFormatOf(withHeader("BNOTE " + std::to_string(kFormatVersion + 1) + "\n")),
              std::optional<int>(kFormatVersion + 1));
    EXPECT_EQ(newerFormatOf("BNOTE 2147483647\n"), std::optional<int>(2147483647));
}

TEST(DocumentFileVersionTest, FilesThatAreNotBnoteDocumentsAreNotReportedAsNewer) {
    EXPECT_FALSE(newerFormatOf("").has_value());
    EXPECT_FALSE(newerFormatOf("NOT A BNOTE FILE").has_value());
    EXPECT_FALSE(newerFormatOf("BNOTE 1\nCURRENT 0\nVERSIONS 0\n").has_value());
    EXPECT_FALSE(newerFormatOf("BNOTE 3").has_value());  // no line end
    EXPECT_FALSE(newerFormatOf("BNOTE x\n").has_value());
}

TEST(DocumentFileVersionTest, FormatNumbersThatMakeNoSenseAreDamaged) {
    for (const char* header : {"BNOTE 0\n", "BNOTE -2\n", "BNOTE x\n", "BNOTE \n", "BNOTE 2",
                               "BNOTE 99999999999999999999\n", "BNOTE 2147483648\n"}) {
        EXPECT_FALSE(parseDocument(withHeader(header)).has_value()) << header;
        EXPECT_FALSE(newerFormatOf(withHeader(header)).has_value()) << header;
    }
}

TEST(DocumentFileVersionTest, FormatOneHasNoLineAfterTheFormatNumber) {
    EXPECT_FALSE(parseDocument("BNOTE 1\nOLDEST 0.1.0\nCURRENT 3\nabcVERSIONS 0\n").has_value());
    EXPECT_TRUE(parseDocument("BNOTE 1\nCURRENT 3\nabcVERSIONS 0\n").has_value());
}

TEST(DocumentFileVersionTest, ALineOfOldestVersionFromADevelopmentBuildIsSkipped) {
    // Builds made before the format number alone was used wrote "OLDEST <version>" under "BNOTE 2".
    // No release did, but documents saved by those builds still have to open.
    const auto parsed = parseDocument(withHeader("BNOTE 2\nOLDEST 0.2.0\n"));
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(parsed->format, 2);
    EXPECT_EQ(parsed->current, "abc");
    EXPECT_TRUE(parseDocument(withHeader("BNOTE 2\nOLDEST 99.0.0\n")).has_value());  // whatever it says
    EXPECT_FALSE(parseDocument(withHeader("BNOTE 2\nOLDEST 0.2.0")).has_value());    // no line end
}

TEST(DocumentFileVersionTest, ExtraBytesAreStillRefusedInTheCurrentFormat) {
    EXPECT_FALSE(parseDocument(serializeDocument({"abc", {}}) + "junk").has_value());
}

// ---- the layout each format has, kept so that changing it cannot go unnoticed ----
//
// A file says only which format it is in, and a program refuses any format newer than the ones it
// knows. That is only as good as the person who last changed the layout and remembered to raise
// kFormatVersion. These tests make forgetting impossible: the exact bytes this program writes for one
// fixed document are listed below for each format, and the format in use has to match its entry byte
// for byte. Change what serializeDocument writes and the entry for the current format stops matching.
//
// To change the layout on purpose:
//   1. Raise kFormatVersion. Every change counts, including one that only adds to the end: a program
//      that does not know the new number refuses the file, which is what keeps it from misreading it.
//   2. Add an entry below for the new format.
//   3. Leave every existing entry exactly as it is. They are what earlier releases wrote, and the
//      last test checks that this program still opens each of them.

namespace {

struct WrittenLayout {
    int format;
    std::string bytes;
};

// The document the entries below hold: two versions and two highlights in different colors.
StoredDocument layoutFixture() {
    return StoredDocument{"hello world\nline two",
                          {{1700000000, "hello"}, {1700000100, "hello world"}},
                          {{0, 0, 0, 5, 3}, {1, 0, 1, 4, 1}}};
}

// One entry for each format, in order, starting from 1.
const std::vector<WrittenLayout>& writtenLayouts() {
    static const std::vector<WrittenLayout> layouts = {
        // Before documents recorded anything but "BNOTE 1". Highlights had no color then; they were
        // all yellow (3).
        {1,
         "BNOTE 1\nCURRENT 20\nhello world\nline twoVERSIONS 2\nVERSION 0 1700000000 5\nhello"
         "VERSION 1 1700000100 11\nhello worldHIGHLIGHTS 2\n0 0 0 5\n1 0 1 4\n"},
        {2,
         "BNOTE 2\nCURRENT 20\nhello world\nline twoVERSIONS 2\nVERSION 0 1700000000 5\nhello"
         "VERSION 1 1700000100 11\nhello worldHIGHLIGHTS 2\n0 0 0 5 3\n1 0 1 4 1\n"},
    };
    return layouts;
}

}  // namespace

TEST(DocumentFileLayoutTest, TheFormatInUseHasAnEntryAndWritesExactlyThatEntry) {
    const std::vector<WrittenLayout>& layouts = writtenLayouts();
    ASSERT_GE(kFormatVersion, 1);
    ASSERT_LE(static_cast<std::size_t>(kFormatVersion), layouts.size())
        << "No entry for format " << kFormatVersion << ". Add one (see the note above).";
    EXPECT_EQ(serializeDocument(layoutFixture()), layouts[kFormatVersion - 1].bytes)
        << "serializeDocument no longer writes what it did for format " << kFormatVersion
        << ". If the layout changed on purpose, raise kFormatVersion and add an entry (see the note above). "
        << "Do not edit the old one.";
}

TEST(DocumentFileLayoutTest, ThereIsOneEntryForEachFormatAndNoneBeyondTheCurrentOne) {
    const std::vector<WrittenLayout>& layouts = writtenLayouts();
    EXPECT_EQ(layouts.size(), static_cast<std::size_t>(kFormatVersion));
    for (std::size_t i = 0; i < layouts.size(); ++i) {
        EXPECT_EQ(layouts[i].format, static_cast<int>(i) + 1) << "entry " << i;
        EXPECT_EQ(layouts[i].bytes.rfind("BNOTE " + std::to_string(layouts[i].format) + "\n", 0), 0u)
            << "entry " << i;
    }
}

TEST(DocumentFileLayoutTest, ThisProgramStillOpensWhatEveryEarlierFormatWrote) {
    for (const WrittenLayout& layout : writtenLayouts()) {
        SCOPED_TRACE("format " + std::to_string(layout.format));
        const std::optional<StoredDocument> parsed = parseDocument(layout.bytes);
        ASSERT_TRUE(parsed.has_value());
        const StoredDocument expected = layoutFixture();
        EXPECT_EQ(parsed->format, layout.format);
        EXPECT_EQ(parsed->current, expected.current);
        ASSERT_EQ(parsed->versions.size(), expected.versions.size());
        for (std::size_t i = 0; i < expected.versions.size(); ++i) {
            EXPECT_EQ(parsed->versions[i].unixSeconds, expected.versions[i].unixSeconds);
            EXPECT_EQ(parsed->versions[i].text, expected.versions[i].text);
        }
        // Highlights from before they had colors come back yellow, as they were.
        ASSERT_EQ(parsed->highlights.size(), expected.highlights.size());
        EXPECT_EQ(parsed->highlights[0], (StoredHighlight{0, 0, 0, 5, 3}));
        EXPECT_EQ(parsed->highlights[1].startRow, 1);
        EXPECT_EQ(parsed->highlights[1].endCol, 4);
        EXPECT_EQ(parsed->highlights[1].color, layout.format == 1 ? 3 : 1);
    }
}
