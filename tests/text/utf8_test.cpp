#include <gtest/gtest.h>

#include <string>
#include <vector>

#include "bnote/text/utf8.h"

using bnote::byteOffset;
using bnote::codePointCount;
using bnote::codePointWidth;
using bnote::displayWidth;
using bnote::encodeUtf8;
using bnote::toCodePoints;

TEST(Utf8Test, EncodesAsciiAsOneByte) {
    EXPECT_EQ(encodeUtf8(U'A'), "A");
}

TEST(Utf8Test, EncodesTwoThreeAndFourByteSequences) {
    EXPECT_EQ(encodeUtf8(U'é'), "\xC3\xA9");             // é
    EXPECT_EQ(encodeUtf8(U'中'), "\xE4\xB8\xAD");         // 中
    EXPECT_EQ(encodeUtf8(U'\U0001F600'), "\xF0\x9F\x98\x80"); // 😀
}

TEST(Utf8Test, DecodesCodePointsFromText) {
    EXPECT_EQ(toCodePoints("a\xC3\xA9"), (std::vector<char32_t>{U'a', U'é'}));
}

TEST(Utf8Test, CountsCodePointsNotBytes) {
    EXPECT_EQ(codePointCount(""), 0u);
    EXPECT_EQ(codePointCount("abc"), 3u);
    EXPECT_EQ(codePointCount("a\xC3\xA9\xE4\xB8\xAD\xF0\x9F\x98\x80"), 4u);
}

TEST(Utf8Test, ByteOffsetOfCodePointIndex) {
    const std::string text = "a\xC3\xA9\xE4\xB8\xAD"; // a é 中
    EXPECT_EQ(byteOffset(text, 0), 0u);
    EXPECT_EQ(byteOffset(text, 1), 1u);
    EXPECT_EQ(byteOffset(text, 2), 3u);
    EXPECT_EQ(byteOffset(text, 3), 6u);
    EXPECT_EQ(byteOffset(text, 99), text.size());
}

TEST(Utf8Test, AsciiAndCjkAndEmojiWidths) {
    EXPECT_EQ(codePointWidth(U'a'), 1);
    EXPECT_EQ(codePointWidth(U'é'), 1);
    EXPECT_EQ(codePointWidth(U'中'), 2);
    EXPECT_EQ(codePointWidth(U'\U0001F600'), 2);
}

TEST(Utf8Test, CombiningMarksHaveZeroWidth) {
    EXPECT_EQ(codePointWidth(U'́'), 0);
}

TEST(Utf8Test, DisplayWidthOfLeadingCodePoints) {
    const std::string text = "a\xE4\xB8\xAD" "b"; // a 中 b
    EXPECT_EQ(displayWidth(text, 0), 0u);
    EXPECT_EQ(displayWidth(text, 1), 1u);
    EXPECT_EQ(displayWidth(text, 2), 3u);
    EXPECT_EQ(displayWidth(text, 3), 4u);
}

TEST(Utf8Test, CodePointsWithinWidthStopsBeforeCharacterThatDoesNotFit) {
    EXPECT_EQ(bnote::codePointsWithinWidth("ab\xE4\xB8\xAD", 2), 2u);
    EXPECT_EQ(bnote::codePointsWithinWidth("ab\xE4\xB8\xAD", 3), 2u);
    EXPECT_EQ(bnote::codePointsWithinWidth("ab\xE4\xB8\xAD", 4), 3u);
    EXPECT_EQ(bnote::codePointsWithinWidth("abc", 99), 3u);
}

TEST(Utf8Test, DisplaySliceKeepsCellsInsideRange) {
    EXPECT_EQ(bnote::displaySlice("abcdefghij", 6, 5), "ghij");
    EXPECT_EQ(bnote::displaySlice("abc", 0, 10), "abc");
    EXPECT_EQ(bnote::displaySlice("abc", 5, 2), "");
}

TEST(Utf8Test, CombiningSequenceCountsAsOneColumn) {
    const std::string text = "e\xCC\x81"; // e + combining acute accent
    EXPECT_EQ(displayWidth(text, 2), 1u);
}
