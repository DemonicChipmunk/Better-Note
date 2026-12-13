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
