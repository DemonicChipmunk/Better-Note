#include "bnote/storage/settings.h"

#include <gtest/gtest.h>

using bnote::parseSettings;
using bnote::serializeSettings;
using bnote::Settings;

TEST(SettingsTest, NothingIsOnByDefault) {
    EXPECT_FALSE(Settings{}.autoUpgrade);
    EXPECT_FALSE(parseSettings("").autoUpgrade);
}

TEST(SettingsTest, ReadsTheAutoUpgradeSetting) {
    EXPECT_TRUE(parseSettings("auto-upgrade yes\n").autoUpgrade);
    EXPECT_FALSE(parseSettings("auto-upgrade no\n").autoUpgrade);
}

TEST(SettingsTest, RoundTrips) {
    EXPECT_TRUE(parseSettings(serializeSettings({true})).autoUpgrade);
    EXPECT_FALSE(parseSettings(serializeSettings({false})).autoUpgrade);
    EXPECT_EQ(serializeSettings({true}), "auto-upgrade yes\n");
    EXPECT_EQ(serializeSettings({false}), "auto-upgrade no\n");
}

TEST(SettingsTest, WindowsLineEndsAndBlankLinesAreFine) {
    EXPECT_TRUE(parseSettings("\r\n\r\nauto-upgrade yes\r\n\r\n").autoUpgrade);
}

TEST(SettingsTest, UnknownSettingsAndGarbageAreIgnored) {
    EXPECT_TRUE(parseSettings("theme dark\nauto-upgrade yes\n\x01\x02 junk\n").autoUpgrade);
    EXPECT_FALSE(parseSettings("theme dark\n\x01\x02 junk\nno equals sign\n").autoUpgrade);
}

TEST(SettingsTest, OnlyAnExactYesTurnsAutoUpgradeOn) {
    for (const char* line : {"auto-upgrade", "auto-upgrade ", "auto-upgrade YES", "auto-upgrade true", "auto-upgrade 1",
                             "auto-upgrade yes please", "auto-upgradeyes", " auto-upgrade yes"}) {
        EXPECT_FALSE(parseSettings(std::string(line) + "\n").autoUpgrade) << line;
    }
}

TEST(SettingsTest, TheLastLineForASettingWins) {
    EXPECT_TRUE(parseSettings("auto-upgrade no\nauto-upgrade yes\n").autoUpgrade);
    EXPECT_FALSE(parseSettings("auto-upgrade yes\nauto-upgrade no\n").autoUpgrade);
}

TEST(SettingsTest, ALastLineWithoutALineEndCounts) {
    EXPECT_TRUE(parseSettings("auto-upgrade yes").autoUpgrade);
}
