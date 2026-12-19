#include "bnote/storage/version_number.h"

#include <gtest/gtest.h>

using bnote::parseVersionNumber;
using bnote::VersionNumber;

TEST(VersionNumberTest, ParsesThreeNumbers) {
    const auto version = parseVersionNumber("0.2.0");
    ASSERT_TRUE(version.has_value());
    EXPECT_EQ(*version, (VersionNumber{0, 2, 0}));
    EXPECT_EQ(parseVersionNumber("12.345.6789"), std::optional<VersionNumber>(VersionNumber{12, 345, 6789}));
}

TEST(VersionNumberTest, RejectsAnythingThatIsNotThreeWholeNumbers) {
    for (const char* text : {"", "0", "0.2", "0.2.0.1", "a.b.c", "1.2.x", "1..2", ".1.2", "1.2.", "-1.2.3", "1.-2.3",
                             "+1.2.3", " 1.2.3", "1.2.3 ", "1,2,3", "1.2.3-beta", "99999999999.0.0"}) {
        EXPECT_FALSE(parseVersionNumber(text).has_value()) << "'" << text << "'";
    }
}

TEST(VersionNumberTest, NumbersAreComparedAsNumbersNotText) {
    EXPECT_LT(*parseVersionNumber("0.9.0"), *parseVersionNumber("0.10.0"));
    EXPECT_LT(*parseVersionNumber("0.2.9"), *parseVersionNumber("0.2.10"));
    EXPECT_LT(*parseVersionNumber("0.99.99"), *parseVersionNumber("1.0.0"));
    EXPECT_LT(*parseVersionNumber("1.9.9"), *parseVersionNumber("2.0.0"));
}

TEST(VersionNumberTest, EqualVersionsAreEqual) {
    EXPECT_EQ(*parseVersionNumber("1.2.3"), *parseVersionNumber("1.2.3"));
    EXPECT_FALSE(*parseVersionNumber("1.2.3") < *parseVersionNumber("1.2.3"));
}

TEST(VersionNumberTest, TextRoundTrips) {
    for (const char* text : {"0.0.0", "0.2.0", "10.20.30"}) {
        EXPECT_EQ(bnote::toString(*parseVersionNumber(text)), text);
    }
}
