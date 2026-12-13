#include "bnote/storage/autosave_policy.h"

#include <gtest/gtest.h>

using bnote::AutosavePolicy;

TEST(AutosavePolicyTest, NotDueWithoutEdits) {
    AutosavePolicy p;
    EXPECT_FALSE(p.due(1000));
}

TEST(AutosavePolicyTest, DueTenSecondsAfterLastEdit) {
    AutosavePolicy p;
    p.noteEdit(100);
    EXPECT_FALSE(p.due(109));
    EXPECT_TRUE(p.due(110));
}

TEST(AutosavePolicyTest, ContinuousTypingDueAfter180SecondsFromFirstEdit) {
    AutosavePolicy p;
    p.noteEdit(100);
    for (std::int64_t t = 101; t < 280; t += 2) p.noteEdit(t);  // keeps typing
    EXPECT_FALSE(p.due(279));
    EXPECT_TRUE(p.due(280));
}

TEST(AutosavePolicyTest, SavedResetsBothDeadlines) {
    AutosavePolicy p;
    p.noteEdit(100);
    p.noteSaved();
    EXPECT_FALSE(p.due(500));
}

TEST(AutosavePolicyTest, EditAfterSaveStartsNewWindow) {
    AutosavePolicy p;
    p.noteEdit(100);
    p.noteSaved();
    p.noteEdit(300);
    EXPECT_FALSE(p.due(309));
    EXPECT_TRUE(p.due(310));
}
