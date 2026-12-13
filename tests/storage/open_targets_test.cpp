#include "bnote/storage/open_targets.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

using bnote::matchOpenTargets;

TEST(OpenTargetsTest, RecognisesInternalDocumentsByExtension) {
    EXPECT_TRUE(bnote::isInternalPath("C:\\docs\\notes.bnote"));
    EXPECT_TRUE(bnote::isInternalPath("C:\\docs\\NOTES.BNOTE"));
    EXPECT_FALSE(bnote::isInternalPath("C:\\docs\\notes.txt"));
    EXPECT_FALSE(bnote::isInternalPath("C:\\docs\\.bnote"));
}

TEST(OpenTargetsTest, DisplayNameDropsFolderAndInternalExtension) {
    EXPECT_EQ(bnote::displayName("C:\\docs\\notes.bnote"), "notes");
    EXPECT_EQ(bnote::displayName("C:\\work\\plan.txt"), "plan.txt");
}

TEST(OpenTargetsTest, MatchesInternalDocumentByName) {
    const auto found = matchOpenTargets("notes", {"C:\\int\\notes.bnote", "C:\\int\\other.bnote"}, {});
    ASSERT_EQ(found.size(), 1u);
    EXPECT_EQ(found[0].path, "C:\\int\\notes.bnote");
}

TEST(OpenTargetsTest, MatchesRecentExternalFileByFileNameOrFullPath) {
    const std::vector<std::string> recents{"D:\\out\\todo.txt"};
    EXPECT_EQ(matchOpenTargets("TODO.TXT", {}, recents).size(), 1u);
    EXPECT_EQ(matchOpenTargets("d:/out/todo.txt", {}, recents).size(), 1u);
    EXPECT_TRUE(matchOpenTargets("other.txt", {}, recents).empty());
}

TEST(OpenTargetsTest, SameFileListedTwiceAppearsOnce) {
    const auto found = matchOpenTargets("notes", {"C:\\int\\notes.bnote"}, {"C:\\int\\notes.bnote"});
    EXPECT_EQ(found.size(), 1u);
}

TEST(OpenTargetsTest, NameMatchingInternalAndExternalGivesBothChoices) {
    const auto found = matchOpenTargets("notes", {"C:\\int\\notes.bnote"}, {"D:\\out\\notes"});
    EXPECT_EQ(found.size(), 2u);
}
