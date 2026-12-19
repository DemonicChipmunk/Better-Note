#include <gtest/gtest.h>

#include <set>
#include <string>

#include "bnote/cli/controls.h"

TEST(ControlsTest, EverySectionHasTitleAndEntries) {
    for (const auto& section : bnote::controlSections()) {
        EXPECT_FALSE(section.title.empty());
        EXPECT_FALSE(section.entries.empty()) << section.title;
        for (const auto& entry : section.entries) {
            EXPECT_FALSE(entry.keys.empty()) << section.title;
            EXPECT_FALSE(entry.action.empty()) << section.title << ": " << entry.keys;
        }
    }
}

TEST(ControlsTest, SectionTitlesAreUnique) {
    std::set<std::string> titles;
    for (const auto& section : bnote::controlSections()) {
        EXPECT_TRUE(titles.insert(section.title).second) << section.title;
    }
}

TEST(ControlsTest, EditingListsTheMainKeys) {
    const std::string text = bnote::formatControls();
    EXPECT_NE(text.find("Editing:\n"), std::string::npos);
    EXPECT_NE(text.find("Ctrl+S"), std::string::npos);
    EXPECT_NE(text.find("Ctrl+Q"), std::string::npos);
    EXPECT_NE(text.find("Shift+Tab"), std::string::npos);
}

TEST(ControlsTest, EntriesAreAlignedWithinASection) {
    const std::string text = bnote::formatControls();
    // The "Editing" section starts with the Printable keys entry; its action starts
    // after the widest key name plus two spaces.
    std::size_t widest = 0;
    for (const auto& entry : bnote::controlSections().front().entries) {
        if (entry.keys.size() > widest) widest = entry.keys.size();
    }
    const std::string expectedStart = "  Printable keys" + std::string(widest - std::string("Printable keys").size() + 2, ' ') + "Insert text";
    EXPECT_NE(text.find(expectedStart), std::string::npos);
}

TEST(ControlsTest, EditingListsTheHighlightKey) {
    const auto& editing = bnote::controlSections().front();
    ASSERT_EQ(editing.title, "Editing");
    bool listed = false;
    for (const auto& entry : editing.entries) {
        if (entry.keys == "F4") {
            listed = true;
            EXPECT_NE(entry.action.find("ighlight"), std::string::npos);
        }
    }
    EXPECT_TRUE(listed);
}

TEST(ControlsTest, EditingListsBackspaceWithF4AsHowToRemoveAHighlight) {
    const auto& editing = bnote::controlSections().front();
    bool listed = false;
    for (const auto& entry : editing.entries) {
        if (entry.keys == "Backspace (with F4)") {
            listed = true;
            EXPECT_NE(entry.action.find("Remove"), std::string::npos);
        }
    }
    EXPECT_TRUE(listed);
}

TEST(ControlsTest, EditingListsTheColorKeysUsedWithF4) {
    const auto& editing = bnote::controlSections().front();
    bool listed = false;
    for (const auto& entry : editing.entries) {
        if (entry.keys == "r / g / b (with F4)") {
            listed = true;
            EXPECT_NE(entry.action.find("olor"), std::string::npos);
            EXPECT_NE(entry.action.find("Hold F4"), std::string::npos);
            EXPECT_NE(entry.action.find("press F4 first"), std::string::npos);
        }
    }
    EXPECT_TRUE(listed);
}

TEST(ControlsTest, EditingListsTheJumpKeysAndTheirColorFilter) {
    const auto& editing = bnote::controlSections().front();
    bool next = false;
    bool filter = false;
    for (const auto& entry : editing.entries) {
        if (entry.keys == "F3 / Shift+F3") {
            next = true;
            EXPECT_NE(entry.action.find("ighlight"), std::string::npos);
        }
        if (entry.keys == "r / g / b / a (with F3)") {
            filter = true;
            EXPECT_NE(entry.action.find("olor"), std::string::npos);
            EXPECT_NE(entry.action.find("Hold F3"), std::string::npos);
        }
    }
    EXPECT_TRUE(next);
    EXPECT_TRUE(filter);
}
