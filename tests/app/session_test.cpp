#include "bnote/app/session.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <memory>
#include <set>
#include <string>

#include "bnote/render/renderer.h"
#include "bnote/storage/document_file.h"
#include "bnote/storage/document_store.h"
#include "bnote/storage/open_targets.h"
#include "bnote/text/utf8.h"
#include "bnote/version.h"
#include "../support/environment.h"
#include "../support/ranges.h"

namespace {

using bnote::KeyEvent;
using bnote::KeyType;
using bnote::SaveTarget;
using bnote::Session;
using bnote::SessionMode;

const std::string kDefaultDir = "C:\\work";

class FakeStore : public bnote::DocumentStore {
public:
    bool exists(const std::string& path) const override { return files.count(path) != 0; }
    bool read(const std::string& path, std::string& bytes) const override {
        auto it = files.find(path);
        if (it == files.end()) return false;
        bytes = it->second;
        return true;
    }
    bool remove(const std::string& path) override {
        return files.erase(path) > 0;
    }
    bool tryLock(const std::string& path) override { return locks.insert(path).second; }
    void unlock(const std::string& path) override { locks.erase(path); }
    bool write(const std::string& path, const std::string& bytes) override {
        ++writes;
        if (failWrites || failingPaths.count(path) != 0) return false;
        files[path] = bytes;
        return true;
    }

    std::map<std::string, std::string> files;
    std::set<std::string> locks;
    bool failWrites = false;
    std::set<std::string> failingPaths;  // writes to these fail, others succeed
    int writes = 0;
};

// Points the storage folder at a temporary folder so internalPathFor never touches the
// user's real profile, and restores it afterwards.
class SessionTest : public ::testing::Test {
protected:
    void SetUp() override {
        oldStorageRoot_ = bnote_test::getEnv(bnote_test::storageEnvName());
        const std::filesystem::path dir =
            std::filesystem::temp_directory_path() / "bnote_session_test";
        std::filesystem::create_directories(dir);
        bnote_test::setEnv(bnote_test::storageEnvName(), dir.string());
    }
    void TearDown() override {
        bnote_test::setEnv(bnote_test::storageEnvName(), oldStorageRoot_);
    }

    std::string pathFor(const std::string& name) {
        std::optional<std::string> path = bnote::internalPathFor(name);
        EXPECT_TRUE(path.has_value());
        return path.value_or("");
    }

    void press(KeyType type, char32_t ch = U'\0') { session.handle(KeyEvent{type, ch}); }
    void type(const std::string& text) {
        for (char32_t cp : bnote::toCodePoints(text)) press(KeyType::Char, cp);
    }
    // Saves a new document internally under `name`.
    void saveAs(const std::string& name) {
        press(KeyType::Save);
        type(name);
        press(KeyType::Save);
    }
    std::string editorText() const { return session.editor().text(); }

    std::optional<std::string> oldStorageRoot_;
    FakeStore store;
    std::int64_t now = 1000;
    Session session{store, [this] { return now; }, kDefaultDir};
};

}  // namespace

TEST_F(SessionTest, StartsEditingWithNoMessage) {
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(session.message(), "");
    EXPECT_FALSE(session.quitRequested());
    EXPECT_EQ(session.history().size(), 0u);
}

TEST_F(SessionTest, EditingKeysReachTheEditor) {
    type("ab");
    press(KeyType::Enter);
    type("c");
    EXPECT_EQ(editorText(), "ab\nc");
}

TEST_F(SessionTest, CtrlSOnNewDocumentOpensInternalPrompt) {
    type("hi");
    press(KeyType::Save);
    EXPECT_EQ(session.mode(), SessionMode::NamePrompt);
    EXPECT_EQ(session.promptTarget(), SaveTarget::Internal);
    EXPECT_EQ(session.prompt(), "");
    EXPECT_EQ(store.writes, 0);
}

TEST_F(SessionTest, TypingInPromptBuildsName) {
    type("hi");
    press(KeyType::Save);
    type("notes");
    EXPECT_EQ(session.prompt(), "notes");
    press(KeyType::Backspace);
    EXPECT_EQ(session.prompt(), "note");
    EXPECT_EQ(editorText(), "hi");  // prompt keys never reach the editor
}

TEST_F(SessionTest, EnterInPromptConfirmsLikeCtrlS) {
    const std::string path = pathFor("enternotes");
    type("hello");
    press(KeyType::Save);
    type("enternotes");
    press(KeyType::Enter);
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(session.message(), "Saved");
    EXPECT_EQ(store.files.count(path), 1u);
    EXPECT_EQ(editorText(), "hello");  // Enter never reached the editor
}

TEST_F(SessionTest, CtrlSInPromptSavesFileAndSetsMessage) {
    type("hello");
    saveAs("notes");
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(session.message(), "Saved");
    const std::string path = pathFor("notes");
    EXPECT_NE(path.find("notes.bnote"), std::string::npos);
    ASSERT_EQ(store.files.count(path), 1u);
    std::optional<bnote::StoredDocument> doc = bnote::parseDocument(store.files[path]);
    ASSERT_TRUE(doc.has_value());
    EXPECT_EQ(doc->current, "hello");
    ASSERT_EQ(doc->versions.size(), 1u);
    EXPECT_EQ(doc->versions[0].text, "hello");
    EXPECT_EQ(doc->versions[0].unixSeconds, 1000);
    EXPECT_EQ(session.history().size(), 1u);
}

TEST_F(SessionTest, NameIsTrimmedBeforeSaving) {
    type("x");
    saveAs("  notes  ");
    EXPECT_EQ(store.files.count(pathFor("notes")), 1u);
}

TEST_F(SessionTest, CtrlSOnSavedDocumentSavesWithoutPrompt) {
    type("a");
    saveAs("notes");
    type("b");
    press(KeyType::Save);
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(session.message(), "Saved");
    EXPECT_EQ(store.writes, 2);
    std::optional<bnote::StoredDocument> doc = bnote::parseDocument(store.files[pathFor("notes")]);
    ASSERT_TRUE(doc.has_value());
    EXPECT_EQ(doc->current, "ab");
    EXPECT_EQ(doc->versions.size(), 2u);
}

TEST_F(SessionTest, EscCancelsPrompt) {
    type("a");
    press(KeyType::Save);
    type("notes");
    press(KeyType::Escape);
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(store.writes, 0);
    EXPECT_EQ(editorText(), "a");
    // The next save prompts again, with an empty name.
    press(KeyType::Save);
    EXPECT_EQ(session.mode(), SessionMode::NamePrompt);
    EXPECT_EQ(session.prompt(), "");
}

TEST_F(SessionTest, DuplicateInternalNameIsRefused) {
    const std::string path = pathFor("notes");
    store.files[path] = "existing";
    type("new text");
    saveAs("notes");
    EXPECT_NE(session.message().find("already exists"), std::string::npos);
    EXPECT_EQ(store.files[path], "existing");
    EXPECT_EQ(store.writes, 0);
    EXPECT_EQ(session.mode(), SessionMode::NamePrompt);
}

TEST_F(SessionTest, InvalidNameIsRefusedAndPromptStaysOpen) {
    type("x");
    saveAs("a/b");
    EXPECT_EQ(session.mode(), SessionMode::NamePrompt);
    EXPECT_FALSE(session.message().empty());
    EXPECT_EQ(store.writes, 0);
}

TEST_F(SessionTest, F12OpensExternalPromptWithDefaultFolder) {
    press(KeyType::SaveExternal);
    EXPECT_EQ(session.mode(), SessionMode::NamePrompt);
    EXPECT_EQ(session.promptTarget(), SaveTarget::External);
    EXPECT_EQ(session.prompt(), "C:\\work\\");
}

TEST_F(SessionTest, DefaultFolderGetsExactlyOneTrailingSeparator) {
    Session other(store, [] { return std::int64_t{0}; }, "C:\\work\\\\");
    other.handle(KeyEvent{KeyType::SaveExternal});
    EXPECT_EQ(other.prompt(), "C:\\work\\");
}

TEST_F(SessionTest, ExternalSaveWritesOnlyText) {
    type("line1");
    press(KeyType::Enter);
    type("line2");
    press(KeyType::SaveExternal);
    type("out.txt");
    press(KeyType::Save);
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(session.message(), "Saved");
    ASSERT_EQ(store.files.count("C:\\work\\out.txt"), 1u);
    EXPECT_EQ(store.files["C:\\work\\out.txt"], "line1\nline2");
    EXPECT_EQ(session.history().size(), 0u);
}

TEST_F(SessionTest, ExternalDocumentSavesInPlaceWithCtrlSAndF12) {
    type("a");
    press(KeyType::SaveExternal);
    type("out.txt");
    press(KeyType::Save);
    type("b");
    press(KeyType::Save);
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(store.files["C:\\work\\out.txt"], "ab");
    type("c");
    press(KeyType::SaveExternal);
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(store.files["C:\\work\\out.txt"], "abc");
    EXPECT_EQ(store.files.size(), 1u);
}

TEST_F(SessionTest, ExternalDocumentDoesNotAutosave) {
    type("a");
    press(KeyType::SaveExternal);
    type("out.txt");
    press(KeyType::Save);
    type("b");
    now += 1000;
    session.tick();
    EXPECT_EQ(store.files["C:\\work\\out.txt"], "a");
}

TEST_F(SessionTest, WriteFailureKeepsDocumentDirtyAndAddsNoVersion) {
    type("a");
    saveAs("notes");
    store.failWrites = true;
    type("b");
    press(KeyType::Save);
    EXPECT_EQ(session.history().size(), 1u);
    EXPECT_NE(session.message().find("Could not save"), std::string::npos);
    // Still dirty: quitting warns first.
    press(KeyType::Quit);
    EXPECT_FALSE(session.quitRequested());
    // Once writes work again, the next save records the edit.
    store.failWrites = false;
    press(KeyType::Save);
    EXPECT_EQ(session.history().size(), 2u);
}

TEST_F(SessionTest, WriteFailureOnFirstSaveAddsNoVersion) {
    store.failWrites = true;
    type("a");
    saveAs("notes");
    EXPECT_EQ(session.history().size(), 0u);
    EXPECT_NE(session.message().find("Could not save"), std::string::npos);
    EXPECT_TRUE(store.files.empty());
}

TEST_F(SessionTest, SaveAddsVersionOnlyWhenTextChanged) {
    type("a");
    saveAs("notes");
    press(KeyType::Save);
    EXPECT_EQ(session.history().size(), 1u);
    EXPECT_EQ(session.message(), "Saved");
}

TEST_F(SessionTest, AutosaveRunsTenSecondsAfterEdit) {
    type("a");
    saveAs("notes");
    const int writesAfterFirstSave = store.writes;
    now = 2000;
    type("b");
    now = 2009;
    session.tick();
    EXPECT_EQ(store.writes, writesAfterFirstSave);
    now = 2010;
    session.tick();
    EXPECT_EQ(store.writes, writesAfterFirstSave + 1);
    // The text is saved, but a change this small is not a new version (see SessionVersionTest).
    EXPECT_EQ(bnote::parseDocument(store.files[pathFor("notes")])->current, "ab");
    EXPECT_EQ(session.history().size(), 1u);
    // Nothing left to save.
    now = 3000;
    session.tick();
    EXPECT_EQ(store.writes, writesAfterFirstSave + 1);
}

TEST_F(SessionTest, FailedAutosaveRetriesAfterIdleIntervalNotEveryTick) {
    type("a");
    saveAs("notes");
    store.failWrites = true;
    now = 2000;
    type("b");
    now = 2010;
    session.tick();
    const int writes = store.writes;
    EXPECT_NE(session.message().find("Could not save"), std::string::npos);
    session.tick();
    now = 2015;
    session.tick();
    EXPECT_EQ(store.writes, writes);
    store.failWrites = false;
    now = 2020;
    session.tick();
    EXPECT_EQ(store.writes, writes + 1);
    EXPECT_EQ(bnote::parseDocument(store.files[pathFor("notes")])->current, "ab");
}

TEST_F(SessionTest, UnnamedDocumentDoesNotAutosave) {
    type("a");
    now += 1000;
    session.tick();
    EXPECT_EQ(store.writes, 0);
    EXPECT_EQ(session.mode(), SessionMode::Editing);
}

TEST_F(SessionTest, CtrlROpensHistoryAtNewestVersion) {
    type("a");
    saveAs("notes");
    type("b");
    press(KeyType::Save);
    press(KeyType::History);
    EXPECT_EQ(session.mode(), SessionMode::History);
    EXPECT_EQ(session.historySelection(), 1u);
    press(KeyType::Down);  // older
    EXPECT_EQ(session.historySelection(), 0u);
    press(KeyType::Down);  // clamps at the oldest
    EXPECT_EQ(session.historySelection(), 0u);
    press(KeyType::Up);  // newer
    press(KeyType::Up);  // clamps at the newest
    EXPECT_EQ(session.historySelection(), 1u);
}

TEST_F(SessionTest, TKeyTogglesWholeTextInHistory) {
    type("a");
    saveAs("notes");
    type("b");
    press(KeyType::Save);
    press(KeyType::History);
    EXPECT_FALSE(session.historyShowsWholeText());
    press(KeyType::Char, U't');
    EXPECT_TRUE(session.historyShowsWholeText());
    EXPECT_EQ(session.mode(), SessionMode::History);
    EXPECT_EQ(editorText(), "ab");
    press(KeyType::Char, U'T');
    EXPECT_FALSE(session.historyShowsWholeText());
}

TEST_F(SessionTest, TabFocusesTextColumnAndDownScrollsItWithinItsLimit) {
    session.setScreenSize(10, 80);  // editor area is 8 rows
    type("line0");
    for (int i = 1; i < 20; ++i) {
        press(KeyType::Enter);
        type("line" + std::to_string(i));
    }
    saveAs("notes");
    press(KeyType::History);
    press(KeyType::Char, U't');  // whole text: 20 lines
    press(KeyType::Tab);
    EXPECT_EQ(session.historyPane(), bnote::HistoryPane::Text);
    for (int i = 0; i < 30; ++i) press(KeyType::Down);
    EXPECT_EQ(session.historyScroll(), 12u);  // 20 lines, 8 shown: the last line is at the bottom
    EXPECT_EQ(session.historySelection(), 0u);  // the version list is unchanged
    press(KeyType::Up);
    EXPECT_EQ(session.historyScroll(), 11u);
    press(KeyType::Tab);
    press(KeyType::Down);  // back on the list, Down selects an older version (there is none)
    EXPECT_EQ(session.historyScroll(), 11u);
}

TEST_F(SessionTest, HistoryKeysNeverReachTheEditor) {
    type("a");
    saveAs("notes");
    press(KeyType::History);
    type("x");
    press(KeyType::Enter);
    press(KeyType::Backspace);
    press(KeyType::Escape);
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(editorText(), "a");
}

TEST_F(SessionTest, RevertAddsNewVersionAndRestoresText) {
    type("old");
    saveAs("notes");
    press(KeyType::Backspace);
    press(KeyType::Backspace);
    press(KeyType::Backspace);
    type("new");
    press(KeyType::Save);
    ASSERT_EQ(session.history().size(), 2u);
    press(KeyType::History);
    press(KeyType::Down);
    press(KeyType::Char, U'r');
    EXPECT_EQ(editorText(), "old");
    EXPECT_EQ(session.history().size(), 3u);
    EXPECT_EQ(session.history().at(2).text, "old");
    EXPECT_EQ(session.history().at(1).text, "new");
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    std::optional<bnote::StoredDocument> doc = bnote::parseDocument(store.files[pathFor("notes")]);
    ASSERT_TRUE(doc.has_value());
    EXPECT_EQ(doc->current, "old");
    EXPECT_EQ(doc->versions.size(), 3u);
    // The restored text counts as saved.
    press(KeyType::Quit);
    EXPECT_TRUE(session.quitRequested());
}

TEST_F(SessionTest, RevertKeepsUnsavedEditsAsAVersion) {
    type("a");
    saveAs("notes");
    type("b");  // unsaved
    press(KeyType::History);
    press(KeyType::Char, U'r');
    EXPECT_EQ(editorText(), "a");
    ASSERT_EQ(session.history().size(), 3u);
    EXPECT_EQ(session.history().at(1).text, "ab");
    EXPECT_EQ(session.history().at(2).text, "a");
}

TEST_F(SessionTest, CtrlQWithUnsavedChangesWarnsFirst) {
    type("a");
    press(KeyType::Quit);
    EXPECT_FALSE(session.quitRequested());
    EXPECT_FALSE(session.message().empty());
    press(KeyType::Quit);
    EXPECT_TRUE(session.quitRequested());
}

TEST_F(SessionTest, CtrlQWarningResetsAfterAnotherKey) {
    type("a");
    press(KeyType::Quit);
    type("b");
    press(KeyType::Quit);
    EXPECT_FALSE(session.quitRequested());
}

TEST_F(SessionTest, CtrlQOnCleanDocumentQuits) {
    press(KeyType::Quit);
    EXPECT_TRUE(session.quitRequested());
}

TEST_F(SessionTest, CtrlQOnInternalDocumentWarnsThenSavesAndQuits) {
    type("a");
    saveAs("notes");
    const int writes = store.writes;
    type("b");
    press(KeyType::Quit);
    EXPECT_FALSE(session.quitRequested());
    EXPECT_EQ(session.message(), "Unsaved changes. Press Ctrl+Q again to quit.");
    EXPECT_EQ(store.writes, writes);  // the first press neither saves nor quits
    press(KeyType::Quit);
    EXPECT_TRUE(session.quitRequested());
    EXPECT_EQ(session.history().size(), 2u);
    EXPECT_EQ(session.history().at(1).text, "ab");
}

TEST_F(SessionTest, CtrlQSaveFailureOnSecondPressKeepsRunning) {
    type("a");
    saveAs("notes");
    type("b");
    store.failWrites = true;
    press(KeyType::Quit);
    press(KeyType::Quit);
    EXPECT_FALSE(session.quitRequested());
    EXPECT_NE(session.message().find("Could not save"), std::string::npos);
    EXPECT_EQ(session.history().size(), 1u);
}

TEST_F(SessionTest, CtrlQOnExternalDocumentQuitsOnSecondPressWithoutSaving) {
    type("a");
    press(KeyType::SaveExternal);
    type("out.txt");
    press(KeyType::Save);
    type("b");
    const int writes = store.writes;
    press(KeyType::Quit);
    EXPECT_FALSE(session.quitRequested());
    press(KeyType::Quit);
    EXPECT_TRUE(session.quitRequested());
    EXPECT_EQ(store.writes, writes);
    EXPECT_EQ(store.files["C:\\work\\out.txt"], "a");
}

TEST_F(SessionTest, SetScreenSizeGivesEditorAllRowsButTheStatusAndShortcutRows) {
    session.setScreenSize(10, 20);
    EXPECT_EQ(session.editor().viewport().height(), 8u);
    EXPECT_EQ(session.editor().viewport().width(), 20u);
    type(std::string(25, 'x'));
    const bnote::Layout layout = session.editor().layout();
    const auto& rows = layout.rows();
    ASSERT_EQ(rows.size(), 2u);  // wraps at the new width, not the default 80
    EXPECT_EQ(rows[0].text, std::string(20, 'x'));
    EXPECT_EQ(rows[1].text, std::string(5, 'x'));
}

TEST_F(SessionTest, SetScreenSizeWithOneRowKeepsOneEditorRow) {
    session.setScreenSize(1, 30);
    EXPECT_EQ(session.editor().viewport().height(), 1u);
    EXPECT_EQ(session.editor().viewport().width(), 30u);
}

TEST_F(SessionTest, ExternalSaveRefusesInternalDocumentExtension) {
    type("text");
    press(KeyType::SaveExternal);
    type("journal.BNote");
    press(KeyType::Save);
    EXPECT_EQ(session.mode(), SessionMode::NamePrompt);
    EXPECT_EQ(session.message(), "Refusing to overwrite an internal document.");
    EXPECT_EQ(store.writes, 0);
}

TEST_F(SessionTest, ExternalSaveAsksBeforeOverwritingExistingFile) {
    const std::string path = "C:\\work\\out.txt";
    store.files[path] = "old";
    type("new");
    press(KeyType::SaveExternal);
    type("out.txt");
    press(KeyType::Save);
    EXPECT_EQ(session.mode(), SessionMode::NamePrompt);
    EXPECT_EQ(session.message(), "File exists. Press F2 again to overwrite.");
    EXPECT_EQ(store.files[path], "old");
    EXPECT_EQ(store.writes, 0);

    press(KeyType::Enter);  // second confirm on the same path writes it
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(session.message(), "Saved");
    EXPECT_EQ(store.files[path], "new");
}

TEST_F(SessionTest, TypingOrEscClearsPendingOverwrite) {
    const std::string path = "C:\\work\\out.txt";
    store.files[path] = "old";
    type("new");
    press(KeyType::SaveExternal);
    type("out.txt");
    press(KeyType::Save);  // warns
    type("x");
    press(KeyType::Backspace);  // same path again, but the warning was cleared
    press(KeyType::Save);
    EXPECT_EQ(session.mode(), SessionMode::NamePrompt);
    EXPECT_EQ(session.message(), "File exists. Press F2 again to overwrite.");
    EXPECT_EQ(store.files[path], "old");

    press(KeyType::Escape);
    press(KeyType::SaveExternal);
    type("out.txt");
    press(KeyType::Save);  // warns again after Esc
    EXPECT_EQ(session.mode(), SessionMode::NamePrompt);
    EXPECT_EQ(store.files[path], "old");
    EXPECT_EQ(store.writes, 0);
}

TEST_F(SessionTest, ExternalSaveRefusesInternalExtensionWithTrailingDotOrSpace) {
    type("text");
    for (const std::string name : {"journal.bnote.", "journal.bnote "}) {
        press(KeyType::SaveExternal);
        type(name);
        press(KeyType::Save);
        EXPECT_EQ(session.mode(), SessionMode::NamePrompt) << name;
        EXPECT_EQ(session.message(), "Refusing to overwrite an internal document.") << name;
        press(KeyType::Escape);
    }
    EXPECT_EQ(store.writes, 0);
}

TEST_F(SessionTest, OverwriteCheckUsesPathWithoutTrailingDots) {
    const std::string path = "C:\\work\\out.txt";
    store.files[path] = "old";
    type("new");
    press(KeyType::SaveExternal);
    type("out.txt..");
    press(KeyType::Save);
    EXPECT_EQ(session.message(), "File exists. Press F2 again to overwrite.");
    EXPECT_EQ(store.files[path], "old");
    press(KeyType::Save);
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(store.files[path], "new");
    EXPECT_EQ(store.files.size(), 1u);
}

TEST_F(SessionTest, CtrlCWithoutSelectionQuitsWhenClean) {
    press(KeyType::Copy);
    EXPECT_TRUE(session.quitRequested());
}

TEST_F(SessionTest, CtrlCWithUnsavedChangesAsksBeforeExiting) {
    type("draft");
    press(KeyType::Copy);
    EXPECT_FALSE(session.quitRequested());
    EXPECT_EQ(session.mode(), SessionMode::ConfirmExit);
}

TEST_F(SessionTest, DiscardInExitPromptQuitsWithoutSaving) {
    type("draft");
    press(KeyType::Copy);
    press(KeyType::Char, U'd');
    EXPECT_TRUE(session.quitRequested());
    EXPECT_EQ(store.writes, 0);
}

TEST_F(SessionTest, EscapeCancelsTheExitPrompt) {
    type("draft");
    press(KeyType::Copy);
    press(KeyType::Escape);
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_FALSE(session.quitRequested());
}

TEST_F(SessionTest, SaveInExitPromptSavesNamedDocumentAndQuits) {
    saveAs("notes");
    type("more");
    press(KeyType::Copy);
    press(KeyType::Char, U's');
    EXPECT_TRUE(session.quitRequested());
    ASSERT_TRUE(bnote::parseDocument(store.files[pathFor("notes")]).has_value());
    EXPECT_EQ(bnote::parseDocument(store.files[pathFor("notes")])->current, "more");
}

TEST_F(SessionTest, SaveInExitPromptOnUnnamedDocumentAsksForNameThenQuits) {
    type("hi");
    press(KeyType::Copy);
    press(KeyType::Char, U's');
    EXPECT_EQ(session.mode(), SessionMode::NamePrompt);
    EXPECT_FALSE(session.quitRequested());
    type("draft");
    press(KeyType::Save);
    EXPECT_TRUE(session.quitRequested());
    EXPECT_EQ(bnote::parseDocument(store.files[pathFor("draft")])->current, "hi");
}

TEST_F(SessionTest, FailedSaveInExitPromptKeepsEditing) {
    saveAs("notes");
    type("more");
    press(KeyType::Copy);
    store.failWrites = true;
    press(KeyType::Char, U's');
    EXPECT_FALSE(session.quitRequested());
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_NE(session.message().find("Could not save"), std::string::npos);
}

TEST_F(SessionTest, CtrlCWithSelectionCopiesAndKeepsEditing) {
    std::string copied;
    session.setClipboardWriter([&copied](const std::string& text) {
        copied = text;
        return true;
    });
    type("abc");
    press(KeyType::ShiftLeft);
    press(KeyType::Copy);
    EXPECT_EQ(copied, "c");
    EXPECT_FALSE(session.quitRequested());
    EXPECT_EQ(session.message(), "Copied 1 character.");
}

TEST_F(SessionTest, FailedClipboardWriteIsReported) {
    session.setClipboardWriter([](const std::string&) { return false; });
    type("abc");
    press(KeyType::ShiftLeft);
    press(KeyType::Copy);
    EXPECT_EQ(session.message(), "Could not copy to the clipboard.");
    EXPECT_FALSE(session.quitRequested());
}

TEST_F(SessionTest, DocumentNameIsUntitledUntilFirstSave) {
    EXPECT_EQ(session.documentName(), "Untitled");
    saveAs("notes");
    EXPECT_EQ(session.documentName(), "notes.bnote");
}

TEST_F(SessionTest, ShortcutsReflectTheCurrentMode) {
    auto contains = [](const std::vector<bnote::Shortcut>& list, const bnote::Shortcut& want) {
        return std::find(list.begin(), list.end(), want) != list.end();
    };
    EXPECT_TRUE(contains(session.shortcuts(), {"F2", "Save"}));

    type("abc");
    press(KeyType::ShiftLeft);
    EXPECT_TRUE(contains(session.shortcuts(), {"Ctrl+C", "Copy"}));

    press(KeyType::Escape);
    press(KeyType::Save);
    const std::vector<bnote::Shortcut> prompt = session.shortcuts();
    ASSERT_EQ(prompt.size(), 2u);
    EXPECT_EQ(prompt[0].keys, "Enter or F2");
    EXPECT_EQ(prompt[1].keys, "Esc");
}

TEST_F(SessionTest, ExitPromptShowsItsKeysInTheShortcutList) {
    type("draft");
    press(KeyType::Copy);
    EXPECT_EQ(session.mode(), SessionMode::ConfirmExit);
    EXPECT_EQ(session.shortcuts().size(), 3u);
    EXPECT_EQ(session.shortcuts()[0].keys, "S");
}

TEST_F(SessionTest, CloseSavesNamedDocumentWithUnsavedChanges) {
    saveAs("notes");
    type("more");
    session.saveOnClose();
    EXPECT_EQ(bnote::parseDocument(store.files[pathFor("notes")])->current, "more");
    EXPECT_FALSE(session.hasUnsavedChanges());
}

TEST_F(SessionTest, CloseWithoutChangesWritesNothing) {
    saveAs("notes");
    const int writes = store.writes;
    session.saveOnClose();
    EXPECT_EQ(store.writes, writes);
}

TEST_F(SessionTest, CloseWritesUnnamedDraftToRecoveryFile) {
    session.setRecoveryPath("C:\\recovery\\unsaved.txt");
    type("draft");
    session.saveOnClose();
    EXPECT_EQ(store.files["C:\\recovery\\unsaved.txt"], "draft");
    EXPECT_EQ(store.writes, 1);
}

TEST_F(SessionTest, CloseWithoutRecoveryFileLeavesUnnamedDraftAlone) {
    type("draft");
    session.saveOnClose();
    EXPECT_EQ(store.writes, 0);
    EXPECT_TRUE(session.hasUnsavedChanges());
}

TEST_F(SessionTest, CloseWritesNoRecoveryFileForBlankDraft) {
    session.setRecoveryPath("C:\\recovery\\unsaved.txt");
    type("   ");
    session.saveOnClose();
    EXPECT_FALSE(store.exists("C:\\recovery\\unsaved.txt"));
    EXPECT_EQ(store.writes, 0);
}

TEST_F(SessionTest, BlankRecoveryFileIsNotOffered) {
    session.offerRecovery({{"C:\\rec\\blank.txt", " \n"}});
    EXPECT_EQ(session.mode(), SessionMode::Editing);
}

namespace {
const std::vector<bnote::RecoveryItem> kTwoRecoveries{
    {"C:\\rec\\unsaved-2.txt", "second"},
    {"C:\\rec\\unsaved-1.txt", "first"},
};
}  // namespace

TEST_F(SessionTest, RecoveryIsOfferedBeforeEditing) {
    store.files[kTwoRecoveries[0].path] = "second";
    session.offerRecovery(kTwoRecoveries);
    EXPECT_EQ(session.mode(), SessionMode::Recovery);
    EXPECT_EQ(session.shortcuts()[0].keys, "R");
}

TEST_F(SessionTest, NoRecoveryMeansEditingStraightAway) {
    session.offerRecovery({});
    EXPECT_EQ(session.mode(), SessionMode::Editing);
}

TEST_F(SessionTest, RestoreNowLoadsTextDeletesFileAndLeavesTheRest) {
    store.files[kTwoRecoveries[0].path] = "second";
    store.files[kTwoRecoveries[1].path] = "first";
    session.offerRecovery(kTwoRecoveries);
    press(KeyType::Char, U'r');
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(editorText(), "second");
    EXPECT_TRUE(session.hasUnsavedChanges());
    EXPECT_FALSE(store.exists(kTwoRecoveries[0].path));
    EXPECT_TRUE(store.exists(kTwoRecoveries[1].path));
}

TEST_F(SessionTest, LaterKeepsTheFileAndOffersTheNextOne) {
    store.files[kTwoRecoveries[0].path] = "second";
    store.files[kTwoRecoveries[1].path] = "first";
    session.offerRecovery(kTwoRecoveries);
    press(KeyType::Char, U'L');
    EXPECT_EQ(session.mode(), SessionMode::Recovery);
    EXPECT_TRUE(store.exists(kTwoRecoveries[0].path));
    press(KeyType::Escape);  // Esc also means later
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(editorText(), "");
    EXPECT_TRUE(store.exists(kTwoRecoveries[1].path));
}

TEST_F(SessionTest, DeleteRemovesTheFileAndOffersTheNextOne) {
    store.files[kTwoRecoveries[0].path] = "second";
    store.files[kTwoRecoveries[1].path] = "first";
    session.offerRecovery(kTwoRecoveries);
    press(KeyType::Char, U'd');
    EXPECT_FALSE(store.exists(kTwoRecoveries[0].path));
    EXPECT_EQ(session.mode(), SessionMode::Recovery);
    press(KeyType::Char, U'D');
    EXPECT_FALSE(store.exists(kTwoRecoveries[1].path));
    EXPECT_EQ(session.mode(), SessionMode::Editing);
}

TEST_F(SessionTest, QuitDuringRecoveryKeepsEverythingPending) {
    store.files[kTwoRecoveries[0].path] = "second";
    session.offerRecovery(kTwoRecoveries);
    press(KeyType::Quit);
    EXPECT_TRUE(session.quitRequested());
    EXPECT_TRUE(store.exists(kTwoRecoveries[0].path));
}

TEST_F(SessionTest, OpenDocumentLoadsInternalDocumentWithItsHistory) {
    const std::string path = pathFor("notes");
    store.files[path] = bnote::serializeDocument({"now", {{1, "before"}}});
    ASSERT_TRUE(session.openDocument(path));
    EXPECT_EQ(editorText(), "now");
    EXPECT_EQ(session.history().size(), 1u);
    EXPECT_FALSE(session.hasUnsavedChanges());
    EXPECT_EQ(session.documentName(), "notes.bnote");
}

TEST_F(SessionTest, OpenedExternalFileIsEditedAndSavedAsPlainText) {
    store.files["C:\\work\\a.txt"] = "plain";
    ASSERT_TRUE(session.openDocument("C:\\work\\a.txt"));
    EXPECT_EQ(editorText(), "plain");
    type("x");
    press(KeyType::Save);
    EXPECT_EQ(store.files["C:\\work\\a.txt"], "plainx");
}

TEST_F(SessionTest, OpeningMissingFileReportsItAndKeepsEditing) {
    EXPECT_FALSE(session.openDocument("C:\\work\\nope.txt"));
    EXPECT_EQ(session.message(), "Could not open nope.txt.");
    EXPECT_EQ(session.mode(), SessionMode::Editing);
}

TEST_F(SessionTest, OpenPickerOpensTheHighlightedFile) {
    store.files["C:\\work\\one.txt"] = "one";
    store.files["C:\\work\\two.txt"] = "two";
    session.offerOpenChoices({bnote::choiceFor("C:\\work\\one.txt"),
                              bnote::choiceFor("C:\\work\\two.txt")});
    EXPECT_EQ(session.mode(), SessionMode::Open);
    press(KeyType::Down);
    press(KeyType::Enter);
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(editorText(), "two");
}

TEST_F(SessionTest, EscapeInPickerKeepsABlankDocument) {
    session.offerOpenChoices({bnote::choiceFor("C:\\work\\one.txt")});
    press(KeyType::Escape);
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(editorText(), "");
}

TEST_F(SessionTest, RecentFilesListSavesAndOpens) {
    session.setRecentsFile("C:\\bnote\\recent.txt");
    saveAs("notes");
    const std::string internal = pathFor("notes");
    ASSERT_FALSE(session.recents().empty());
    EXPECT_EQ(session.recents().front(), internal);
    EXPECT_NE(store.files["C:\\bnote\\recent.txt"].find(internal), std::string::npos);
}

TEST_F(SessionTest, NoRecentFilesIsReported) {
    session.setRecentsFile("C:\\bnote\\recent.txt");
    session.offerRecentFiles();
    EXPECT_EQ(session.message(), "No recent files.");
    EXPECT_EQ(session.mode(), SessionMode::Editing);
}

TEST_F(SessionTest, SecondSessionOnSameFileIsReadOnly) {
    store.files["C:\\work\\a.txt"] = "plain";
    ASSERT_TRUE(session.openDocument("C:\\work\\a.txt"));
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument("C:\\work\\a.txt"));
    EXPECT_TRUE(other.readOnly());
    EXPECT_FALSE(session.readOnly());

    other.handle({KeyType::Char, U'x'});
    other.handle({KeyType::Enter, U'\0'});
    other.handle({KeyType::Backspace, U'\0'});
    other.handle({KeyType::Save, U'\0'});
    EXPECT_EQ(other.editor().text(), "plain");
    EXPECT_FALSE(other.hasUnsavedChanges());
    EXPECT_EQ(store.files["C:\\work\\a.txt"], "plain");
}

TEST_F(SessionTest, ReadOnlySessionCanStillMoveAround) {
    store.files["C:\\work\\a.txt"] = "plain";
    ASSERT_TRUE(session.openDocument("C:\\work\\a.txt"));
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument("C:\\work\\a.txt"));
    other.handle({KeyType::Left, U'\0'});
    EXPECT_EQ(other.editor().buffer().col(), 4u);
}

TEST_F(SessionTest, ClosingTheFirstSessionLetsTheNextOneEdit) {
    store.files["C:\\work\\a.txt"] = "plain";
    std::optional<Session> first;
    first.emplace(store, [this] { return now; }, kDefaultDir);
    ASSERT_TRUE(first->openDocument("C:\\work\\a.txt"));

    Session second{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(second.openDocument("C:\\work\\a.txt"));
    EXPECT_TRUE(second.readOnly());

    first.reset();
    EXPECT_TRUE(second.readOnly());  // it stays read-only until it is opened again

    Session next{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(next.openDocument("C:\\work\\a.txt"));
    EXPECT_FALSE(next.readOnly());
}

TEST_F(SessionTest, ReadOnlyFileIsNamedInTheStatusRow) {
    store.files["C:\\work\\a.txt"] = "plain";
    ASSERT_TRUE(session.openDocument("C:\\work\\a.txt"));
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument("C:\\work\\a.txt"));
    EXPECT_NE(other.message().find("read-only"), std::string::npos);
}

TEST_F(SessionTest, CtrlFSearchesAsYouTypeAndEnterGoesToTheNextMatch) {
    type("one two one");
    press(KeyType::Find);
    EXPECT_EQ(session.mode(), SessionMode::Find);
    type("on");
    EXPECT_EQ(session.editor().selectedText(), "on");
    EXPECT_EQ(session.editor().buffer().col(), 2u);  // first "on", at the start
    press(KeyType::Enter);
    EXPECT_EQ(session.editor().selectedText(), "on");
    EXPECT_EQ(session.editor().buffer().col(), 10u);  // the second "on", in "one"
    press(KeyType::Enter);
    EXPECT_EQ(session.editor().buffer().col(), 2u);  // nothing after it: wraps to the first
    EXPECT_EQ(session.message(), "Search wrapped to the start.");
}

TEST_F(SessionTest, FindReportsNoMatchAndEscapeKeepsTheSelection) {
    type("abc");
    press(KeyType::Find);
    type("zz");
    EXPECT_EQ(session.message(), "No match for \"zz\".");
    press(KeyType::Backspace);
    press(KeyType::Backspace);
    press(KeyType::Char, U'c');
    press(KeyType::Escape);
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(session.editor().selectedText(), "c");
}

TEST_F(SessionTest, FindWorksInReadOnlySessions) {
    store.files["C:\\work\\a.txt"] = "find me";
    ASSERT_TRUE(session.openDocument("C:\\work\\a.txt"));
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument("C:\\work\\a.txt"));
    other.handle({KeyType::Find, U'\0'});
    other.handle({KeyType::Char, U'm'});
    EXPECT_EQ(other.editor().selectedText(), "m");
    EXPECT_EQ(other.editor().text(), "find me");
}

// ---- highlights ----

namespace {

using bnote_test::Marked;
using bnote_test::mark;
using bnote_test::range;

const char* const kReadOnlyMessage = "Read-only: this file is open in another session.";
const char* const kNeedsSelectionMessage = "Select text first (Shift+Arrows), then press F4.";
const char* const kExternalMessage = "Highlights are only kept in bnote documents.";

class SessionHighlightTest : public SessionTest {
protected:
    // Selects characters [from, to) of the current line.
    void select(int from, int to) {
        press(KeyType::Home);
        for (int i = 0; i < from; ++i) press(KeyType::Right);
        for (int i = from; i < to; ++i) press(KeyType::ShiftRight);
    }
    // Highlights characters [from, to) of the current line and clears the selection.
    void highlight(int from, int to) {
        select(from, to);
        press(KeyType::Highlight);
        press(KeyType::Escape);
    }
    // Removes the highlights from characters [from, to) of the current line: F4, then Backspace.
    void unhighlight(int from, int to) {
        select(from, to);
        press(KeyType::Highlight);
        press(KeyType::Backspace);
        press(KeyType::Escape);
    }
    const Marked& highlights() const { return session.editor().highlights().all(); }
    bool has(const std::vector<bnote::Shortcut>& list, const bnote::Shortcut& want) const {
        return std::find(list.begin(), list.end(), want) != list.end();
    }
    // The highlights stored in the saved document `name`.
    std::vector<bnote::StoredHighlight> storedHighlights(const std::string& name) {
        std::optional<bnote::StoredDocument> doc = bnote::parseDocument(store.files[pathFor(name)]);
        EXPECT_TRUE(doc.has_value());
        return doc ? doc->highlights : std::vector<bnote::StoredHighlight>{};
    }
};

}  // namespace

TEST_F(SessionHighlightTest, HighlightKeyHighlightsTheSelection) {
    type("hello world");
    highlight(0, 5);
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5)}));
    EXPECT_EQ(session.mode(), SessionMode::Editing);
}

TEST_F(SessionHighlightTest, HighlightingTwiceKeepsTheHighlight) {
    type("hello world");
    highlight(0, 5);
    highlight(0, 5);  // F4 on a highlighted selection only starts the color chord
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5)}));
}

TEST_F(SessionHighlightTest, WithNothingSelectedItSaysWhatToDo) {
    type("hello");
    press(KeyType::Highlight);
    EXPECT_EQ(session.message(), kNeedsSelectionMessage);
    EXPECT_TRUE(highlights().empty());
}

TEST_F(SessionHighlightTest, HighlightingAnUnnamedDocumentIsAllowed) {
    type("hello");
    highlight(1, 3);
    EXPECT_EQ(highlights(), (Marked{mark(0, 1, 0, 3)}));
}

TEST_F(SessionHighlightTest, HighlightingMakesTheDocumentUnsaved) {
    type("hello");
    saveAs("notes");
    ASSERT_FALSE(session.hasUnsavedChanges());
    highlight(0, 2);
    EXPECT_TRUE(session.hasUnsavedChanges());
    EXPECT_EQ(editorText(), "hello");
}

TEST_F(SessionHighlightTest, RemovingTheHighlightAgainRestoresTheSavedState) {
    type("hello");
    saveAs("notes");
    highlight(0, 2);
    unhighlight(0, 2);
    EXPECT_FALSE(session.hasUnsavedChanges());
}

TEST_F(SessionHighlightTest, ChangingWhichTextIsHighlightedIsAnUnsavedChange) {
    type("hello");
    highlight(0, 2);
    saveAs("notes");
    ASSERT_FALSE(session.hasUnsavedChanges());
    highlight(0, 4);
    EXPECT_TRUE(session.hasUnsavedChanges());
}

TEST_F(SessionHighlightTest, MovingTheCursorOrSelectingDoesNotMakeTheDocumentUnsaved) {
    type("hello");
    highlight(0, 2);
    saveAs("notes");
    select(0, 3);
    press(KeyType::Escape);
    press(KeyType::End);
    EXPECT_FALSE(session.hasUnsavedChanges());
}

TEST_F(SessionHighlightTest, TheStatusRowShowsTheUnsavedMarkAfterHighlighting) {
    type("hello");
    saveAs("notes");
    highlight(0, 2);
    const std::string frame = bnote::renderSession(session, {10, 60});
    EXPECT_NE(frame.find("notes.bnote *"), std::string::npos);
}

TEST_F(SessionHighlightTest, ANamedDocumentAutosavesAHighlightChange) {
    type("hello");
    saveAs("notes");
    const int writes = store.writes;
    now = 2000;
    highlight(0, 2);
    now = 2009;
    session.tick();
    EXPECT_EQ(store.writes, writes);
    now = 2010;
    session.tick();
    EXPECT_EQ(store.writes, writes + 1);
    EXPECT_FALSE(session.hasUnsavedChanges());
    EXPECT_EQ(storedHighlights("notes"),
              (std::vector<bnote::StoredHighlight>{{0, 0, 0, 2, 3}}));
}

TEST_F(SessionHighlightTest, SavingOnlyAHighlightChangeAddsNoVersion) {
    type("hello");
    saveAs("notes");
    ASSERT_EQ(session.history().size(), 1u);
    highlight(0, 2);
    press(KeyType::Save);
    EXPECT_EQ(session.history().size(), 1u);
    EXPECT_EQ(session.message(), "Saved");
}

TEST_F(SessionHighlightTest, SavingWritesTheHighlightsIntoTheDocument) {
    type("hello world");
    highlight(6, 11);
    saveAs("notes");
    EXPECT_EQ(storedHighlights("notes"),
              (std::vector<bnote::StoredHighlight>{{0, 6, 0, 11, 3}}));
}

TEST_F(SessionHighlightTest, SavingAfterRemovingEveryHighlightWritesNone) {
    type("hello");
    highlight(0, 2);
    saveAs("notes");
    unhighlight(0, 2);
    press(KeyType::Save);
    EXPECT_TRUE(storedHighlights("notes").empty());
    EXPECT_EQ(store.files[pathFor("notes")].find("HIGHLIGHTS"), std::string::npos);
}

TEST_F(SessionHighlightTest, ReopeningADocumentRestoresItsHighlights) {
    type("hello world");
    highlight(6, 11);
    saveAs("notes");

    Session other{store, [this] { return now; }, kDefaultDir};
    other.openDocument(pathFor("notes"));
    EXPECT_EQ(other.editor().highlights().all(), (Marked{mark(0, 6, 0, 11)}));
    EXPECT_FALSE(other.hasUnsavedChanges());
    EXPECT_EQ(other.editor().text(), "hello world");
}

TEST_F(SessionHighlightTest, HighlightsThatFollowedEditsAreSavedWhereTheTextMoved) {
    type("hello world");
    highlight(6, 11);
    press(KeyType::Home);
    type("ab");
    press(KeyType::Enter);
    saveAs("notes");

    Session other{store, [this] { return now; }, kDefaultDir};
    other.openDocument(pathFor("notes"));
    EXPECT_EQ(other.editor().text(), "ab\nhello world");
    EXPECT_EQ(other.editor().highlights().all(), (Marked{mark(1, 6, 1, 11)}));
}

TEST_F(SessionHighlightTest, HighlightsOnSeveralLinesRoundTrip) {
    type("one");
    press(KeyType::Enter);
    type("two");
    press(KeyType::Enter);
    type("three");
    press(KeyType::Up);
    press(KeyType::Up);
    press(KeyType::Home);
    press(KeyType::ShiftDown);
    press(KeyType::ShiftDown);
    press(KeyType::ShiftRight);
    press(KeyType::Highlight);
    saveAs("notes");

    Session other{store, [this] { return now; }, kDefaultDir};
    other.openDocument(pathFor("notes"));
    EXPECT_EQ(other.editor().highlights().all(), (Marked{mark(0, 0, 2, 1)}));
}

TEST_F(SessionHighlightTest, OpeningADocumentCutsStoredHighlightsToFitItsText) {
    store.files[pathFor("notes")] = bnote::serializeDocument({"hi", {}, {{0, 0, 5, 9, 3}, {7, 0, 8, 1, 3}}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 2)}));
    EXPECT_FALSE(session.hasUnsavedChanges());
}

TEST_F(SessionHighlightTest, OpeningAnotherFileDropsTheEarlierHighlights) {
    type("hello");
    highlight(0, 3);
    saveAs("notes");
    store.files["C:\\work\\a.txt"] = "plain";
    ASSERT_TRUE(session.openDocument("C:\\work\\a.txt"));
    EXPECT_TRUE(highlights().empty());
    EXPECT_FALSE(session.hasUnsavedChanges());
}

TEST_F(SessionHighlightTest, RevertKeepsTheHighlightsCutToTheRestoredText) {
    type("hello");
    saveAs("notes");
    type(" world");
    press(KeyType::Save);
    highlight(3, 8);  // "lo wo"
    press(KeyType::Save);
    ASSERT_EQ(session.history().size(), 2u);

    press(KeyType::History);
    press(KeyType::Down);
    press(KeyType::Char, U'r');
    EXPECT_EQ(editorText(), "hello");
    EXPECT_EQ(highlights(), (Marked{mark(0, 3, 0, 5)}));
    EXPECT_FALSE(session.hasUnsavedChanges());
    EXPECT_EQ(storedHighlights("notes"),
              (std::vector<bnote::StoredHighlight>{{0, 3, 0, 5, 3}}));
}

TEST_F(SessionHighlightTest, RevertDropsAHighlightThatNoLongerHasAnyText) {
    type("hello");
    saveAs("notes");
    type(" world");
    press(KeyType::Save);
    highlight(6, 11);  // "world"
    press(KeyType::Save);

    press(KeyType::History);
    press(KeyType::Down);
    press(KeyType::Char, U'r');
    EXPECT_EQ(editorText(), "hello");
    EXPECT_TRUE(highlights().empty());
    EXPECT_TRUE(storedHighlights("notes").empty());
}

TEST_F(SessionHighlightTest, HighlightsAreNotPartOfTheVersionHistory) {
    type("hello");
    saveAs("notes");
    highlight(0, 2);
    press(KeyType::Save);
    press(KeyType::History);
    EXPECT_EQ(session.mode(), SessionMode::History);
    EXPECT_EQ(session.history().at(0).text, "hello");
}

TEST_F(SessionHighlightTest, ClosingTheConsoleSavesAHighlightChange) {
    type("hello");
    saveAs("notes");
    highlight(1, 4);
    session.saveOnClose();
    EXPECT_EQ(storedHighlights("notes"),
              (std::vector<bnote::StoredHighlight>{{0, 1, 0, 4, 3}}));
}

TEST_F(SessionHighlightTest, QuittingWithOnlyAHighlightChangeWarnsFirst) {
    type("hello");
    saveAs("notes");
    highlight(1, 4);
    press(KeyType::Quit);
    EXPECT_FALSE(session.quitRequested());
    press(KeyType::Quit);
    EXPECT_TRUE(session.quitRequested());
    EXPECT_EQ(storedHighlights("notes"),
              (std::vector<bnote::StoredHighlight>{{0, 1, 0, 4, 3}}));
}

TEST_F(SessionHighlightTest, ADocumentOpenInAnotherSessionRefusesToHighlight) {
    store.files[pathFor("notes")] = bnote::serializeDocument({"hello", {}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument(pathFor("notes")));
    ASSERT_TRUE(other.readOnly());

    other.handle({KeyType::ShiftLeft, U'\0'});
    other.handle({KeyType::Highlight, U'\0'});
    EXPECT_EQ(other.message(), kReadOnlyMessage);
    EXPECT_TRUE(other.editor().highlights().empty());
    EXPECT_FALSE(other.hasUnsavedChanges());
}

TEST_F(SessionHighlightTest, ReadOnlyDocumentsStillShowTheirHighlights) {
    store.files[pathFor("notes")] = bnote::serializeDocument({"hello", {}, {{0, 1, 0, 3, 3}}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument(pathFor("notes")));
    EXPECT_TRUE(other.readOnly());
    EXPECT_EQ(other.editor().highlights().all(), (Marked{mark(0, 1, 0, 3)}));
}

TEST_F(SessionHighlightTest, APlainTextFileRefusesToHighlight) {
    store.files["C:\\work\\a.txt"] = "plain";
    ASSERT_TRUE(session.openDocument("C:\\work\\a.txt"));
    press(KeyType::ShiftLeft);
    press(KeyType::Highlight);
    EXPECT_EQ(session.message(), kExternalMessage);
    EXPECT_TRUE(highlights().empty());
    EXPECT_FALSE(session.hasUnsavedChanges());
}

TEST_F(SessionHighlightTest, TheRefusalForPlainTextComesBeforeTheNeedForASelection) {
    store.files["C:\\work\\a.txt"] = "plain";
    ASSERT_TRUE(session.openDocument("C:\\work\\a.txt"));
    press(KeyType::Highlight);
    EXPECT_EQ(session.message(), kExternalMessage);
}

TEST_F(SessionHighlightTest, APlainTextCopyContainsOnlyTheText) {
    type("hello");
    highlight(0, 3);
    press(KeyType::SaveExternal);
    type("out.txt");
    press(KeyType::Enter);
    ASSERT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(store.files["C:\\work\\out.txt"], "hello");
    // Highlights cannot be kept in a plain text file, so they are not a reason to warn about exiting.
    EXPECT_FALSE(session.hasUnsavedChanges());
}

TEST_F(SessionHighlightTest, ACopyOfANamedDocumentLeavesItsHighlightsAlone) {
    type("hello");
    saveAs("notes");
    highlight(0, 3);
    press(KeyType::Save);
    press(KeyType::SaveExternal);
    type("out.txt");
    press(KeyType::Enter);
    EXPECT_EQ(store.files["C:\\work\\out.txt"], "hello");
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 3)}));
    EXPECT_EQ(storedHighlights("notes"),
              (std::vector<bnote::StoredHighlight>{{0, 0, 0, 3, 3}}));
}

TEST_F(SessionHighlightTest, HighlightingWorksWhileEditingAfterAFailedSave) {
    type("hello");
    saveAs("notes");
    store.failWrites = true;
    highlight(0, 2);
    press(KeyType::Save);
    EXPECT_NE(session.message().find("Could not save"), std::string::npos);
    EXPECT_TRUE(session.hasUnsavedChanges());
    store.failWrites = false;
    press(KeyType::Save);
    EXPECT_FALSE(session.hasUnsavedChanges());
}

TEST_F(SessionHighlightTest, TheShortcutBarOffersF4OnlyWithASelection) {
    type("hello");
    EXPECT_FALSE(has(session.shortcuts(), {"F4", "Highlight"}));
    press(KeyType::ShiftLeft);
    EXPECT_TRUE(has(session.shortcuts(), {"F4", "Highlight"}));
    press(KeyType::Escape);
    EXPECT_FALSE(has(session.shortcuts(), {"F4", "Highlight"}));
}

TEST_F(SessionHighlightTest, TheShortcutBarDoesNotOfferF4WhenHighlightingIsRefused) {
    store.files[pathFor("notes")] = bnote::serializeDocument({"hello", {}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument(pathFor("notes")));
    other.handle({KeyType::ShiftLeft, U'\0'});
    EXPECT_FALSE(has(other.shortcuts(), {"F4", "Highlight"}));

    store.files["C:\\work\\a.txt"] = "plain";
    ASSERT_TRUE(session.openDocument("C:\\work\\a.txt"));
    press(KeyType::ShiftLeft);
    EXPECT_FALSE(has(session.shortcuts(), {"F4", "Highlight"}));
}

TEST_F(SessionHighlightTest, EditingAroundHighlightsKeepsThemAttachedToTheirText) {
    type("hello world");
    highlight(6, 11);
    press(KeyType::Home);
    for (int i = 0; i < 5; ++i) press(KeyType::Right);
    press(KeyType::Enter);  // "hello" / " world"
    EXPECT_EQ(highlights(), (Marked{mark(1, 1, 1, 6)}));
}

// ---- highlight colors: the F4 chord ----

namespace {

const char* const kChordMessage = "Color: r g b to mix, Backspace removes, other key done.";

std::string chordMessage(const char* colorName) {
    return std::string("Color: ") + colorName + " | r g b to mix, Backspace removes, other key done.";
}

class SessionColorChordTest : public SessionHighlightTest {
protected:
    // Selects characters [from, to) of the current line and presses F4, leaving the chord active.
    void startChord(int from, int to) {
        select(from, to);
        press(KeyType::Highlight);
    }
    // Presses the keys of the color: one for each channel it has, or r twice for black.
    void mix(bnote::HighlightColor color) {
        if (color == bnote::kBlack) {
            type("r");
            type("r");
            return;
        }
        if (color & bnote::kRedChannel) type("r");
        if (color & bnote::kGreenChannel) type("g");
        if (color & bnote::kBlueChannel) type("b");
    }
};

}  // namespace

TEST_F(SessionColorChordTest, F4OnAFreshSelectionHighlightsItInYellowAndStartsTheChord) {
    type("hello world");
    startChord(0, 5);
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kYellow)}));
    EXPECT_EQ(session.message(), kChordMessage);
    EXPECT_EQ(session.editor().selectedText(), "hello");
}

TEST_F(SessionColorChordTest, F4OnAnAlreadyHighlightedSelectionOnlyStartsTheChord) {
    type("hello world");
    startChord(0, 5);
    type("r");
    press(KeyType::Escape);

    startChord(0, 5);
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kRed)}));
    EXPECT_EQ(session.message(), kChordMessage);
}

TEST_F(SessionColorChordTest, F4OnAPartlyHighlightedSelectionFillsTheGapsInYellowAndKeepsTheRest) {
    type("hello world");
    startChord(0, 5);
    type("b");
    press(KeyType::Escape);

    startChord(0, 8);
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kBlue), mark(0, 5, 0, 8, bnote::kYellow)}));
}

TEST_F(SessionColorChordTest, EachKeyRecolorsTheSelectionAtOnce) {
    type("hello world");
    startChord(0, 5);
    type("r");
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kRed)}));
    type("g");
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kYellow)}));
    type("b");
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kWhite)}));
}

TEST_F(SessionColorChordTest, TheChordColorStartsAtBlackSoTheFirstKeyGivesThatChannelAlone) {
    type("hello world");
    startChord(0, 5);
    type("b");
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kBlue)}));
}

TEST_F(SessionColorChordTest, PressingAChannelTwiceTurnsItOff) {
    type("hello world");
    startChord(0, 5);
    type("r");
    type("r");
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kBlack)}));
}

TEST_F(SessionColorChordTest, EveryOneOfTheEightColorsCanBeReached) {
    for (int color = 0; color <= bnote::kMaxHighlightColor; ++color) {
        SCOPED_TRACE(color);
        const auto c = static_cast<bnote::HighlightColor>(color);
        session.editor().setText("hello world");
        session.editor().setHighlights({});
        startChord(0, 5);
        mix(c);
        EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, c)}));
        press(KeyType::Escape);
    }
}

TEST_F(SessionColorChordTest, TheChannelKeysAreNotTypedAsText) {
    type("hello world");
    startChord(0, 5);
    mix(bnote::kWhite);
    EXPECT_EQ(editorText(), "hello world");
    EXPECT_EQ(session.editor().selectedText(), "hello");
}

TEST_F(SessionColorChordTest, TheStatusMessageNamesTheColorAfterEachKey) {
    type("hello world");
    startChord(0, 5);
    type("r");
    EXPECT_EQ(session.message(), chordMessage("red"));
    type("g");
    EXPECT_EQ(session.message(), chordMessage("yellow"));
    type("g");
    type("r");
    EXPECT_EQ(session.message(), chordMessage("black"));
}

TEST_F(SessionColorChordTest, TheShortcutBarShowsTheChordKeysWhileItIsActive) {
    type("hello world");
    select(0, 5);
    EXPECT_FALSE(has(session.shortcuts(), {"r/g/b", "Color"}));
    press(KeyType::Highlight);
    EXPECT_TRUE(has(session.shortcuts(), {"r/g/b", "Color"}));
    EXPECT_TRUE(has(session.shortcuts(), {"Backspace", "Remove"}));
    EXPECT_FALSE(has(session.shortcuts(), {"F4", "Highlight"}));
}

TEST_F(SessionColorChordTest, AnyOtherKeyEndsTheChordAndIsHandledNormally) {
    type("hello world");
    startChord(0, 5);
    press(KeyType::End);  // moves, clearing the selection
    EXPECT_FALSE(session.editor().hasSelection());
    EXPECT_FALSE(has(session.shortcuts(), {"r/g/b", "Color"}));
    type("r");  // no longer a color key
    EXPECT_EQ(editorText(), "hello worldr");
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kYellow)}));
}

TEST_F(SessionColorChordTest, EscapeEndsTheChordAndClearsTheSelection) {
    type("hello world");
    startChord(0, 5);
    press(KeyType::Escape);
    EXPECT_FALSE(session.editor().hasSelection());
    EXPECT_FALSE(has(session.shortcuts(), {"r/g/b", "Color"}));
}

TEST_F(SessionColorChordTest, ATypedLetterThatIsNotAChannelEndsTheChordAndReplacesTheSelection) {
    type("hello world");
    startChord(0, 5);
    type("x");
    EXPECT_EQ(editorText(), "x world");
    type("r");
    EXPECT_EQ(editorText(), "xr world");
}

TEST_F(SessionColorChordTest, ChannelKeysTypeNormallyWithoutTheChord) {
    type("rgb");
    EXPECT_EQ(editorText(), "rgb");
    EXPECT_TRUE(highlights().empty());
}

TEST_F(SessionColorChordTest, ChannelKeysTypeNormallyOnceTheChordHasEnded) {
    type("hello");
    startChord(0, 2);
    press(KeyType::End);
    type("rgb");
    EXPECT_EQ(editorText(), "hellorgb");
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 2, bnote::kYellow)}));
}

TEST_F(SessionColorChordTest, UppercaseChannelLettersAreNotChannelKeys) {
    type("hello world");
    startChord(0, 5);
    type("R");
    EXPECT_EQ(editorText(), "R world");
}

TEST_F(SessionColorChordTest, BackspaceRemovesTheHighlightsInTheSelectionAndEndsTheChord) {
    type("hello world");
    startChord(0, 5);
    type("r");
    press(KeyType::Backspace);
    EXPECT_TRUE(highlights().empty());
    EXPECT_EQ(editorText(), "hello world");  // the selected text is not deleted
    EXPECT_FALSE(has(session.shortcuts(), {"r/g/b", "Color"}));
    EXPECT_EQ(session.editor().selectedText(), "hello");
    type("g");  // the chord is over, so the selection is replaced
    EXPECT_EQ(editorText(), "g world");
}

TEST_F(SessionColorChordTest, BackspaceRemovesOnlyTheSelectedPartOfAHighlight) {
    type("hello world");
    startChord(0, 11);
    press(KeyType::Escape);
    startChord(3, 6);
    press(KeyType::Backspace);
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 3), mark(0, 6, 0, 11)}));
}

TEST_F(SessionColorChordTest, F4AgainDuringTheChordStartsAFreshChordAndKeepsTheColor) {
    type("hello world");
    startChord(0, 5);
    type("r");
    press(KeyType::Highlight);
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kRed)}));
    EXPECT_EQ(session.message(), kChordMessage);
    type("g");  // the mix starts again from black
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kGreen)}));
}

TEST_F(SessionColorChordTest, TheHoldEntriesAreNotOfferedWhenTheTerminalCannotReportHeldKeys) {
    type("hello world");
    select(0, 5);
    EXPECT_FALSE(has(session.shortcuts(), {"Hold F4 + r/g/b", "Color"}));
    EXPECT_FALSE(has(session.shortcuts(), {"Hold F4 + Backspace", "Remove"}));
}

TEST_F(SessionColorChordTest, ANewChordStartsFromBlackAgain) {
    type("hello world");
    startChord(0, 5);
    type("r");
    press(KeyType::Escape);
    startChord(0, 5);
    type("r");  // red again, not "red turned off"
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kRed)}));
}

TEST_F(SessionColorChordTest, RecoloringPartOfAHighlightSplitsIt) {
    type("hello world");
    startChord(0, 11);
    press(KeyType::Escape);
    startChord(3, 6);
    type("b");
    EXPECT_EQ(highlights(),
              (Marked{mark(0, 0, 0, 3, bnote::kYellow), mark(0, 3, 0, 6, bnote::kBlue),
                      mark(0, 6, 0, 11, bnote::kYellow)}));
}

TEST_F(SessionColorChordTest, FillingTheGapsBetweenHighlightsJoinsThemAndTheJoinedHighlightRecolorsInParts) {
    type("hello world");
    startChord(0, 3);
    press(KeyType::Escape);
    startChord(6, 9);
    press(KeyType::Escape);
    startChord(0, 11);  // the gaps are not highlighted, so this fills them in yellow
    press(KeyType::Escape);
    ASSERT_EQ(highlights(), (Marked{mark(0, 0, 0, 11, bnote::kYellow)}));
    startChord(2, 7);
    type("g");
    EXPECT_EQ(highlights(),
              (Marked{mark(0, 0, 0, 2, bnote::kYellow), mark(0, 2, 0, 7, bnote::kGreen),
                      mark(0, 7, 0, 11, bnote::kYellow)}));
}

TEST_F(SessionColorChordTest, RecoloringMakesTheDocumentUnsavedAndSavingKeepsTheColor) {
    type("hello world");
    startChord(0, 5);
    press(KeyType::Escape);
    saveAs("notes");
    ASSERT_FALSE(session.hasUnsavedChanges());

    startChord(0, 5);
    type("b");
    EXPECT_TRUE(session.hasUnsavedChanges());
    press(KeyType::Save);
    EXPECT_FALSE(session.hasUnsavedChanges());
    EXPECT_EQ(storedHighlights("notes"), (std::vector<bnote::StoredHighlight>{{0, 0, 0, 5, 4}}));
}

TEST_F(SessionColorChordTest, ReturningToTheSavedColorIsNotAnUnsavedChange) {
    type("hello world");
    startChord(0, 5);
    press(KeyType::Escape);
    saveAs("notes");

    startChord(0, 5);
    type("b");
    ASSERT_TRUE(session.hasUnsavedChanges());
    type("b");  // blue off: black
    type("r");
    type("g");  // yellow again
    EXPECT_FALSE(session.hasUnsavedChanges());
}

TEST_F(SessionColorChordTest, ANamedDocumentAutosavesAColorChange) {
    type("hello");
    saveAs("notes");
    startChord(0, 2);
    press(KeyType::Escape);
    press(KeyType::Save);
    const int writes = store.writes;
    now = 2000;
    startChord(0, 2);
    type("g");
    now = 2010;
    session.tick();
    EXPECT_EQ(store.writes, writes + 1);
    EXPECT_EQ(storedHighlights("notes"), (std::vector<bnote::StoredHighlight>{{0, 0, 0, 2, 2}}));
}

TEST_F(SessionColorChordTest, ReopeningADocumentRestoresTheColors) {
    type("hello world");
    startChord(0, 5);
    type("r");
    press(KeyType::Escape);
    startChord(6, 11);
    type("g");
    type("b");
    press(KeyType::Escape);
    saveAs("notes");

    Session other{store, [this] { return now; }, kDefaultDir};
    other.openDocument(pathFor("notes"));
    EXPECT_EQ(other.editor().highlights().all(),
              (Marked{mark(0, 0, 0, 5, bnote::kRed), mark(0, 6, 0, 11, bnote::kCyan)}));
    EXPECT_FALSE(other.hasUnsavedChanges());
}

TEST_F(SessionColorChordTest, ADocumentWithAnInvalidColorOpensWithoutHighlightsAndIsRepaired) {
    const std::string damaged = "BNOTE 2\nCURRENT 2\nhiVERSIONS 0\nHIGHLIGHTS 1\n0 0 0 1 9\n";
    store.files[pathFor("notes")] = damaged;
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    EXPECT_EQ(editorText(), "hi");
    EXPECT_TRUE(session.editor().highlights().empty());
    EXPECT_NE(session.message().find("damaged"), std::string::npos);
    EXPECT_EQ(store.files[pathFor("notes") + ".bak"], damaged);  // what was there is kept
    EXPECT_TRUE(bnote::parseDocument(store.files[pathFor("notes")]).has_value());
}

TEST_F(SessionColorChordTest, ADocumentOpenInAnotherSessionRefusesTheChord) {
    store.files[pathFor("notes")] = bnote::serializeDocument({"hello", {}, {{0, 0, 0, 3, 3}}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument(pathFor("notes")));
    ASSERT_TRUE(other.readOnly());

    other.handle({KeyType::ShiftRight, U'\0'});
    other.handle({KeyType::Highlight, U'\0'});
    EXPECT_EQ(other.message(), kReadOnlyMessage);
    other.handle({KeyType::Char, U'r'});
    EXPECT_EQ(other.message(), kReadOnlyMessage);
    EXPECT_EQ(other.editor().highlights().all(), (Marked{mark(0, 0, 0, 3, bnote::kYellow)}));
}

TEST_F(SessionColorChordTest, APlainTextFileRefusesTheChord) {
    store.files["C:\\work\\a.txt"] = "plain";
    ASSERT_TRUE(session.openDocument("C:\\work\\a.txt"));
    press(KeyType::ShiftRight);
    press(KeyType::Highlight);
    EXPECT_EQ(session.message(), kExternalMessage);
    EXPECT_FALSE(has(session.shortcuts(), {"r/g/b", "Color"}));
}

TEST_F(SessionColorChordTest, F4WithNothingSelectedDoesNotStartTheChord) {
    type("hello");
    press(KeyType::Highlight);
    EXPECT_EQ(session.message(), kNeedsSelectionMessage);
    EXPECT_FALSE(has(session.shortcuts(), {"r/g/b", "Color"}));
    type("r");
    EXPECT_EQ(editorText(), "hellor");
}

TEST_F(SessionColorChordTest, SavingEndsTheChord) {
    type("hello");
    saveAs("notes");
    startChord(0, 2);
    press(KeyType::Save);
    EXPECT_FALSE(has(session.shortcuts(), {"r/g/b", "Color"}));
    EXPECT_EQ(session.message(), "Saved");
}

TEST_F(SessionColorChordTest, TheChordDoesNotSurviveAWrapToggleOrAFind) {
    type("hello world");
    startChord(0, 5);
    press(KeyType::ToggleWrap);
    EXPECT_FALSE(has(session.shortcuts(), {"r/g/b", "Color"}));

    startChord(0, 5);
    press(KeyType::Find);
    press(KeyType::Escape);
    EXPECT_FALSE(has(session.shortcuts(), {"r/g/b", "Color"}));
}

TEST_F(SessionColorChordTest, TheChordColorKeysWorkOnASelectionThatSpansLines) {
    type("one");
    press(KeyType::Enter);
    type("two");
    press(KeyType::Home);
    press(KeyType::Up);
    press(KeyType::Right);
    press(KeyType::ShiftDown);  // from (0,1) to (1,1)
    press(KeyType::Highlight);
    type("r");
    type("b");
    EXPECT_EQ(highlights(), (Marked{mark(0, 1, 1, 1, bnote::kMagenta)}));
}

// ---- jumping between highlights: F3, Shift+F3 and the color filter chord ----

namespace {

using bnote::kBlack;
using bnote::kBlue;
using bnote::kGreen;
using bnote::kMagenta;
using bnote::kRed;
using bnote::kWhite;
using bnote::kYellow;

class SessionJumpTest : public SessionColorChordTest {
protected:
    // Types the lines, installs the highlights, and puts the cursor at the very start.
    void load(const std::vector<std::string>& lines, const Marked& marks) {
        for (std::size_t i = 0; i < lines.size(); ++i) {
            if (i > 0) press(KeyType::Enter);
            type(lines[i]);
        }
        session.editor().setHighlights(marks);
        for (std::size_t i = 0; i < lines.size(); ++i) press(KeyType::Up);
        press(KeyType::Home);
    }
    // "xaa", "xbb", "xcc", "xdd": a highlight on the last two characters of each, in the given colors.
    void loadFourLines(const std::vector<bnote::HighlightColor>& colors) {
        Marked marks;
        for (std::size_t row = 0; row < colors.size(); ++row) marks.push_back(mark(row, 1, row, 3, colors[row]));
        load({"xaa", "xbb", "xcc", "xdd"}, marks);
    }
    void next() { press(KeyType::JumpNext); }
    void previous() { press(KeyType::JumpPrevious); }
    std::string selected() const { return session.editor().selectedText(); }
    bool inJumpChord() const { return has(session.shortcuts(), {"a", "All colors"}); }
};

}  // namespace

TEST_F(SessionJumpTest, F3JumpsToTheNextHighlightAndSelectsIt) {
    loadFourLines({kRed, kGreen, kBlue, kRed});
    next();
    EXPECT_EQ(selected(), "aa");
    EXPECT_EQ(session.editor().buffer().row(), 0u);
    next();
    EXPECT_EQ(selected(), "bb");
}

TEST_F(SessionJumpTest, ShiftF3JumpsToThePreviousHighlight) {
    loadFourLines({kRed, kGreen, kBlue, kRed});
    press(KeyType::Down);
    press(KeyType::Down);  // row 2, column 0
    previous();
    EXPECT_EQ(selected(), "bb");
    previous();
    EXPECT_EQ(selected(), "aa");
}

TEST_F(SessionJumpTest, TheMessageSaysWhichHighlightItIs) {
    loadFourLines({kRed, kGreen, kBlue, kRed});
    next();
    EXPECT_EQ(session.message(), "Highlight 1 of 4");
    next();
    EXPECT_EQ(session.message(), "Highlight 2 of 4");
    next();
    next();
    EXPECT_EQ(session.message(), "Highlight 4 of 4");
}

TEST_F(SessionJumpTest, WrappingForwardSaysSo) {
    loadFourLines({kRed, kGreen});
    next();
    next();
    next();
    EXPECT_EQ(session.message(), "Wrapped to the first highlight");
    EXPECT_EQ(selected(), "aa");
    next();
    EXPECT_EQ(session.message(), "Highlight 2 of 2");
}

TEST_F(SessionJumpTest, WrappingBackwardSaysSo) {
    loadFourLines({kRed, kGreen});
    previous();
    EXPECT_EQ(session.message(), "Wrapped to the last highlight");
    EXPECT_EQ(selected(), "bb");
    previous();
    EXPECT_EQ(session.message(), "Highlight 1 of 2");
}

TEST_F(SessionJumpTest, WithNoHighlightsItSaysSo) {
    type("hello");
    next();
    EXPECT_EQ(session.message(), "No highlights.");
    previous();
    EXPECT_EQ(session.message(), "No highlights.");
    EXPECT_FALSE(session.editor().hasSelection());
}

TEST_F(SessionJumpTest, WithNoHighlightsTheChordDoesNotStartSoLettersStillType) {
    type("hello");
    next();
    EXPECT_FALSE(inJumpChord());
    type("rgba");
    EXPECT_EQ(editorText(), "hellorgba");
}

TEST_F(SessionJumpTest, ARepeatedF3WalksThroughEveryHighlightOnce) {
    loadFourLines({kRed, kGreen, kBlue, kYellow});
    std::vector<std::string> seen;
    for (int i = 0; i < 4; ++i) {
        next();
        seen.push_back(selected() + "@" + std::to_string(session.editor().buffer().row()));
    }
    EXPECT_EQ(seen, (std::vector<std::string>{"aa@0", "bb@1", "cc@2", "dd@3"}));
    next();
    EXPECT_EQ(selected(), "aa");
}

TEST_F(SessionJumpTest, JumpingWorksInAReadOnlySession) {
    store.files[pathFor("notes")] = bnote::serializeDocument({"xaa\nxbb", {}, {{0, 1, 0, 3, 1}, {1, 1, 1, 3, 2}}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument(pathFor("notes")));
    ASSERT_TRUE(other.readOnly());
    other.handle({KeyType::Up, U'\0'});
    other.handle({KeyType::Home, U'\0'});

    other.handle({KeyType::JumpNext, U'\0'});
    EXPECT_EQ(other.editor().selectedText(), "aa");
    EXPECT_EQ(other.message(), "Highlight 1 of 2");
    // The chord keys work too: nothing is edited.
    other.handle({KeyType::Char, U'g'});
    EXPECT_EQ(other.editor().selectedText(), "bb");
    EXPECT_EQ(other.editor().text(), "xaa\nxbb");
    EXPECT_FALSE(other.hasUnsavedChanges());
}

TEST_F(SessionJumpTest, JumpingDoesNotMakeTheDocumentUnsavedOrWriteAnything) {
    loadFourLines({kRed, kGreen});
    saveAs("notes");
    ASSERT_FALSE(session.hasUnsavedChanges());
    const int writes = store.writes;
    now = 5000;
    next();
    next();
    type("g");
    previous();
    now = 6000;
    session.tick();
    EXPECT_FALSE(session.hasUnsavedChanges());
    EXPECT_EQ(store.writes, writes);
}

TEST_F(SessionJumpTest, ASavedAndReopenedDocumentCanBeWalkedThrough) {
    loadFourLines({kRed, kGreen, kBlue});
    saveAs("notes");

    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument(pathFor("notes")));
    other.handle({KeyType::Up, U'\0'});
    other.handle({KeyType::Up, U'\0'});
    other.handle({KeyType::Up, U'\0'});
    other.handle({KeyType::Up, U'\0'});
    other.handle({KeyType::Home, U'\0'});
    std::vector<std::string> seen;
    for (int i = 0; i < 3; ++i) {
        other.handle({KeyType::JumpNext, U'\0'});
        seen.push_back(other.editor().selectedText());
    }
    EXPECT_EQ(seen, (std::vector<std::string>{"aa", "bb", "cc"}));
}

TEST_F(SessionJumpTest, APlainTextFileHasNothingToJumpTo) {
    store.files["C:\\work\\a.txt"] = "plain";
    ASSERT_TRUE(session.openDocument("C:\\work\\a.txt"));
    next();
    EXPECT_EQ(session.message(), "No highlights.");
}

// ---- the color filter chord ----

TEST_F(SessionJumpTest, F3StartsTheJumpChord) {
    loadFourLines({kRed, kGreen});
    EXPECT_FALSE(inJumpChord());
    next();
    EXPECT_TRUE(inJumpChord());
    EXPECT_TRUE(has(session.shortcuts(), {"r/g/b", "Filter color"}));
    EXPECT_TRUE(has(session.shortcuts(), {"F3", "Next"}));
    EXPECT_TRUE(has(session.shortcuts(), {"Shift+F3", "Previous"}));
}

TEST_F(SessionJumpTest, ShiftF3StartsTheJumpChordToo) {
    loadFourLines({kRed, kGreen});
    previous();
    EXPECT_TRUE(inJumpChord());
}

TEST_F(SessionJumpTest, RThenJumpsToTheNextRedHighlightOnly) {
    loadFourLines({kGreen, kRed, kBlue, kRed});
    next();
    EXPECT_EQ(selected(), "aa");  // green: no filter yet
    type("r");
    EXPECT_EQ(selected(), "bb");
    EXPECT_EQ(session.message(), "Highlight 1 of 2 (red)");
}

TEST_F(SessionJumpTest, TheFilterColorIsMixedFromTheChannelKeys) {
    loadFourLines({kBlack, kRed, kGreen, kYellow});
    session.editor().setHighlights({mark(0, 1, 0, 3, kBlack), mark(1, 1, 1, 3, kRed), mark(2, 1, 2, 3, kGreen),
                                    mark(3, 1, 3, 3, kYellow)});
    next();
    type("r");
    type("g");  // red + green: yellow
    EXPECT_EQ(selected(), "dd");
    EXPECT_EQ(session.message(), "Highlight 1 of 1 (yellow)");
    type("r");  // green only
    EXPECT_EQ(selected(), "cc");
    EXPECT_EQ(session.message(), "Highlight 1 of 1 (green)");
}

TEST_F(SessionJumpTest, EveryOneOfTheEightColorsCanBeUsedAsAFilter) {
    Marked marks;
    for (int color = 0; color <= bnote::kMaxHighlightColor; ++color) {
        marks.push_back(mark(static_cast<std::size_t>(color), 1, static_cast<std::size_t>(color), 3,
                             static_cast<bnote::HighlightColor>(color)));
    }
    for (int color = 0; color <= bnote::kMaxHighlightColor; ++color) {
        SCOPED_TRACE(color);
        const auto c = static_cast<bnote::HighlightColor>(color);
        session.editor().setText("xaa\nxbb\nxcc\nxdd\nxee\nxff\nxgg\nxhh");
        session.editor().setHighlights(marks);
        press(KeyType::Escape);
        for (int i = 0; i < 8; ++i) press(KeyType::Up);
        press(KeyType::Home);
        next();
        mix(c);
        EXPECT_EQ(session.editor().selectionRange()->start.row, static_cast<std::size_t>(color));
        const std::string expected = std::string("Highlight 1 of 1 (") + bnote::highlightColorName(c) + ")";
        EXPECT_EQ(session.message(), expected);
        press(KeyType::Escape);
    }
}

TEST_F(SessionJumpTest, TheFilterIsExactSoRedDoesNotMatchYellowOrWhite) {
    loadFourLines({kYellow, kWhite, kMagenta, kGreen});
    next();
    type("r");
    EXPECT_EQ(session.message(), "No red highlights.");
}

TEST_F(SessionJumpTest, NoMatchKeepsTheChordSoAnotherChannelKeyCanChangeTheFilter) {
    loadFourLines({kYellow, kGreen});
    next();
    type("r");
    ASSERT_EQ(session.message(), "No red highlights.");
    EXPECT_TRUE(inJumpChord());
    type("r");  // red off again: black
    EXPECT_EQ(session.message(), "No black highlights.");
    type("g");
    EXPECT_EQ(session.message(), "Highlight 1 of 1 (green)");
    EXPECT_EQ(selected(), "bb");
}

TEST_F(SessionJumpTest, NoMatchLeavesTheSelectionWhereItWas) {
    loadFourLines({kYellow, kGreen});
    next();
    ASSERT_EQ(selected(), "aa");
    type("b");
    EXPECT_EQ(session.message(), "No blue highlights.");
    EXPECT_EQ(selected(), "aa");
}

TEST_F(SessionJumpTest, TheKeyALetsEveryColorBackIn) {
    loadFourLines({kRed, kGreen, kBlue});
    next();
    type("g");
    ASSERT_EQ(selected(), "bb");
    type("a");
    EXPECT_EQ(session.message(), "Highlight 1 of 3");
    EXPECT_EQ(selected(), "aa");
    next();
    next();
    EXPECT_EQ(selected(), "cc");
}

TEST_F(SessionJumpTest, TheFilterStaysForLaterF3PressesInTheSameChord) {
    load({"xaa", "xbb", "xcc", "xdd", "xee"},
         {mark(0, 1, 0, 3, kRed), mark(1, 1, 1, 3, kGreen), mark(2, 1, 2, 3, kRed), mark(3, 1, 3, 3, kBlue),
          mark(4, 1, 4, 3, kRed)});
    next();
    type("r");
    EXPECT_EQ(selected(), "aa");
    next();
    EXPECT_EQ(selected(), "cc");
    EXPECT_EQ(session.message(), "Highlight 2 of 3 (red)");
    next();
    next();
    EXPECT_EQ(session.message(), "Wrapped to the first highlight (red)");
}

TEST_F(SessionJumpTest, ShiftF3RespectsTheFilter) {
    loadFourLines({kRed, kGreen, kRed, kBlue});
    press(KeyType::Down);
    press(KeyType::Down);
    press(KeyType::Down);  // row 3
    previous();
    type("r");
    EXPECT_EQ(selected(), "cc");  // the last red before the origin
    previous();
    EXPECT_EQ(selected(), "aa");
    EXPECT_EQ(session.message(), "Highlight 1 of 2 (red)");
    previous();
    EXPECT_EQ(session.message(), "Wrapped to the last highlight (red)");
}

TEST_F(SessionJumpTest, TheFilterStaysAfterTheChordEnds) {
    loadFourLines({kRed, kGreen, kRed});
    next();
    type("r");
    press(KeyType::Escape);  // ends the chord and clears the selection
    EXPECT_FALSE(inJumpChord());
    press(KeyType::Home);
    next();
    EXPECT_EQ(session.message(), "Highlight 1 of 2 (red)");
    next();
    EXPECT_EQ(selected(), "cc");
}

TEST_F(SessionJumpTest, ANewChordStartsMixingAFreshFilter) {
    loadFourLines({kRed, kGreen, kRed});
    next();
    type("r");
    press(KeyType::Escape);
    press(KeyType::Home);
    next();            // still filtering on red
    type("g");         // the new mix starts from nothing: green, not red + green
    EXPECT_EQ(session.message(), "Highlight 1 of 1 (green)");
}

TEST_F(SessionJumpTest, TheFilterIsNotSavedWithTheDocument) {
    loadFourLines({kRed, kGreen});
    saveAs("notes");
    next();
    type("r");
    press(KeyType::Escape);
    press(KeyType::Save);

    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument(pathFor("notes")));
    for (int i = 0; i < 4; ++i) other.handle({KeyType::Up, U'\0'});
    other.handle({KeyType::Home, U'\0'});
    other.handle({KeyType::JumpNext, U'\0'});
    EXPECT_EQ(other.message(), "Highlight 1 of 2");
}

TEST_F(SessionJumpTest, EachChannelKeyJumpsFromWhereTheLastF3WasPressedNotFromTheLastLanding) {
    // The red highlight is the first one: F3 lands on it, and "r" must still find it
    // rather than skipping on to the next red (or wrapping round to itself).
    loadFourLines({kRed, kGreen, kBlue});
    next();
    ASSERT_EQ(selected(), "aa");
    type("r");
    EXPECT_EQ(selected(), "aa");
    EXPECT_EQ(session.message(), "Highlight 1 of 1 (red)");
}

TEST_F(SessionJumpTest, TheChannelKeysSearchTheDirectionOfTheLastJumpKey) {
    loadFourLines({kRed, kGreen, kRed, kBlue});
    press(KeyType::Down);
    press(KeyType::Down);
    press(KeyType::Down);  // row 3
    previous();            // lands on "cc"
    type("g");
    EXPECT_EQ(selected(), "bb");
    EXPECT_EQ(session.message(), "Highlight 1 of 1 (green)");
}

TEST_F(SessionJumpTest, AFurtherF3InTheChordMovesTheOriginSoLaterChannelKeysSearchFromThere) {
    loadFourLines({kRed, kGreen, kBlue, kGreen});
    next();   // "aa"
    next();   // "bb"
    type("g");
    // From where the second F3 was pressed (the first highlight), the next green is "bb".
    EXPECT_EQ(selected(), "bb");
    next();
    EXPECT_EQ(selected(), "dd");
}

// ---- ending the chord ----

TEST_F(SessionJumpTest, AnyOtherKeyEndsTheChordAndIsHandledNormally) {
    loadFourLines({kRed, kGreen});
    next();
    press(KeyType::End);
    EXPECT_FALSE(inJumpChord());
    EXPECT_FALSE(session.editor().hasSelection());
    type("r");
    EXPECT_NE(editorText().find("xaar"), std::string::npos);
}

TEST_F(SessionJumpTest, EscapeEndsTheChordAndClearsTheSelection) {
    loadFourLines({kRed, kGreen});
    next();
    press(KeyType::Escape);
    EXPECT_FALSE(inJumpChord());
    EXPECT_FALSE(session.editor().hasSelection());
}

TEST_F(SessionJumpTest, TypingALetterThatIsNotAFilterKeyEndsTheChordAndReplacesTheSelection) {
    loadFourLines({kRed, kGreen});
    next();
    type("x");
    EXPECT_FALSE(inJumpChord());
    EXPECT_EQ(editorText().substr(0, 2), "xx");
    EXPECT_EQ(editorText().find("aa"), std::string::npos);
}

TEST_F(SessionJumpTest, TheChannelLettersTypeNormallyOnceTheChordIsOver) {
    loadFourLines({kRed, kGreen});
    next();
    press(KeyType::End);
    type("rgba");
    EXPECT_NE(editorText().find("xaargba"), std::string::npos);
}

TEST_F(SessionJumpTest, F4EndsTheJumpChordAndStartsTheColorChord) {
    loadFourLines({kRed, kGreen});
    next();
    press(KeyType::Highlight);
    EXPECT_FALSE(inJumpChord());
    EXPECT_TRUE(has(session.shortcuts(), {"r/g/b", "Color"}));
    EXPECT_EQ(session.message(), kChordMessage);
}

TEST_F(SessionJumpTest, AJumpedToHighlightCanBeRecoloredStraightAway) {
    loadFourLines({kRed, kGreen});
    next();
    press(KeyType::Highlight);
    type("b");
    EXPECT_EQ(highlights(), (Marked{mark(0, 1, 0, 3, kBlue), mark(1, 1, 1, 3, kGreen)}));
}

TEST_F(SessionJumpTest, RecoloringAfterAJumpMakesTheDocumentUnsaved) {
    loadFourLines({kRed, kGreen});
    saveAs("notes");
    next();
    ASSERT_FALSE(session.hasUnsavedChanges());
    press(KeyType::Highlight);
    type("b");
    EXPECT_TRUE(session.hasUnsavedChanges());
}

TEST_F(SessionJumpTest, F4AfterAJumpThatFoundNothingStillActsOnTheSelectionItKept) {
    loadFourLines({kRed});
    next();
    type("g");  // no green highlights: the selection stays on the red one
    ASSERT_EQ(session.message(), "No green highlights.");
    press(KeyType::Highlight);
    EXPECT_TRUE(has(session.shortcuts(), {"r/g/b", "Color"}));
}

TEST_F(SessionJumpTest, TheColorChordsBackspaceStillRemovesAfterAJump) {
    loadFourLines({kRed, kGreen});
    next();
    press(KeyType::Highlight);
    press(KeyType::Backspace);
    EXPECT_EQ(highlights(), (Marked{mark(1, 1, 1, 3, kGreen)}));
}

TEST_F(SessionJumpTest, TheColorChordIsNotTheJumpChord) {
    loadFourLines({kRed, kGreen, kRed});
    next();
    press(KeyType::Highlight);
    next();  // F3 inside the color chord ends it, and starts a jump
    EXPECT_TRUE(inJumpChord());
    EXPECT_EQ(selected(), "bb");
}

TEST_F(SessionJumpTest, LettersTypeNormallyWithNoChord) {
    type("rgba");
    EXPECT_EQ(editorText(), "rgba");
}

// ---- the shortcut bar ----

TEST_F(SessionJumpTest, TheShortcutBarOffersF3OnlyWhenThereAreHighlights) {
    type("hello");
    EXPECT_FALSE(has(session.shortcuts(), {"F3", "Next highlight"}));
    session.editor().setHighlights({mark(0, 1, 0, 3)});
    EXPECT_TRUE(has(session.shortcuts(), {"F3", "Next highlight"}));
}

TEST_F(SessionJumpTest, TheShortcutBarOffersF3InAReadOnlySession) {
    store.files[pathFor("notes")] = bnote::serializeDocument({"hello", {}, {{0, 1, 0, 3, 3}}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument(pathFor("notes")));
    EXPECT_TRUE(has(other.shortcuts(), {"F3", "Next highlight"}));
}

TEST_F(SessionJumpTest, TheChordBarListsEveryKeyThatWorksInTheChord) {
    loadFourLines({kRed, kGreen});
    next();
    const std::vector<bnote::Shortcut> bar = session.shortcuts();
    EXPECT_EQ(bar, (std::vector<bnote::Shortcut>{{"r/g/b", "Filter color"}, {"a", "All colors"}, {"F3", "Next"},
                                                 {"Shift+F3", "Previous"}, {"Esc", "Done"}}));
}

// ---- holding F3 or F4 on a terminal that reports which keys are held ----

namespace {

using bnote::HeldKey;

const char* const kHoldMessage = "Color: hold F4 and press r g b to mix, Backspace removes.";

std::string holdMessage(const char* colorName) {
    return std::string("Color: ") + colorName + " | hold F4 and press r g b to mix, Backspace removes.";
}

class SessionHoldTest : public SessionJumpTest {
protected:
    void SetUp() override {
        SessionJumpTest::SetUp();
        session.setHoldReporting(true);
    }
    // A key pressed while `held` is down.
    void pressHeld(HeldKey held, KeyType type, char32_t ch = U'\0') { session.handle(KeyEvent{type, ch, held}); }
    void typeHeld(HeldKey held, const std::string& text) {
        for (char32_t cp : bnote::toCodePoints(text)) pressHeld(held, KeyType::Char, cp);
    }
    // Selects characters [from, to) of the current line and presses F4. F4 is then "held" for the
    // calls to typeHeld(HeldKey::Highlight, ...) that follow.
    void pressF4On(int from, int to) {
        select(from, to);
        press(KeyType::Highlight);
    }
    // Types the keys of `color` while F4 is held.
    void mixHeld(bnote::HighlightColor color) {
        if (color == bnote::kBlack) {
            typeHeld(HeldKey::Highlight, "rr");
            return;
        }
        if (color & bnote::kRedChannel) typeHeld(HeldKey::Highlight, "r");
        if (color & bnote::kGreenChannel) typeHeld(HeldKey::Highlight, "g");
        if (color & bnote::kBlueChannel) typeHeld(HeldKey::Highlight, "b");
    }
};

}  // namespace

TEST_F(SessionHoldTest, F4HighlightsTheSelectionAndSaysHowToChooseTheColor) {
    type("hello world");
    pressF4On(0, 5);
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kYellow)}));
    EXPECT_EQ(session.message(), kHoldMessage);
}

TEST_F(SessionHoldTest, F4DoesNotStartAChordSoTheLettersStayLettersUnlessF4IsHeld) {
    type("hello world");
    pressF4On(0, 5);
    EXPECT_FALSE(has(session.shortcuts(), {"r/g/b", "Color"}));
    type("r");  // F4 is not held
    EXPECT_EQ(editorText(), "r world");
}

TEST_F(SessionHoldTest, HoldingF4AndPressingAChannelKeyRecolorsTheSelection) {
    type("hello world");
    pressF4On(0, 5);
    typeHeld(HeldKey::Highlight, "r");
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kRed)}));
    typeHeld(HeldKey::Highlight, "g");
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kYellow)}));
    typeHeld(HeldKey::Highlight, "b");
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kWhite)}));
    EXPECT_EQ(editorText(), "hello world");  // the keys are not typed
    EXPECT_EQ(session.editor().selectedText(), "hello");
}

TEST_F(SessionHoldTest, EveryOneOfTheEightColorsCanBeReachedByHolding) {
    for (int color = 0; color <= bnote::kMaxHighlightColor; ++color) {
        SCOPED_TRACE(color);
        const auto c = static_cast<bnote::HighlightColor>(color);
        session.editor().setText("hello world");
        session.editor().setHighlights({});
        pressF4On(0, 5);
        mixHeld(c);
        EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, c)}));
        press(KeyType::Escape);
    }
}

TEST_F(SessionHoldTest, EachNewF4PressStartsMixingFromBlackAgain) {
    type("hello world");
    pressF4On(0, 5);
    typeHeld(HeldKey::Highlight, "r");
    press(KeyType::Highlight);  // F4 let go and pressed again
    typeHeld(HeldKey::Highlight, "g");
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kGreen)}));
}

TEST_F(SessionHoldTest, TheMessageNamesTheColor) {
    type("hello world");
    pressF4On(0, 5);
    typeHeld(HeldKey::Highlight, "r");
    EXPECT_EQ(session.message(), holdMessage("red"));
    typeHeld(HeldKey::Highlight, "g");
    EXPECT_EQ(session.message(), holdMessage("yellow"));
}

TEST_F(SessionHoldTest, HoldingF4AndPressingBackspaceRemovesTheHighlights) {
    type("hello world");
    pressF4On(0, 5);
    typeHeld(HeldKey::Highlight, "r");
    pressHeld(HeldKey::Highlight, KeyType::Backspace);
    EXPECT_TRUE(highlights().empty());
    EXPECT_EQ(editorText(), "hello world");  // the selected text is not deleted
    EXPECT_EQ(session.editor().selectedText(), "hello");
}

TEST_F(SessionHoldTest, HoldingF4AndPressingBackspaceRemovesOnlyTheSelectedPart) {
    type("hello world");
    pressF4On(0, 11);
    press(KeyType::Escape);
    pressF4On(3, 6);
    pressHeld(HeldKey::Highlight, KeyType::Backspace);
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 3), mark(0, 6, 0, 11)}));
}

TEST_F(SessionHoldTest, ABackspaceWithoutF4HeldStillDeletesText) {
    type("hello");
    pressF4On(0, 2);
    press(KeyType::Backspace);
    EXPECT_EQ(editorText(), "llo");
}

TEST_F(SessionHoldTest, OtherKeysPressedWhileF4IsHeldDoWhatTheyAlwaysDo) {
    type("hello world");
    pressF4On(0, 5);
    typeHeld(HeldKey::Highlight, "x");
    EXPECT_EQ(editorText(), "x world");
    EXPECT_TRUE(highlights().empty());  // the highlighted text was replaced
    pressHeld(HeldKey::Highlight, KeyType::End);
    EXPECT_FALSE(session.editor().hasSelection());
}

TEST_F(SessionHoldTest, ChannelKeysTypeNormallyWithNothingHeld) {
    type("rgba");
    EXPECT_EQ(editorText(), "rgba");
}

TEST_F(SessionHoldTest, HoldingF4RecolorsAndMakesTheDocumentUnsaved) {
    type("hello world");
    saveAs("notes");
    pressF4On(0, 5);
    press(KeyType::Escape);
    press(KeyType::Save);
    ASSERT_FALSE(session.hasUnsavedChanges());
    pressF4On(0, 5);
    typeHeld(HeldKey::Highlight, "b");
    EXPECT_TRUE(session.hasUnsavedChanges());
    press(KeyType::Save);
    EXPECT_EQ(storedHighlights("notes"), (std::vector<bnote::StoredHighlight>{{0, 0, 0, 5, bnote::kBlue}}));
}

TEST_F(SessionHoldTest, ANamedDocumentAutosavesAHeldColorChange) {
    type("hello world");
    saveAs("notes");
    pressF4On(0, 5);
    typeHeld(HeldKey::Highlight, "r");
    now += 11;
    session.tick();
    EXPECT_FALSE(session.hasUnsavedChanges());
    EXPECT_EQ(storedHighlights("notes"), (std::vector<bnote::StoredHighlight>{{0, 0, 0, 5, bnote::kRed}}));
}

TEST_F(SessionHoldTest, ADocumentOpenInAnotherSessionRefusesTheHeldColorKeys) {
    store.files[pathFor("notes")] = bnote::serializeDocument({"hello", {}, {{0, 0, 0, 3, 3}}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    Session other{store, [this] { return now; }, kDefaultDir};
    other.setHoldReporting(true);
    ASSERT_TRUE(other.openDocument(pathFor("notes")));
    ASSERT_TRUE(other.readOnly());

    other.handle({KeyType::ShiftRight, U'\0'});
    other.handle({KeyType::Char, U'r', HeldKey::Highlight});
    EXPECT_EQ(other.message(), kReadOnlyMessage);
    EXPECT_EQ(other.editor().highlights().all(), (Marked{mark(0, 0, 0, 3, bnote::kYellow)}));
}

TEST_F(SessionHoldTest, APlainTextFileTypesTheLetterBecauseItCannotHoldHighlights) {
    store.files["C:\\work\\plain.txt"] = "hello";
    ASSERT_TRUE(session.openDocument("C:\\work\\plain.txt"));
    press(KeyType::End);
    typeHeld(HeldKey::Highlight, "r");
    EXPECT_EQ(editorText(), "hellor");
}

// ---- holding F3 ----

TEST_F(SessionHoldTest, F3JumpsButDoesNotStartAChord) {
    loadFourLines({kRed, kGreen});
    next();
    EXPECT_EQ(selected(), "aa");
    EXPECT_FALSE(inJumpChord());
}

TEST_F(SessionHoldTest, HoldingF3AndPressingAChannelKeyJumpsToThatColorOnly) {
    loadFourLines({kGreen, kRed, kGreen, kRed});
    next();
    ASSERT_EQ(selected(), "aa");
    typeHeld(HeldKey::Jump, "r");
    EXPECT_EQ(selected(), "bb");
    EXPECT_EQ(session.message(), "Highlight 1 of 2 (red)");
    EXPECT_EQ(editorText(), "xaa\nxbb\nxcc\nxdd");  // the key was not typed
}

TEST_F(SessionHoldTest, TheHeldFilterColorIsMixedAndExact) {
    loadFourLines({kRed, kYellow, kGreen});
    next();
    typeHeld(HeldKey::Jump, "r");
    typeHeld(HeldKey::Jump, "g");
    EXPECT_EQ(selected(), "bb");
    EXPECT_EQ(session.message(), "Highlight 1 of 1 (yellow)");
}

TEST_F(SessionHoldTest, HeldKeyAGoesBackToAllColors) {
    loadFourLines({kRed, kGreen});
    next();
    typeHeld(HeldKey::Jump, "g");
    ASSERT_EQ(selected(), "bb");
    typeHeld(HeldKey::Jump, "a");
    EXPECT_EQ(selected(), "aa");  // looked for again from where F3 was pressed
    EXPECT_EQ(session.message(), "Highlight 1 of 2");
}

TEST_F(SessionHoldTest, EachHeldKeyJumpsFromWhereF3WasPressedNotFromTheLastLanding) {
    loadFourLines({kRed, kGreen, kBlue});
    next();
    ASSERT_EQ(selected(), "aa");
    typeHeld(HeldKey::Jump, "r");
    EXPECT_EQ(selected(), "aa");
    EXPECT_EQ(session.message(), "Highlight 1 of 1 (red)");
}

TEST_F(SessionHoldTest, NoMatchIsReportedAndAnotherHeldKeyCanChangeTheFilter) {
    loadFourLines({kRed, kGreen});
    next();
    typeHeld(HeldKey::Jump, "b");
    EXPECT_EQ(session.message(), "No blue highlights.");
    typeHeld(HeldKey::Jump, "b");  // blue off again: black
    typeHeld(HeldKey::Jump, "g");  // green
    EXPECT_EQ(selected(), "bb");
}

TEST_F(SessionHoldTest, TheFilterIsRememberedWhenF3IsPressedAgain) {
    loadFourLines({kGreen, kRed, kGreen, kRed});
    next();
    typeHeld(HeldKey::Jump, "r");
    ASSERT_EQ(selected(), "bb");
    next();
    EXPECT_EQ(selected(), "dd");
    EXPECT_EQ(session.message(), "Highlight 2 of 2 (red)");
}

TEST_F(SessionHoldTest, HoldingF3WithNoHighlightsTypesTheLetter) {
    type("hello");
    next();
    ASSERT_EQ(session.message(), "No highlights.");
    typeHeld(HeldKey::Jump, "r");
    EXPECT_EQ(editorText(), "hellor");
}

TEST_F(SessionHoldTest, OtherKeysPressedWhileF3IsHeldDoWhatTheyAlwaysDo) {
    loadFourLines({kRed, kGreen});
    next();
    typeHeld(HeldKey::Jump, "x");
    EXPECT_EQ(editorText(), "xx\nxbb\nxcc\nxdd");  // typed over the selected highlight
}

TEST_F(SessionHoldTest, HoldingF3WorksInAReadOnlySession) {
    store.files[pathFor("notes")] = bnote::serializeDocument({"hello", {}, {{0, 1, 0, 3, 1}, {0, 3, 0, 5, 2}}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    Session other{store, [this] { return now; }, kDefaultDir};
    other.setHoldReporting(true);
    ASSERT_TRUE(other.openDocument(pathFor("notes")));
    ASSERT_TRUE(other.readOnly());
    other.handle({KeyType::JumpNext, U'\0'});
    other.handle({KeyType::Char, U'g', HeldKey::Jump});
    EXPECT_EQ(other.editor().selectedText(), "lo");
}

// ---- the shortcut bar when holds are reported ----

TEST_F(SessionHoldTest, TheBarSaysWhatHoldingF4DoesWhenTextIsSelected) {
    type("hello world");
    EXPECT_FALSE(has(session.shortcuts(), {"Hold F4 + r/g/b", "Color"}));
    select(0, 5);
    EXPECT_TRUE(has(session.shortcuts(), {"F4", "Highlight"}));
    EXPECT_TRUE(has(session.shortcuts(), {"Hold F4 + r/g/b", "Color"}));
    EXPECT_TRUE(has(session.shortcuts(), {"Hold F4 + Backspace", "Remove"}));
}

TEST_F(SessionHoldTest, TheBarSaysWhatHoldingF3DoesWhenThereAreHighlights) {
    type("hello");
    EXPECT_FALSE(has(session.shortcuts(), {"Hold F3 + r/g/b/a", "Filter color"}));
    session.editor().setHighlights({mark(0, 1, 0, 3)});
    EXPECT_TRUE(has(session.shortcuts(), {"F3", "Next highlight"}));
    EXPECT_TRUE(has(session.shortcuts(), {"Hold F3 + r/g/b/a", "Filter color"}));
}

TEST_F(SessionHoldTest, TheBarDoesNotOfferHoldF4WhereHighlightingIsRefused) {
    store.files["C:\\work\\plain.txt"] = "hello";
    ASSERT_TRUE(session.openDocument("C:\\work\\plain.txt"));
    select(0, 2);
    EXPECT_FALSE(has(session.shortcuts(), {"Hold F4 + r/g/b", "Color"}));
}

// ---- documents saved by earlier versions ----

namespace {

class SessionLegacyFileTest : public SessionJumpTest {
protected:
    // A document as the first version of highlights saved it: four numbers on each highlight line.
    static std::string legacyHighlightFile() {
        return "BNOTE 1\nCURRENT 11\nhello worldVERSIONS 1\nVERSION 0 1700000000 11\nhello world"
               "HIGHLIGHTS 2\n0 0 0 5\n0 6 0 11\n";
    }
    // A document saved before highlights existed: nothing after the versions.
    static std::string beforeHighlightsFile() {
        return "BNOTE 1\nCURRENT 11\nhello worldVERSIONS 1\nVERSION 0 1700000000 11\nhello world";
    }
    // Opens the old document `name` and agrees to upgrade it, for tests of what happens to it afterwards.
    void openAndUpgrade(const std::string& name) {
        ASSERT_TRUE(session.openDocument(pathFor(name)));
        ASSERT_EQ(session.mode(), SessionMode::ConfirmUpgrade);
        type("y");
        ASSERT_EQ(session.mode(), SessionMode::Editing);
    }
};

}  // namespace

TEST_F(SessionLegacyFileTest, ADocumentFromBeforeHighlightsOpensWithNone) {
    store.files[pathFor("old")] = beforeHighlightsFile();
    ASSERT_TRUE(session.openDocument(pathFor("old")));
    EXPECT_EQ(editorText(), "hello world");
    EXPECT_TRUE(highlights().empty());
    EXPECT_FALSE(session.hasUnsavedChanges());
    EXPECT_EQ(session.history().size(), 1u);
}

TEST_F(SessionLegacyFileTest, ADocumentFromBeforeHighlightsCanBeHighlightedAndSaved) {
    store.files[pathFor("old")] = beforeHighlightsFile();
    openAndUpgrade("old");
    highlight(0, 5);
    press(KeyType::Save);
    EXPECT_EQ(storedHighlights("old"), (std::vector<bnote::StoredHighlight>{{0, 0, 0, 5, 3}}));
    EXPECT_EQ(session.history().size(), 1u);
}

TEST_F(SessionLegacyFileTest, HighlightsWithoutColorsOpenAsYellow) {
    store.files[pathFor("old")] = legacyHighlightFile();
    ASSERT_TRUE(session.openDocument(pathFor("old")));
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kYellow), mark(0, 6, 0, 11, bnote::kYellow)}));
    EXPECT_EQ(editorText(), "hello world");
}

TEST_F(SessionLegacyFileTest, OpeningAnOldFileDoesNotMarkItUnsavedOrChangeIt) {
    store.files[pathFor("old")] = legacyHighlightFile();
    ASSERT_TRUE(session.openDocument(pathFor("old")));
    EXPECT_FALSE(session.hasUnsavedChanges());
    EXPECT_EQ(session.message().find("damaged"), std::string::npos);
    EXPECT_EQ(store.files[pathFor("old")], legacyHighlightFile());  // nothing is rewritten just by opening
}

TEST_F(SessionLegacyFileTest, TheNextSaveWritesTheCurrentFormatAndKeepsEverything) {
    store.files[pathFor("old")] = legacyHighlightFile();
    openAndUpgrade("old");
    press(KeyType::End);
    type("!");
    press(KeyType::Save);

    const std::string saved = store.files[pathFor("old")];
    EXPECT_NE(saved.find("HIGHLIGHTS 2\n0 0 0 5 3\n0 6 0 11 3\n"), std::string::npos);
    EXPECT_EQ(storedHighlights("old"),
              (std::vector<bnote::StoredHighlight>{{0, 0, 0, 5, 3}, {0, 6, 0, 11, 3}}));

    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument(pathFor("old")));
    EXPECT_EQ(other.editor().text(), "hello world!");
    EXPECT_EQ(other.editor().highlights().all(),
              (Marked{mark(0, 0, 0, 5, bnote::kYellow), mark(0, 6, 0, 11, bnote::kYellow)}));
    EXPECT_FALSE(other.hasUnsavedChanges());
}

TEST_F(SessionLegacyFileTest, AnOldHighlightCanBeRecoloredAndTheColorIsSaved) {
    store.files[pathFor("old")] = legacyHighlightFile();
    openAndUpgrade("old");
    startChord(0, 5);
    type("b");
    press(KeyType::Save);
    EXPECT_EQ(storedHighlights("old"),
              (std::vector<bnote::StoredHighlight>{{0, 0, 0, 5, 4}, {0, 6, 0, 11, 3}}));
}

TEST_F(SessionLegacyFileTest, AnOldFileTakesPartInJumping) {
    store.files[pathFor("old")] = legacyHighlightFile();
    openAndUpgrade("old");
    press(KeyType::Home);
    press(KeyType::JumpNext);
    EXPECT_EQ(selected(), "world");
    EXPECT_EQ(session.message(), "Highlight 2 of 2");
    type("g");  // yellow is red + green, so green alone is not it
    EXPECT_EQ(session.message(), "No green highlights.");
    type("r");  // red + green: yellow, which is what the old highlights became
    EXPECT_EQ(session.message(), "Highlight 2 of 2 (yellow)");  // the first one starts where the jump did
    EXPECT_EQ(selected(), "world");
}

TEST_F(SessionLegacyFileTest, AnOldFileThatIsOpenElsewhereIsStillReadOnlyAndReadable) {
    store.files[pathFor("old")] = legacyHighlightFile();
    ASSERT_TRUE(session.openDocument(pathFor("old")));
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument(pathFor("old")));
    EXPECT_TRUE(other.readOnly());
    EXPECT_EQ(other.editor().highlights().all().size(), 2u);
    EXPECT_EQ(store.files[pathFor("old")], legacyHighlightFile());
}

TEST_F(SessionLegacyFileTest, ADamagedHighlightLineStillOpensTheTextAndAsksBeforeUpgradingIt) {
    const std::string damaged = "BNOTE 1\nCURRENT 2\nhiVERSIONS 0\nHIGHLIGHTS 1\n0 0 0\n";
    store.files[pathFor("bad")] = damaged;
    ASSERT_TRUE(session.openDocument(pathFor("bad")));
    EXPECT_EQ(editorText(), "hi");
    EXPECT_TRUE(highlights().empty());
    EXPECT_EQ(session.mode(), SessionMode::ConfirmUpgrade);  // it is in an old format, so it asks first
    EXPECT_EQ(store.files[pathFor("bad")], damaged);
    EXPECT_EQ(store.writes, 0);
}

// ---- documents saved in a newer format than this bnote knows ----

namespace {

class SessionFormatVersionTest : public SessionLegacyFileTest {
protected:
    // A document in a format later than this version knows, though it starts like one it does.
    static std::string newerFormatFile() {
        return "BNOTE 3\nCURRENT 11\nhello worldVERSIONS 1\nVERSION 0 1700000000 11\nhello world"
               "HIGHLIGHTS 1\n0 0 0 5 1\nA BLOCK FROM THE FUTURE\n";
    }
    std::string newerFormatMessage(int format) const {
        return "Could not open future: it was saved by a newer bnote (file format " + std::to_string(format) +
               "; this one reads up to " + std::to_string(bnote::kFormatVersion) + ").";
    }
};

}  // namespace

TEST_F(SessionFormatVersionTest, NewDocumentsAreSavedInTheCurrentFormat) {
    type("hello");
    saveAs("notes");
    const std::string& bytes = store.files[pathFor("notes")];
    EXPECT_EQ(bytes.rfind("BNOTE " + std::to_string(bnote::kFormatVersion) + "\nCURRENT ", 0), 0u);
}

TEST_F(SessionFormatVersionTest, ThisProgramCanAlwaysOpenWhatItWrites) {
    // If this failed, every document saved here would be refused by the program that saved it.
    EXPECT_FALSE(bnote::newerFormatOf(bnote::serializeDocument({"x", {}})).has_value());
}

TEST_F(SessionFormatVersionTest, ADocumentInANewerFormatIsRefusedAndSaysWhichFormatItIs) {
    type("mine");
    store.files[pathFor("future")] = newerFormatFile();
    EXPECT_FALSE(session.openDocument(pathFor("future")));
    EXPECT_EQ(session.message(), newerFormatMessage(3));
    EXPECT_EQ(editorText(), "mine");  // nothing changed
    EXPECT_FALSE(session.readOnly());
    EXPECT_EQ(store.files[pathFor("future")], newerFormatFile());
}

TEST_F(SessionFormatVersionTest, ARefusedDocumentIsNeitherLockedNorWritten) {
    store.files[pathFor("future")] = newerFormatFile();
    EXPECT_FALSE(session.openDocument(pathFor("future")));
    session.saveOnClose();
    now += 100;
    session.tick();
    EXPECT_TRUE(store.locks.empty());
    EXPECT_EQ(store.writes, 0);
    EXPECT_EQ(store.files[pathFor("future")], newerFormatFile());
}

TEST_F(SessionFormatVersionTest, ANewerFileIsReportedAsNewerNotAsDamaged) {
    store.files[pathFor("future")] = "BNOTE 40\n\x01\x02 a layout nobody here knows";
    EXPECT_FALSE(session.openDocument(pathFor("future")));
    EXPECT_EQ(session.message(), newerFormatMessage(40));
    EXPECT_EQ(session.message().find("damaged"), std::string::npos);
}

TEST_F(SessionFormatVersionTest, ADamagedFileIsStillReportedAsDamaged) {
    store.files[pathFor("bad")] = "BNOTE 2\nCURRENT 99\nabc";
    EXPECT_FALSE(session.openDocument(pathFor("bad")));
    EXPECT_NE(session.message().find("damaged"), std::string::npos);
}

TEST_F(SessionFormatVersionTest, AfterARefusedDocumentAnotherOneOpensAndEditsAsUsual) {
    store.files[pathFor("future")] = newerFormatFile();
    store.files[pathFor("old")] = beforeHighlightsFile();
    EXPECT_FALSE(session.openDocument(pathFor("future")));
    openAndUpgrade("old");
    EXPECT_FALSE(session.readOnly());
    type("!");
    EXPECT_EQ(editorText(), "hello world!");
}

TEST_F(SessionFormatVersionTest, ADocumentOpenElsewhereKeepsItsOwnReadOnlyMessage) {
    type("hello");
    saveAs("notes");
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument(pathFor("notes")));
    ASSERT_TRUE(other.readOnly());
    EXPECT_EQ(other.message(), "Opened notes read-only: another session has it open.");
    other.handle({KeyType::Char, U'x'});
    EXPECT_EQ(other.message(), kReadOnlyMessage);
}

// ---- upgrading documents saved in an older format ----

namespace {

const std::string kSettingsPath = "C:\\settings\\settings.txt";
const char* const kUpgradePrompt = "Older file format. Upgrading makes it unreadable by earlier versions of bnote.";
const char* const kNotUpgradedNotice = "Read-only: this file is in an older format and was not upgraded.";

class SessionUpgradeTest : public SessionFormatVersionTest {
protected:
    void SetUp() override {
        SessionFormatVersionTest::SetUp();
        session.setSettingsFile(kSettingsPath);
    }
    // Puts an old-format document in the store and opens it, which leaves the question unanswered.
    void openOld(const std::string& name = "old", const std::string& bytes = beforeHighlightsFile()) {
        store.files[pathFor(name)] = bytes;
        ASSERT_TRUE(session.openDocument(pathFor(name)));
    }
    bool asking() const { return session.mode() == SessionMode::ConfirmUpgrade; }
    std::optional<bnote::StoredDocument> stored(const std::string& name) {
        return bnote::parseDocument(store.files[pathFor(name)]);
    }
    bool isCurrentFormat(const std::string& name) {
        return store.files[pathFor(name)].rfind("BNOTE 2\nCURRENT ", 0) == 0;
    }
    // A new session on the same store and settings, as the next launch would be.
    std::unique_ptr<Session> nextLaunch() {
        auto next = std::make_unique<Session>(store, [this] { return now; }, kDefaultDir);
        next->setSettingsFile(kSettingsPath);
        return next;
    }
};

}  // namespace

TEST_F(SessionUpgradeTest, OpeningAnOldDocumentAsksBeforeTouchingIt) {
    openOld();
    EXPECT_TRUE(asking());
    EXPECT_EQ(session.upgradePrompt(), kUpgradePrompt);
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
    EXPECT_EQ(store.writes, 0);
    EXPECT_EQ(editorText(), "hello world");  // it is loaded, ready for the answer
}

TEST_F(SessionUpgradeTest, ThePromptWarnsThatEarlierVersionsCannotOpenTheUpgradedFile) {
    openOld();
    EXPECT_NE(session.upgradePrompt().find("unreadable by earlier versions of bnote"), std::string::npos);
}

TEST_F(SessionUpgradeTest, TheShortcutBarListsTheAnswers) {
    openOld();
    EXPECT_EQ(session.shortcuts(), (std::vector<bnote::Shortcut>{{"Y", "Upgrade"},
                                                                 {"A", "Always upgrade"},
                                                                 {"N or Esc", "Not now (read-only)"}}));
}

TEST_F(SessionUpgradeTest, EveryOldFormatAsksIncludingOnesWithHighlights) {
    openOld("plain", beforeHighlightsFile());
    EXPECT_TRUE(asking());
    openOld("colorless", legacyHighlightFile());
    EXPECT_TRUE(asking());
    openOld("colored", "BNOTE 1\nCURRENT 11\nhello worldVERSIONS 0\nHIGHLIGHTS 1\n0 0 0 5 1\n");
    EXPECT_TRUE(asking());
    EXPECT_EQ(highlights(), (Marked{mark(0, 0, 0, 5, bnote::kRed)}));
}

TEST_F(SessionUpgradeTest, KeysThatAreNotAnswersDoNothing) {
    openOld();
    type("xwq");
    press(KeyType::Enter);
    press(KeyType::Up);
    press(KeyType::Save);
    press(KeyType::Highlight);
    press(KeyType::JumpNext);
    EXPECT_TRUE(asking());
    EXPECT_EQ(editorText(), "hello world");
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
    EXPECT_EQ(session.upgradePrompt(), kUpgradePrompt);  // still there after the keys
}

TEST_F(SessionUpgradeTest, NothingIsWrittenWhileTheQuestionIsOpen) {
    openOld();
    session.saveOnClose();
    now += 1000;
    session.tick();
    EXPECT_EQ(store.writes, 0);
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
}

TEST_F(SessionUpgradeTest, YesUpgradesTheFileAtOnceWithoutChangingWhatItHolds) {
    openOld("old", legacyHighlightFile());
    type("y");
    EXPECT_FALSE(asking());
    EXPECT_TRUE(isCurrentFormat("old"));
    const auto doc = stored("old");
    ASSERT_TRUE(doc.has_value());
    EXPECT_EQ(doc->current, "hello world");
    ASSERT_EQ(doc->versions.size(), 1u);  // no version is added by upgrading
    EXPECT_EQ(doc->versions[0].text, "hello world");
    EXPECT_EQ(doc->versions[0].unixSeconds, 1700000000);
    EXPECT_EQ(doc->highlights, (std::vector<bnote::StoredHighlight>{{0, 0, 0, 5, 3}, {0, 6, 0, 11, 3}}));
}

TEST_F(SessionUpgradeTest, AfterUpgradingTheDocumentIsEditedAndSavedAsUsual) {
    openOld();
    type("y");
    EXPECT_EQ(session.message(), "Upgraded old. Earlier versions of bnote can no longer open it.");
    EXPECT_FALSE(session.readOnly());
    EXPECT_FALSE(session.hasUnsavedChanges());
    press(KeyType::End);
    type("!");
    press(KeyType::Save);
    EXPECT_EQ(stored("old")->current, "hello world!");
    EXPECT_EQ(stored("old")->versions.size(), 2u);
}

TEST_F(SessionUpgradeTest, UppercaseYAnswersToo) {
    openOld();
    press(KeyType::Char, U'Y');
    EXPECT_TRUE(isCurrentFormat("old"));
}

TEST_F(SessionUpgradeTest, YesDoesNotRememberTheAnswer) {
    openOld();
    type("y");
    EXPECT_EQ(store.files.count(kSettingsPath), 0u);
    store.files[pathFor("second")] = beforeHighlightsFile();
    auto next = nextLaunch();
    ASSERT_TRUE(next->openDocument(pathFor("second")));
    EXPECT_EQ(next->mode(), SessionMode::ConfirmUpgrade);
}

TEST_F(SessionUpgradeTest, AlwaysUpgradesNowAndRemembersTheChoice) {
    openOld();
    type("a");
    EXPECT_FALSE(asking());
    EXPECT_TRUE(isCurrentFormat("old"));
    EXPECT_EQ(store.files[kSettingsPath], "auto-upgrade yes\n");
}

TEST_F(SessionUpgradeTest, AfterAlwaysOldFilesAreUpgradedWithoutAsking) {
    openOld();
    type("a");
    store.files[pathFor("second")] = legacyHighlightFile();
    auto next = nextLaunch();
    ASSERT_TRUE(next->openDocument(pathFor("second")));
    EXPECT_EQ(next->mode(), SessionMode::Editing);
    EXPECT_FALSE(next->readOnly());
    EXPECT_TRUE(isCurrentFormat("second"));
    EXPECT_EQ(next->message(), "Opened second (upgraded to the current format).");
    EXPECT_EQ(next->editor().highlights().all(), (Marked{mark(0, 0, 0, 5), mark(0, 6, 0, 11)}));
}

TEST_F(SessionUpgradeTest, TheSettingAppliesToTheSessionThatMadeItToo) {
    openOld();
    type("a");
    store.files[pathFor("second")] = beforeHighlightsFile();
    ASSERT_TRUE(session.openDocument(pathFor("second")));
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_TRUE(isCurrentFormat("second"));
}

TEST_F(SessionUpgradeTest, AFileAlreadyInTheCurrentFormatNeverAsks) {
    type("hello");
    saveAs("notes");
    store.locks.clear();  // the session that saved it has closed
    auto next = nextLaunch();
    ASSERT_TRUE(next->openDocument(pathFor("notes")));
    EXPECT_EQ(next->mode(), SessionMode::Editing);
    EXPECT_EQ(next->message(), "Opened notes.");
}

TEST_F(SessionUpgradeTest, APlainTextFileNeverAsks) {
    store.files["C:\\work\\plain.txt"] = "BNOTE 1\nCURRENT 2\nhiVERSIONS 0\n";
    ASSERT_TRUE(session.openDocument("C:\\work\\plain.txt"));
    EXPECT_EQ(session.mode(), SessionMode::Editing);
}

TEST_F(SessionUpgradeTest, NotNowOpensItReadOnlyAndUntouched) {
    openOld();
    type("n");
    EXPECT_FALSE(asking());
    EXPECT_TRUE(session.readOnly());
    EXPECT_EQ(session.message(), "Opened old read-only: it was not upgraded.");
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
    EXPECT_EQ(editorText(), "hello world");
}

TEST_F(SessionUpgradeTest, EscapeMeansNotNow) {
    openOld();
    press(KeyType::Escape);
    EXPECT_FALSE(asking());
    EXPECT_TRUE(session.readOnly());
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
}

TEST_F(SessionUpgradeTest, ADocumentThatWasNotUpgradedCannotBeChangedOrSaved) {
    openOld();
    type("n");
    type("x");
    EXPECT_EQ(session.message(), kNotUpgradedNotice);
    press(KeyType::Save);
    EXPECT_EQ(session.message(), kNotUpgradedNotice);
    select(0, 3);
    press(KeyType::Highlight);
    EXPECT_EQ(session.message(), kNotUpgradedNotice);
    press(KeyType::Escape);
    press(KeyType::Quit);  // nothing unsaved, so it simply quits
    session.saveOnClose();
    now += 1000;
    session.tick();
    EXPECT_EQ(editorText(), "hello world");
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
    EXPECT_EQ(store.writes, 0);
}

TEST_F(SessionUpgradeTest, ADocumentThatWasNotUpgradedCannotBeRevertedInTheHistory) {
    openOld();
    type("n");
    press(KeyType::History);
    ASSERT_EQ(session.mode(), SessionMode::History);
    type("r");
    EXPECT_EQ(session.message(), kNotUpgradedNotice);
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
}

TEST_F(SessionUpgradeTest, ADocumentThatWasNotUpgradedCanStillBeReadSearchedAndJumpedThrough) {
    openOld("old", legacyHighlightFile());
    type("n");
    press(KeyType::JumpNext);
    EXPECT_EQ(selected(), "hello");
    press(KeyType::Find);
    EXPECT_EQ(session.mode(), SessionMode::Find);
}

TEST_F(SessionUpgradeTest, NotNowDoesNotRememberAnything) {
    openOld();
    type("n");
    EXPECT_EQ(store.files.count(kSettingsPath), 0u);
    auto next = nextLaunch();
    ASSERT_TRUE(next->openDocument(pathFor("old")));
    EXPECT_EQ(next->mode(), SessionMode::ConfirmUpgrade);  // asked again
}

TEST_F(SessionUpgradeTest, ADocumentThatWasNotUpgradedDoesNotHoldTheEditLock) {
    openOld();
    type("n");
    EXPECT_TRUE(store.locks.empty());
}

TEST_F(SessionUpgradeTest, QuittingAtTheQuestionWorks) {
    openOld();
    press(KeyType::Quit);
    EXPECT_TRUE(session.quitRequested());
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
}

TEST_F(SessionUpgradeTest, ADocumentOpenInAnotherSessionIsNotAskedAboutAndIsLeftAlone) {
    store.files[pathFor("old")] = beforeHighlightsFile();
    store.locks.insert(pathFor("old"));  // another session has it
    ASSERT_TRUE(session.openDocument(pathFor("old")));
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_TRUE(session.readOnly());
    EXPECT_EQ(session.message(), "Opened old read-only: another session has it open.");
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
}

TEST_F(SessionUpgradeTest, AutoUpgradeLeavesADocumentOpenInAnotherSessionAlone) {
    store.files[kSettingsPath] = "auto-upgrade yes\n";
    session.setSettingsFile(kSettingsPath);
    store.files[pathFor("old")] = beforeHighlightsFile();
    store.locks.insert(pathFor("old"));
    ASSERT_TRUE(session.openDocument(pathFor("old")));
    EXPECT_TRUE(session.readOnly());
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
}

TEST_F(SessionUpgradeTest, AFailedUpgradeKeepsTheOldFileAndOpensItReadOnly) {
    openOld();
    store.failingPaths.insert(pathFor("old"));
    type("y");
    EXPECT_FALSE(asking());
    EXPECT_EQ(session.message(), "Could not upgrade old: writing the file failed.");
    EXPECT_TRUE(session.readOnly());
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
    type("x");
    EXPECT_EQ(session.message(), kNotUpgradedNotice);
}

TEST_F(SessionUpgradeTest, AFailedAutomaticUpgradeAlsoKeepsTheOldFile) {
    store.files[kSettingsPath] = "auto-upgrade yes\n";
    session.setSettingsFile(kSettingsPath);
    store.files[pathFor("old")] = beforeHighlightsFile();
    store.failingPaths.insert(pathFor("old"));
    ASSERT_TRUE(session.openDocument(pathFor("old")));
    EXPECT_EQ(session.message(), "Could not upgrade old: writing the file failed.");
    EXPECT_TRUE(session.readOnly());
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
}

TEST_F(SessionUpgradeTest, UpgradingKeepsTheOldFileAsABackupBesideIt) {
    openOld("old", legacyHighlightFile());
    type("y");
    EXPECT_TRUE(isCurrentFormat("old"));
    EXPECT_EQ(store.files[pathFor("old") + ".bak"], legacyHighlightFile());
}

TEST_F(SessionUpgradeTest, AnAutomaticUpgradeKeepsABackupToo) {
    store.files[kSettingsPath] = "auto-upgrade yes\n";
    session.setSettingsFile(kSettingsPath);
    store.files[pathFor("old")] = beforeHighlightsFile();
    ASSERT_TRUE(session.openDocument(pathFor("old")));
    EXPECT_TRUE(isCurrentFormat("old"));
    EXPECT_EQ(store.files[pathFor("old") + ".bak"], beforeHighlightsFile());
}

TEST_F(SessionUpgradeTest, NoBackupIsMadeUnlessTheFileIsUpgraded) {
    openOld();
    type("n");
    EXPECT_EQ(store.files.count(pathFor("old") + ".bak"), 0u);
}

TEST_F(SessionUpgradeTest, AFileAlreadyInTheCurrentFormatGetsNoBackup) {
    openOld();
    type("y");
    store.files.erase(pathFor("old") + ".bak");
    auto next = nextLaunch();
    ASSERT_TRUE(next->openDocument(pathFor("old")));
    EXPECT_EQ(store.files.count(pathFor("old") + ".bak"), 0u);
}

TEST_F(SessionUpgradeTest, TheBackupIsWrittenBeforeTheFileIsRewritten) {
    openOld();
    store.failingPaths.insert(pathFor("old"));  // the rewrite will fail
    type("y");
    EXPECT_EQ(store.files[pathFor("old") + ".bak"], beforeHighlightsFile());
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
}

TEST_F(SessionUpgradeTest, WithoutABackupTheFileIsNotUpgraded) {
    openOld();
    store.failingPaths.insert(pathFor("old") + ".bak");
    type("y");
    EXPECT_FALSE(asking());
    EXPECT_EQ(session.message(), "Could not upgrade old: its backup could not be written.");
    EXPECT_TRUE(session.readOnly());
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
    type("x");
    EXPECT_EQ(session.message(), kNotUpgradedNotice);
}

TEST_F(SessionUpgradeTest, WithoutABackupAnAutomaticUpgradeLeavesTheFileAlone) {
    store.files[kSettingsPath] = "auto-upgrade yes\n";
    session.setSettingsFile(kSettingsPath);
    store.files[pathFor("old")] = beforeHighlightsFile();
    store.failingPaths.insert(pathFor("old") + ".bak");
    ASSERT_TRUE(session.openDocument(pathFor("old")));
    EXPECT_EQ(session.message(), "Could not upgrade old: its backup could not be written.");
    EXPECT_TRUE(session.readOnly());
    EXPECT_EQ(store.files[pathFor("old")], beforeHighlightsFile());
}

namespace {

// An old-format document whose text is `text`, so that two of them are never the same bytes.
std::string oldFileHolding(const std::string& text) {
    return "BNOTE 1\nCURRENT " + std::to_string(text.size()) + "\n" + text + "VERSIONS 0\n";
}

}  // namespace

TEST_F(SessionUpgradeTest, AnotherUpgradeKeepsTheEarlierBackupBesideTheNewOne) {
    const std::string path = pathFor("old");
    store.files[path] = oldFileHolding("first");
    {
        auto launch = nextLaunch();
        ASSERT_TRUE(launch->openDocument(path));
        launch->handle({KeyType::Char, U'y'});
    }
    ASSERT_EQ(store.files[path + ".bak"], oldFileHolding("first"));
    // The file goes back to an old format, as when it was saved again by an older bnote.
    store.files[path] = oldFileHolding("second");
    auto launch = nextLaunch();
    ASSERT_TRUE(launch->openDocument(path));
    launch->handle({KeyType::Char, U'y'});
    EXPECT_EQ(store.files[path + ".bak"], oldFileHolding("second"));
    EXPECT_EQ(store.files[path + ".bak.1"], oldFileHolding("first"));
    EXPECT_EQ(store.files.count(path + ".bak.2"), 0u);
}

TEST_F(SessionUpgradeTest, BackupsBuildUpToTheLimitAndThenOnlyTheOldestGoes) {
    const std::string path = pathFor("old");
    const int upgrades = bnote::kMaxUpgradeBackups + 2;
    for (int i = 1; i <= upgrades; ++i) {
        store.files[path] = oldFileHolding("version " + std::to_string(i));
        auto launch = nextLaunch();
        ASSERT_TRUE(launch->openDocument(path));
        launch->handle({KeyType::Char, U'y'});
        ASSERT_TRUE(isCurrentFormat("old")) << "upgrade " << i;
    }
    // The newest is ".bak", and each older one is one step further along.
    EXPECT_EQ(store.files[path + ".bak"], oldFileHolding("version " + std::to_string(upgrades)));
    for (int age = 1; age < bnote::kMaxUpgradeBackups; ++age) {
        EXPECT_EQ(store.files[path + ".bak." + std::to_string(age)],
                  oldFileHolding("version " + std::to_string(upgrades - age)))
            << "age " << age;
    }
    EXPECT_EQ(store.files.count(path + ".bak." + std::to_string(bnote::kMaxUpgradeBackups)), 0u);
    // Versions 1 and 2 are the two that no longer fit.
    for (const auto& entry : store.files) {
        EXPECT_NE(entry.second, oldFileHolding("version 1"));
        EXPECT_NE(entry.second, oldFileHolding("version 2"));
    }
}

TEST_F(SessionUpgradeTest, EachDocumentKeepsItsOwnBackups) {
    store.files[pathFor("one")] = oldFileHolding("one");
    store.files[pathFor("two")] = oldFileHolding("two");
    for (const char* name : {"one", "two"}) {
        auto launch = nextLaunch();
        ASSERT_TRUE(launch->openDocument(pathFor(name)));
        launch->handle({KeyType::Char, U'y'});
    }
    EXPECT_EQ(store.files[pathFor("one") + ".bak"], oldFileHolding("one"));
    EXPECT_EQ(store.files[pathFor("two") + ".bak"], oldFileHolding("two"));
    EXPECT_EQ(store.files.count(pathFor("one") + ".bak.1"), 0u);
    EXPECT_EQ(store.files.count(pathFor("two") + ".bak.1"), 0u);
}

TEST_F(SessionUpgradeTest, AnEarlierBackupSurvivesWhenMovingItAlongFails) {
    const std::string path = pathFor("old");
    store.files[path] = oldFileHolding("first");
    store.files[path + ".bak"] = oldFileHolding("kept");
    store.failingPaths.insert(path + ".bak.1");  // where the earlier backup has to go
    ASSERT_TRUE(session.openDocument(path));
    type("y");
    EXPECT_EQ(session.message(), "Could not upgrade old: its backup could not be written.");
    EXPECT_TRUE(session.readOnly());
    EXPECT_EQ(store.files[path], oldFileHolding("first"));  // not upgraded
    EXPECT_EQ(store.files[path + ".bak"], oldFileHolding("kept"));
}

TEST_F(SessionUpgradeTest, AGapAmongTheBackupsLosesNothing) {
    const std::string path = pathFor("old");
    store.files[path] = oldFileHolding("new");
    store.files[path + ".bak"] = oldFileHolding("a");
    store.files[path + ".bak.2"] = oldFileHolding("c");  // ".bak.1" was deleted by hand
    ASSERT_TRUE(session.openDocument(path));
    type("y");
    EXPECT_EQ(store.files[path + ".bak"], oldFileHolding("new"));
    EXPECT_EQ(store.files[path + ".bak.1"], oldFileHolding("a"));
    EXPECT_EQ(store.files[path + ".bak.2"], oldFileHolding("c"));
}

TEST_F(SessionUpgradeTest, TheBackupIsNotListedAsADocument) {
    openOld();
    type("y");
    ASSERT_EQ(store.files.count(pathFor("old") + ".bak"), 1u);
    EXPECT_FALSE(bnote::isInternalPath(pathFor("old") + ".bak"));
}

TEST_F(SessionUpgradeTest, AChoiceThatCannotBeRememberedStillUpgradesTheFile) {
    openOld();
    store.failingPaths.insert(kSettingsPath);
    type("a");
    EXPECT_TRUE(isCurrentFormat("old"));
    EXPECT_FALSE(session.readOnly());
    EXPECT_EQ(session.message(), "Upgraded old, but the choice could not be saved. Earlier versions of bnote can no "
                                 "longer open it.");
}

TEST_F(SessionUpgradeTest, ADamagedSettingsFileIsIgnored) {
    store.files[kSettingsPath] = "\x01\x02 garbage \xff\n";
    session.setSettingsFile(kSettingsPath);
    openOld();
    EXPECT_TRUE(asking());
}

TEST_F(SessionUpgradeTest, WithoutASettingsFileTheQuestionIsAskedEveryTime) {
    Session bare{store, [this] { return now; }, kDefaultDir};
    store.files[pathFor("old")] = beforeHighlightsFile();
    ASSERT_TRUE(bare.openDocument(pathFor("old")));
    EXPECT_EQ(bare.mode(), SessionMode::ConfirmUpgrade);
    bare.handle({KeyType::Char, U'a'});
    EXPECT_TRUE(isCurrentFormat("old"));  // still upgraded, there is just nowhere to remember it
}

TEST_F(SessionUpgradeTest, OpeningAnOldFileFromThePickerAsksToo) {
    store.files[pathFor("old")] = beforeHighlightsFile();
    session.offerOpenChoices({{"old", pathFor("old")}});
    press(KeyType::Enter);
    EXPECT_TRUE(asking());
}


// ---- when versions are recorded ----
//
// Autosave keeps the text safe but only records a version when enough has changed or enough time has
// passed (the document's rules). Saving by hand and closing the document always record one.

namespace {

class SessionVersionTest : public SessionTest {
protected:
    std::optional<bnote::StoredDocument> stored(const std::string& name) {
        return bnote::parseDocument(store.files[pathFor(name)]);
    }
    // A named document holding `text` with its first version, recorded by hand at time 1000.
    void saved(const std::string& name, const std::string& text) {
        type(text);
        saveAs(name);
    }
    // Types `text` at time `at`, then lets the ten idle seconds pass so that the autosave runs.
    void editAndAutosave(const std::string& text, std::int64_t at) {
        now = at;
        type(text);
        now = at + 10;
        session.tick();
    }
    std::vector<bnote::VersionTrigger> triggers(const std::string& name) {
        std::vector<bnote::VersionTrigger> result;
        const std::optional<bnote::StoredDocument> doc = stored(name);
        if (doc) {
            for (const bnote::StoredVersion& v : doc->versions) result.push_back(v.trigger);
        }
        return result;
    }
    // A document in the store that is open in no session, with `rules`.
    void store_(const std::string& name, const bnote::StoredDocument& doc) {
        store.files[pathFor(name)] = bnote::serializeDocument(doc);
    }
    // Opens a document holding `text`, whose only version is that text, following `rules`.
    void openWith(const std::string& name, const std::string& text, const bnote::VersionRules& rules) {
        bnote::StoredDocument doc{text, {{1, text, bnote::VersionTrigger::Manual}}};
        doc.rules = rules;
        store_(name, doc);
        ASSERT_TRUE(session.openDocument(pathFor(name)));
    }
};

using bnote::VersionTrigger;

// Seconds of its own and nothing else of its own, so that the time rule can be seen alone.
const bnote::VersionRules kSixHundredSeconds{std::nullopt, std::nullopt, 600};

}  // namespace

TEST_F(SessionVersionTest, TheFirstSaveRecordsAVersionSavedByHand) {
    saved("notes", "a");
    ASSERT_EQ(stored("notes")->versions.size(), 1u);
    EXPECT_EQ(triggers("notes"), (std::vector<VersionTrigger>{VersionTrigger::Manual}));
}

TEST_F(SessionVersionTest, NewDocumentsAreSavedWithTheDefaultRules) {
    saved("notes", "a");
    EXPECT_EQ(stored("notes")->rules, bnote::VersionRules{});
    EXPECT_NE(store.files[pathFor("notes")].find("POLICY auto auto auto\n"), std::string::npos);
}

TEST_F(SessionVersionTest, SavingByHandRecordsAVersionHoweverLittleChanged) {
    saved("notes", "a");
    type("b");
    press(KeyType::Save);
    EXPECT_EQ(triggers("notes"), (std::vector<VersionTrigger>{VersionTrigger::Manual, VersionTrigger::Manual}));
    EXPECT_EQ(session.history().size(), 2u);
}

TEST_F(SessionVersionTest, AnAutosaveOfASmallChangeSavesTheTextButRecordsNoVersion) {
    saved("notes", "a");
    editAndAutosave("b", 2000);
    const auto doc = stored("notes");
    ASSERT_TRUE(doc.has_value());
    EXPECT_EQ(doc->current, "ab");
    EXPECT_EQ(doc->versions.size(), 1u);
    EXPECT_EQ(session.history().size(), 1u);
    EXPECT_FALSE(session.hasUnsavedChanges());
}

TEST_F(SessionVersionTest, AnAutosaveRecordsAVersionOnceEnoughCharactersHaveChanged) {
    bnote::StoredDocument own{"a", {{1, "a", VersionTrigger::Manual}}};
    own.rules = bnote::VersionRules{200, std::nullopt, 600};  // a rule of its own, so the size of the text does not matter
    store_("notes", own);
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    editAndAutosave(std::string(199, 'x'), 2000);
    EXPECT_EQ(stored("notes")->versions.size(), 1u);  // 199 characters: not yet
    editAndAutosave("x", 2100);                       // 200
    const auto doc = stored("notes");
    ASSERT_EQ(doc->versions.size(), 2u);
    EXPECT_EQ(doc->versions[1].trigger, VersionTrigger::Characters);
    EXPECT_EQ(doc->versions[1].text, "a" + std::string(200, 'x'));
    EXPECT_EQ(doc->versions[1].unixSeconds, 2110);
    EXPECT_EQ(session.history().size(), 2u);
}

TEST_F(SessionVersionTest, WithNoCharacterRuleASmallDocumentNeedsTwentyCharactersChanged) {
    saved("notes", "a");
    editAndAutosave(std::string(19, 'x'), 2000);
    EXPECT_EQ(stored("notes")->versions.size(), 1u);
    editAndAutosave("x", 2100);  // 20
    EXPECT_EQ(triggers("notes"), (std::vector<VersionTrigger>{VersionTrigger::Manual, VersionTrigger::Characters}));
}

TEST_F(SessionVersionTest, WithNoCharacterRuleABiggerDocumentNeedsATenthOfItChanged) {
    const std::string text(1000, 'a');
    store_("notes", {text, {{1, text, VersionTrigger::Manual}}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    editAndAutosave(std::string(110, 'x'), 2000);  // 110 of 1110: a tenth of that is 111
    EXPECT_EQ(stored("notes")->versions.size(), 1u);
    editAndAutosave("x", 2100);  // 111 of 1111
    const auto doc = stored("notes");
    ASSERT_EQ(doc->versions.size(), 2u);
    EXPECT_EQ(doc->versions[1].trigger, VersionTrigger::Characters);
    EXPECT_EQ(doc->rules, bnote::VersionRules{});  // still no rule of its own
}

TEST_F(SessionVersionTest, WithNoSecondsRuleASmallDocumentWaitsAMinute) {
    saved("notes", "a");
    editAndAutosave("b", 2000);  // the first edit after the version at 1000
    EXPECT_EQ(stored("notes")->versions.size(), 1u);
    editAndAutosave("c", 2050);  // 2060: 60 seconds after it
    const auto doc = stored("notes");
    ASSERT_EQ(doc->versions.size(), 2u);
    EXPECT_EQ(doc->versions[1].trigger, VersionTrigger::Time);
    EXPECT_FALSE(doc->rules.seconds.has_value());  // still none of its own
}

TEST_F(SessionVersionTest, WithNoSecondsRuleABiggerDocumentWaitsOneSecondForEveryFiveCharacters) {
    const std::string text(3000, 'a');
    store_("notes", {text, {{1, text, VersionTrigger::Manual}}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    editAndAutosave("x", 2000);
    editAndAutosave("y", 2500);  // 510 seconds: not yet
    EXPECT_EQ(stored("notes")->versions.size(), 1u);
    editAndAutosave("z", 2590);  // 2600: 600 seconds, for 3003 characters
    EXPECT_EQ(triggers("notes"), (std::vector<VersionTrigger>{VersionTrigger::Manual, VersionTrigger::Time}));
}

TEST_F(SessionVersionTest, AnAutosaveRecordsAVersionOnceEnoughTimeHasPassedSinceTheFirstEdit) {
    openWith("notes", "a", kSixHundredSeconds);
    editAndAutosave("b", 2000);  // the first edit after the version at 1000
    editAndAutosave("c", 2500);  // autosaves do not restart the clock
    EXPECT_EQ(stored("notes")->versions.size(), 1u);
    editAndAutosave("d", 2590);  // 2600: 600 seconds after the first edit
    const auto doc = stored("notes");
    ASSERT_EQ(doc->versions.size(), 2u);
    EXPECT_EQ(doc->versions[1].trigger, VersionTrigger::Time);
    EXPECT_EQ(doc->versions[1].text, "abcd");
}

TEST_F(SessionVersionTest, AfterAVersionIsRecordedTheTimeStartsOverFromTheNextEdit) {
    openWith("notes", "a", kSixHundredSeconds);
    editAndAutosave("b", 2000);
    editAndAutosave("c", 2590);  // a version at 2600
    ASSERT_EQ(stored("notes")->versions.size(), 2u);
    editAndAutosave("d", 2700);
    EXPECT_EQ(stored("notes")->versions.size(), 2u);
    editAndAutosave("e", 3290);  // 3300: 600 seconds after 2700
    EXPECT_EQ(stored("notes")->versions.size(), 3u);
}

TEST_F(SessionVersionTest, SavingByHandAlsoStartsTheTimeOver) {
    openWith("notes", "a", kSixHundredSeconds);
    editAndAutosave("b", 2000);
    now = 2400;
    press(KeyType::Save);  // a version by hand
    editAndAutosave("c", 2500);
    editAndAutosave("d", 2990);  // 3000: only 500 seconds after the first edit that followed the save by hand
    EXPECT_EQ(stored("notes")->versions.size(), 2u);
    editAndAutosave("e", 3090);  // 3100: 600
    EXPECT_EQ(stored("notes")->versions.size(), 3u);
    EXPECT_EQ(triggers("notes").back(), VersionTrigger::Time);
}

TEST_F(SessionVersionTest, ClosingRecordsAVersionOfTextThatWasOnlyAutosaved) {
    saved("notes", "a");
    editAndAutosave("b", 2000);
    now = 2100;
    session.saveOnClose();
    const auto doc = stored("notes");
    ASSERT_EQ(doc->versions.size(), 2u);
    EXPECT_EQ(doc->versions[1].trigger, VersionTrigger::Close);
    EXPECT_EQ(doc->versions[1].text, "ab");
    EXPECT_EQ(doc->versions[1].unixSeconds, 2100);
}

TEST_F(SessionVersionTest, ClosingWithEditsNotYetAutosavedRecordsThemToo) {
    saved("notes", "a");
    type("b");
    session.saveOnClose();
    const auto doc = stored("notes");
    EXPECT_EQ(doc->current, "ab");
    EXPECT_EQ(triggers("notes"), (std::vector<VersionTrigger>{VersionTrigger::Manual, VersionTrigger::Close}));
}

TEST_F(SessionVersionTest, ClosingADocumentWhoseNewestVersionIsItsTextWritesNothing) {
    saved("notes", "a");
    const int writes = store.writes;
    session.saveOnClose();
    EXPECT_EQ(store.writes, writes);
}

TEST_F(SessionVersionTest, QuittingARecentlyAutosavedDocumentRecordsAVersion) {
    saved("notes", "a");
    editAndAutosave("b", 2000);
    press(KeyType::Quit);
    EXPECT_TRUE(session.quitRequested());
    EXPECT_EQ(triggers("notes"), (std::vector<VersionTrigger>{VersionTrigger::Manual, VersionTrigger::Close}));
}

TEST_F(SessionVersionTest, QuittingWithUnsavedEditsRecordsThemAsTheCloseVersion) {
    saved("notes", "a");
    type("b");
    press(KeyType::Quit);  // warns
    press(KeyType::Quit);
    EXPECT_TRUE(session.quitRequested());
    EXPECT_EQ(triggers("notes"), (std::vector<VersionTrigger>{VersionTrigger::Manual, VersionTrigger::Close}));
    EXPECT_EQ(stored("notes")->current, "ab");
}

TEST_F(SessionVersionTest, QuittingWithNothingNewWritesNothing) {
    saved("notes", "a");
    const int writes = store.writes;
    press(KeyType::Quit);
    EXPECT_TRUE(session.quitRequested());
    EXPECT_EQ(store.writes, writes);
}

TEST_F(SessionVersionTest, ExitingWithCtrlCRecordsAVersionOfAutosavedText) {
    saved("notes", "a");
    editAndAutosave("b", 2000);
    press(KeyType::Copy);  // nothing selected: exit
    EXPECT_TRUE(session.quitRequested());
    EXPECT_EQ(triggers("notes"), (std::vector<VersionTrigger>{VersionTrigger::Manual, VersionTrigger::Close}));
}

TEST_F(SessionVersionTest, SaveAndExitRecordsTheCloseVersion) {
    saved("notes", "a");
    type("b");
    press(KeyType::Copy);
    ASSERT_EQ(session.mode(), SessionMode::ConfirmExit);
    press(KeyType::Char, U's');
    EXPECT_TRUE(session.quitRequested());
    EXPECT_EQ(triggers("notes"), (std::vector<VersionTrigger>{VersionTrigger::Manual, VersionTrigger::Close}));
}

TEST_F(SessionVersionTest, DiscardAndExitWritesNothing) {
    saved("notes", "a");
    editAndAutosave("b", 2000);
    type("c");  // not autosaved
    const int writes = store.writes;
    press(KeyType::Copy);
    press(KeyType::Char, U'd');
    EXPECT_TRUE(session.quitRequested());
    EXPECT_EQ(store.writes, writes);
    EXPECT_EQ(stored("notes")->current, "ab");
}

TEST_F(SessionVersionTest, AVersionThatCannotBeWrittenAtCloseDoesNotKeepTheDocumentOpen) {
    saved("notes", "a");
    editAndAutosave("b", 2000);  // the text is safe in the file already
    store.failWrites = true;
    press(KeyType::Quit);
    EXPECT_TRUE(session.quitRequested());
}

TEST_F(SessionVersionTest, RevertingKeepsAutosavedTextAndRecordsBothVersionsAsReverts) {
    saved("notes", "a");
    editAndAutosave("b", 2000);  // "ab" is in the file but is no version
    press(KeyType::History);
    press(KeyType::Char, U'r');
    EXPECT_EQ(editorText(), "a");
    const auto doc = stored("notes");
    ASSERT_EQ(doc->versions.size(), 3u);
    EXPECT_EQ(doc->versions[1].text, "ab");
    EXPECT_EQ(triggers("notes"),
              (std::vector<VersionTrigger>{VersionTrigger::Manual, VersionTrigger::Revert, VersionTrigger::Revert}));
}

TEST_F(SessionVersionTest, AnAutosaveThatChangesOnlyHighlightsRecordsNoVersion) {
    saved("notes", "hello");
    press(KeyType::Home);
    press(KeyType::ShiftRight);
    press(KeyType::ShiftRight);
    press(KeyType::Highlight);
    now = 2000;
    session.tick();
    now = 2010;
    session.tick();
    EXPECT_EQ(stored("notes")->highlights.size(), 1u);
    EXPECT_EQ(stored("notes")->versions.size(), 1u);
}

TEST_F(SessionVersionTest, ADocumentOpenedWithTextNewerThanItsVersionsCountsTimeFromWhenItWasOpened) {
    bnote::StoredDocument ahead{"abc", {{1, "ab", VersionTrigger::Manual}}};
    ahead.rules = kSixHundredSeconds;
    store_("notes", ahead);
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    EXPECT_FALSE(session.hasUnsavedChanges());
    editAndAutosave("d", 1595);  // 1605: 605 seconds after it was opened
    const auto doc = stored("notes");
    ASSERT_EQ(doc->versions.size(), 2u);
    EXPECT_EQ(doc->versions[1].trigger, VersionTrigger::Time);
}

TEST_F(SessionVersionTest, ADocumentFollowsItsOwnRules) {
    bnote::StoredDocument doc{"abc", {{1, "abc", VersionTrigger::Manual}}};
    doc.rules = bnote::VersionRules{5, std::nullopt, 0};
    store_("notes", doc);
    ASSERT_TRUE(session.openDocument(pathFor("notes")));

    editAndAutosave("1234", 2000);  // 4 characters: below its 5
    EXPECT_EQ(stored("notes")->versions.size(), 1u);
    editAndAutosave("5", 2100);     // 5
    EXPECT_EQ(triggers("notes"), (std::vector<VersionTrigger>{VersionTrigger::Manual, VersionTrigger::Characters}));

    editAndAutosave("z", 900000);   // its time rule is off, however long it has been
    EXPECT_EQ(stored("notes")->versions.size(), 2u);
    EXPECT_EQ(stored("notes")->rules, (bnote::VersionRules{5, std::nullopt, 0}));
}

TEST_F(SessionVersionTest, ADocumentWithNoVersionsGetsItsFirstWhenSavedByHand) {
    store_("notes", {"abc", {}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    press(KeyType::Save);
    EXPECT_EQ(triggers("notes"), (std::vector<VersionTrigger>{VersionTrigger::Manual}));
}

TEST_F(SessionVersionTest, ADocumentOpenInAnotherSessionRecordsNothingWhenClosed) {
    saved("notes", "a");
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument(pathFor("notes")));
    ASSERT_TRUE(other.readOnly());
    const int writes = store.writes;
    other.saveOnClose();
    other.handle(KeyEvent{KeyType::Quit});
    EXPECT_EQ(store.writes, writes);
}

TEST_F(SessionVersionTest, AnUpgradeQuestionLeavesTheFileAloneEvenAtClose) {
    const std::string old = "BNOTE 1\nCURRENT 3\nabcVERSIONS 1\nVERSION 0 1 2\nab";
    store.files[pathFor("old")] = old;
    ASSERT_TRUE(session.openDocument(pathFor("old")));
    ASSERT_EQ(session.mode(), SessionMode::ConfirmUpgrade);
    session.saveOnClose();
    EXPECT_EQ(store.files[pathFor("old")], old);
    EXPECT_EQ(store.writes, 0);
}

// ---- opening a damaged document ----

namespace {

class SessionSalvageTest : public SessionVersionTest {
protected:
    // A document whose last version is cut off partway, so that only its first two versions can be read.
    static std::string cutOff() {
        const bnote::StoredDocument doc{"current text",
                                        {{1, "one", VersionTrigger::Manual},
                                         {2, "one two", VersionTrigger::Time},
                                         {3, "one two three", VersionTrigger::Close}}};
        std::string bytes = bnote::serializeDocument(doc);
        bytes.resize(bytes.size() - 4);
        return bytes;
    }
    std::string backupOf(const std::string& name, int age = 0) {
        const std::string path = pathFor(name) + ".bak";
        return store.files[age == 0 ? path : path + "." + std::to_string(age)];
    }
};

}  // namespace

TEST_F(SessionSalvageTest, TheTextAndTheVersionsBeforeTheDamageAreOpened) {
    store.files[pathFor("notes")] = cutOff();
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    EXPECT_EQ(editorText(), "current text");
    EXPECT_EQ(session.history().size(), 2u);
    EXPECT_EQ(session.history().at(1).text, "one two");
    EXPECT_FALSE(session.readOnly());
    EXPECT_FALSE(session.hasUnsavedChanges());
    EXPECT_EQ(session.mode(), SessionMode::Editing);
}

TEST_F(SessionSalvageTest, TheDamagedFileIsKeptAsABackupAndTheDocumentRewrittenWhole) {
    store.files[pathFor("notes")] = cutOff();
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    EXPECT_EQ(backupOf("notes"), cutOff());
    const auto doc = stored("notes");  // it reads in full now
    ASSERT_TRUE(doc.has_value());
    EXPECT_FALSE(doc->damaged);
    EXPECT_EQ(doc->current, "current text");
    EXPECT_EQ(doc->versions.size(), 2u);
}

TEST_F(SessionSalvageTest, TheMessageSaysWhatWasWrongAndWhereTheOriginalIs) {
    store.files[pathFor("notes")] = cutOff();
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    EXPECT_NE(session.message().find("damaged"), std::string::npos);
    EXPECT_NE(session.message().find("notes.bnote.bak"), std::string::npos);
    EXPECT_EQ(session.message().find("Could not"), std::string::npos);
}

TEST_F(SessionSalvageTest, OpeningItAgainFindsAnIntactFileAndMakesNoMoreBackups) {
    store.files[pathFor("notes")] = cutOff();
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    ASSERT_TRUE(session.openDocument(pathFor("notes")));  // the file is whole now
    EXPECT_EQ(session.message().find("damaged"), std::string::npos);
    EXPECT_EQ(store.files.count(pathFor("notes") + ".bak.1"), 0u);
    EXPECT_EQ(backupOf("notes"), cutOff());
}

TEST_F(SessionSalvageTest, TheRepairedDocumentIsEditedAndSavedAsUsual) {
    store.files[pathFor("notes")] = cutOff();
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    type("!");
    press(KeyType::Save);
    const auto doc = stored("notes");
    EXPECT_EQ(doc->current, "current text!");  // the cursor starts at the end
    EXPECT_EQ(doc->versions.size(), 3u);
}

TEST_F(SessionSalvageTest, WithoutABackupTheDocumentIsOpenedReadOnlyAndTheFileIsNotTouched) {
    store.files[pathFor("notes")] = cutOff();
    store.failingPaths.insert(pathFor("notes") + ".bak");
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    EXPECT_TRUE(session.readOnly());
    EXPECT_EQ(editorText(), "current text");
    EXPECT_EQ(store.files[pathFor("notes")], cutOff());
    EXPECT_NE(session.message().find("backup"), std::string::npos);
    type("x");
    EXPECT_EQ(editorText(), "current text");  // nothing can be changed
    EXPECT_NE(session.message().find("damaged"), std::string::npos);
}

TEST_F(SessionSalvageTest, IfTheRewriteFailsTheOriginalStaysAndTheDocumentIsReadOnly) {
    store.files[pathFor("notes")] = cutOff();
    store.failingPaths.insert(pathFor("notes"));
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    EXPECT_TRUE(session.readOnly());
    EXPECT_EQ(store.files[pathFor("notes")], cutOff());
}

TEST_F(SessionSalvageTest, ADocumentOpenInAnotherSessionIsShownButNotRepaired) {
    store.files[pathFor("notes")] = cutOff();
    Session first{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(first.openDocument(pathFor("notes")));
    store.files[pathFor("notes")] = cutOff();  // as if it had not been repaired
    store.files.erase(pathFor("notes") + ".bak");
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    EXPECT_TRUE(session.readOnly());
    EXPECT_EQ(editorText(), "current text");
    EXPECT_EQ(store.files[pathFor("notes")], cutOff());
    EXPECT_EQ(store.files.count(pathFor("notes") + ".bak"), 0u);
}

TEST_F(SessionSalvageTest, DamagedHighlightsAreLeftOutAndTheRestIsKept) {
    bnote::StoredDocument doc{"hello", {{1, "hello", VersionTrigger::Manual}}, {{0, 0, 0, 2, 1}}};
    std::string bytes = bnote::serializeDocument(doc);
    bytes.replace(bytes.find("HIGHLIGHTS 1"), 12, "HIGHLIGHTS 4");
    store.files[pathFor("notes")] = bytes;
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    EXPECT_EQ(editorText(), "hello");
    EXPECT_EQ(session.history().size(), 1u);
    EXPECT_TRUE(session.editor().highlights().empty());
    EXPECT_EQ(backupOf("notes"), bytes);
}

TEST_F(SessionSalvageTest, ADamagedFileInAnOlderFormatAsksBeforeUpgradingAndBacksUpWhenAgreed) {
    const std::string old = "BNOTE 1\nCURRENT 3\nabcVERSIONS 2\nVERSION 0 1 2\nabVERSION 1 2 9\nab";
    store.files[pathFor("old")] = old;
    ASSERT_TRUE(session.openDocument(pathFor("old")));
    EXPECT_EQ(session.mode(), SessionMode::ConfirmUpgrade);
    EXPECT_EQ(store.files[pathFor("old")], old);
    EXPECT_EQ(store.writes, 0);
    EXPECT_EQ(session.history().size(), 1u);

    type("y");
    EXPECT_EQ(session.mode(), SessionMode::Editing);
    EXPECT_EQ(store.files[pathFor("old") + ".bak"], old);
    const auto doc = stored("old");
    ASSERT_TRUE(doc.has_value());
    EXPECT_EQ(doc->format, 2);
    EXPECT_EQ(doc->current, "abc");
    EXPECT_EQ(doc->versions.size(), 1u);
}

TEST_F(SessionSalvageTest, DecliningTheUpgradeOfADamagedFileLeavesItAlone) {
    const std::string old = "BNOTE 1\nCURRENT 3\nabcVERSIONS 2\nVERSION 0 1 2\nabVERSION 1 2 9\nab";
    store.files[pathFor("old")] = old;
    ASSERT_TRUE(session.openDocument(pathFor("old")));
    type("n");
    EXPECT_TRUE(session.readOnly());
    EXPECT_EQ(store.files[pathFor("old")], old);
    EXPECT_EQ(store.files.count(pathFor("old") + ".bak"), 0u);
    EXPECT_EQ(editorText(), "abc");
}

TEST_F(SessionSalvageTest, AFileWhoseTextCannotBeReadIsStillRefusedAsDamaged) {
    store.files[pathFor("bad")] = "BNOTE 2\nCURRENT 99\nabc";
    EXPECT_FALSE(session.openDocument(pathFor("bad")));
    EXPECT_NE(session.message().find("damaged"), std::string::npos);
    EXPECT_EQ(store.writes, 0);
}

TEST_F(SessionSalvageTest, ADocumentWithNoDamageIsOpenedWithoutAnyBackup) {
    store_("notes", {"a", {{1, "a", VersionTrigger::Manual}}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    EXPECT_EQ(store.files.count(pathFor("notes") + ".bak"), 0u);
    EXPECT_EQ(session.message().find("damaged"), std::string::npos);
    EXPECT_EQ(store.writes, 0);
}
