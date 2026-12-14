#include "bnote/storage/recent_files.h"

#include <gtest/gtest.h>

#include <string>
#include <vector>

using bnote::kMaxRecentFiles;

TEST(RecentFilesTest, RoundTripsOnePathPerLine) {
    const std::vector<std::string> paths{"C:\\a.txt", "D:\\b.bnote"};
    EXPECT_EQ(bnote::parseRecentFiles(bnote::serializeRecentFiles(paths)), paths);
}

TEST(RecentFilesTest, ParseIgnoresBlankLinesAndCarriageReturns) {
    EXPECT_EQ(bnote::parseRecentFiles("C:\\a.txt\r\n\n\nD:\\b.txt\r\n"),
              (std::vector<std::string>{"C:\\a.txt", "D:\\b.txt"}));
}

TEST(RecentFilesTest, TouchPutsPathFirstAndReportsChange) {
    std::vector<std::string> recents{"C:\\a.txt", "C:\\b.txt"};
    EXPECT_TRUE(bnote::touchRecentFile(recents, "C:\\b.txt"));
    EXPECT_EQ(recents, (std::vector<std::string>{"C:\\b.txt", "C:\\a.txt"}));
    EXPECT_FALSE(bnote::touchRecentFile(recents, "c:\\B.TXT"));  // already first
}

TEST(RecentFilesTest, ForgetRemovesPathWhateverItsCase) {
    std::vector<std::string> recents{"C:\\a.txt", "C:\\b.txt"};
    EXPECT_TRUE(bnote::forgetRecentFile(recents, "c:\\A.TXT"));
    EXPECT_EQ(recents, (std::vector<std::string>{"C:\\b.txt"}));
    EXPECT_FALSE(bnote::forgetRecentFile(recents, "C:\\a.txt"));
}

TEST(RecentFilesTest, ListIsCappedAtTheLimit) {
    std::vector<std::string> recents;
    for (std::size_t i = 0; i < kMaxRecentFiles + 5; ++i) {
        bnote::touchRecentFile(recents, "C:\\f" + std::to_string(i) + ".txt");
    }
    EXPECT_EQ(recents.size(), kMaxRecentFiles);
    EXPECT_EQ(recents.front(), "C:\\f" + std::to_string(kMaxRecentFiles + 4) + ".txt");
}
