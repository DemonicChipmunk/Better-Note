#include "bnote/app/session.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>

#include "bnote/render/renderer.h"
#include "bnote/storage/document_file.h"
#include "bnote/storage/document_store.h"
#include "bnote/text/utf8.h"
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
        if (failWrites) return false;
        files[path] = bytes;
        return true;
    }

    std::map<std::string, std::string> files;
    std::set<std::string> locks;
    bool failWrites = false;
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
    EXPECT_EQ(session.history().size(), 2u);
    EXPECT_EQ(session.history().at(1).text, "ab");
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
    EXPECT_EQ(session.history().size(), 2u);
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

using bnote_test::Ranges;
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
    const Ranges& highlights() const { return session.editor().highlights().ranges(); }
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
    EXPECT_EQ(highlights(), (Ranges{range(0, 0, 0, 5)}));
    EXPECT_EQ(session.mode(), SessionMode::Editing);
}

TEST_F(SessionHighlightTest, HighlightKeyOnAHighlightedSelectionRemovesIt) {
    type("hello world");
    highlight(0, 5);
    highlight(0, 5);
    EXPECT_TRUE(highlights().empty());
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
    EXPECT_EQ(highlights(), (Ranges{range(0, 1, 0, 3)}));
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
    highlight(0, 2);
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
              (std::vector<bnote::StoredHighlight>{{0, 0, 0, 2}}));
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
              (std::vector<bnote::StoredHighlight>{{0, 6, 0, 11}}));
}

TEST_F(SessionHighlightTest, SavingAfterRemovingEveryHighlightWritesNone) {
    type("hello");
    highlight(0, 2);
    saveAs("notes");
    highlight(0, 2);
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
    EXPECT_EQ(other.editor().highlights().ranges(), (Ranges{range(0, 6, 0, 11)}));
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
    EXPECT_EQ(other.editor().highlights().ranges(), (Ranges{range(1, 6, 1, 11)}));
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
    EXPECT_EQ(other.editor().highlights().ranges(), (Ranges{range(0, 0, 2, 1)}));
}

TEST_F(SessionHighlightTest, OpeningADocumentCutsStoredHighlightsToFitItsText) {
    store.files[pathFor("notes")] = bnote::serializeDocument({"hi", {}, {{0, 0, 5, 9}, {7, 0, 8, 1}}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    EXPECT_EQ(highlights(), (Ranges{range(0, 0, 0, 2)}));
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
    EXPECT_EQ(highlights(), (Ranges{range(0, 3, 0, 5)}));
    EXPECT_FALSE(session.hasUnsavedChanges());
    EXPECT_EQ(storedHighlights("notes"),
              (std::vector<bnote::StoredHighlight>{{0, 3, 0, 5}}));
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
              (std::vector<bnote::StoredHighlight>{{0, 1, 0, 4}}));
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
              (std::vector<bnote::StoredHighlight>{{0, 1, 0, 4}}));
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
    store.files[pathFor("notes")] = bnote::serializeDocument({"hello", {}, {{0, 1, 0, 3}}});
    ASSERT_TRUE(session.openDocument(pathFor("notes")));
    Session other{store, [this] { return now; }, kDefaultDir};
    ASSERT_TRUE(other.openDocument(pathFor("notes")));
    EXPECT_TRUE(other.readOnly());
    EXPECT_EQ(other.editor().highlights().ranges(), (Ranges{range(0, 1, 0, 3)}));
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
    EXPECT_EQ(highlights(), (Ranges{range(0, 0, 0, 3)}));
    EXPECT_EQ(storedHighlights("notes"),
              (std::vector<bnote::StoredHighlight>{{0, 0, 0, 3}}));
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
    EXPECT_EQ(highlights(), (Ranges{range(1, 1, 1, 6)}));
}
