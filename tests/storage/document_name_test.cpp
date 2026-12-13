#include "bnote/storage/document_store.h"

#include <gtest/gtest.h>

using bnote::validateInternalName;

TEST(DocumentNameTest, AcceptsPlainName) {
    EXPECT_FALSE(validateInternalName("notes").has_value());
}

TEST(DocumentNameTest, RejectsEmptyAndWhitespace) {
    EXPECT_TRUE(validateInternalName("").has_value());
    EXPECT_TRUE(validateInternalName("   ").has_value());
}

TEST(DocumentNameTest, RejectsPathCharacters) {
    for (const char* bad : {"a/b", "a\\b", "a:b", "a*b", "a?b", "a\"b", "a<b", "a>b", "a|b", "..", "."}) {
        EXPECT_TRUE(validateInternalName(bad).has_value()) << bad;
    }
}

TEST(DocumentNameTest, RejectsControlCharacters) {
    EXPECT_TRUE(validateInternalName(std::string("a\tb")).has_value());
    EXPECT_TRUE(validateInternalName(std::string("a\0b", 3)).has_value());
}

TEST(DocumentNameTest, TrimsBeforeChecking) {
    EXPECT_FALSE(validateInternalName("  notes  ").has_value());
    EXPECT_TRUE(validateInternalName(" .. ").has_value());
}

TEST(DocumentNameTest, RejectsReservedDeviceNames) {
    for (const char* bad : {"CON", "con", "nul.bnote", "Aux.txt", "PRN", "COM1", "lpt9", "com3.x"}) {
        EXPECT_TRUE(validateInternalName(bad).has_value()) << bad;
    }
    EXPECT_FALSE(validateInternalName("COM0").has_value());
    EXPECT_FALSE(validateInternalName("console").has_value());
}

TEST(DocumentNameTest, RejectsTrailingDot) {
    EXPECT_TRUE(validateInternalName("notes.").has_value());
}
