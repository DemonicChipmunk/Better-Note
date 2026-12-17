#include <gtest/gtest.h>

#include <filesystem>
#include <string>

#include "bnote/app/uninstall.h"

TEST(UninstallTest, OnlyExactUNINstallConfirms) {
    EXPECT_TRUE(bnote::isUninstallConfirmed("UNINstall"));
    EXPECT_FALSE(bnote::isUninstallConfirmed(""));
    EXPECT_FALSE(bnote::isUninstallConfirmed("y"));
    EXPECT_FALSE(bnote::isUninstallConfirmed("uninstall"));
    EXPECT_FALSE(bnote::isUninstallConfirmed("UNINSTALL"));
    EXPECT_FALSE(bnote::isUninstallConfirmed("UNINstall "));
}

TEST(UninstallTest, FindsTheRunningExecutable) {
    const std::string path = bnote::currentExecutablePath();
    EXPECT_FALSE(path.empty());
    EXPECT_TRUE(std::filesystem::exists(path));
}
