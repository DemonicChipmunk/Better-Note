#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "bnote/editor/editor.h"
#include "bnote/history/line_diff.h"
#include "bnote/history/version_history.h"
#include "bnote/input/key_event.h"
#include "bnote/storage/autosave_policy.h"
#include "bnote/storage/document_store.h"
#include "bnote/storage/open_targets.h"
#include "bnote/storage/settings.h"
#include "bnote/storage/version_policy.h"

namespace bnote {

// ConfirmUpgrade: a document saved by an older bnote is open and waiting to be upgraded or not.
enum class SessionMode { Editing, NamePrompt, History, ConfirmExit, Recovery, Open, Find, ConfirmUpgrade };

// The two columns of the history screen. Up/Down act on the focused one.
enum class HistoryPane { Versions, Text };
enum class SaveTarget { Internal, External };

// How many copies of a document are kept from before its upgrades: the newest in "<name>.bnote.bak",
// older ones in "<name>.bnote.bak.1", ".bak.2" and so on. Once they are all taken, the oldest goes.
inline constexpr int kMaxUpgradeBackups = 5;

// Text left behind by a session that closed without saving it, found at launch.
struct RecoveryItem {
    std::string path;
    std::string text;
};

// One entry of the shortcut bar, e.g. {"Ctrl+S", "Save"}.
struct Shortcut {
    std::string keys;
    std::string action;

    bool operator==(const Shortcut& other) const {
        return keys == other.keys && action == other.action;
    }
};

// One open document: routes keys to the editor, the name prompt, or the
// version history, and decides when and where the document is saved.
// Knows nothing about the terminal or the operating system.
class Session {
public:
    // `clock` returns the current time in Unix seconds. `defaultDirectory` is the
    // folder the external-save prompt starts in.
    Session(DocumentStore& store, std::function<std::int64_t()> clock,
            std::string defaultDirectory);
    ~Session();

    // True when the document can be read and copied but not edited or saved: it is open in another
    // session (close that session and open the file again to edit), it was saved by a newer bnote
    // than this one (which would lose what it does not know if it saved the file again), or it is in an
    // older file format and the user did not agree to upgrade it.
    bool readOnly() const { return readOnly_; }

    // Tells the session whether the terminal reports which of F3 and F4 is held (see
    // Terminal::reportsHeldKeys). If so, r/g/b/a are read together with a held F3 or F4. If not, F3 and F4
    // start a chord instead: the keys that follow them are read the same way until another key is pressed.
    void setHoldReporting(bool reported) { holdReporting_ = reported; }

    void handle(const KeyEvent& event);
    void tick();  // runs autosave if due; called by the main loop

    // Where Ctrl+C copies the selection. Returns false if the clipboard could not be written.
    // Without one set, copying reports a failure.
    void setClipboardWriter(std::function<bool(const std::string&)> writer);

    // Tells the session the size of the whole screen. The editor gets every row
    // but the last, which is the status row (at least one row).
    void setScreenSize(std::size_t rows, std::size_t cols);

    bool quitRequested() const { return quit_; }
    const Editor& editor() const { return editor_; }
    Editor& editor() { return editor_; }
    SessionMode mode() const { return mode_; }
    const std::string& prompt() const { return prompt_; }  // name being typed
    SaveTarget promptTarget() const { return promptTarget_; }
    const std::string& message() const { return message_; }  // status row text; empty when none
    const VersionHistory& history() const { return history_; }
    // Index into history() (oldest = 0) of the selected version.
    std::size_t historySelection() const { return selection_; }
    // True when the history shows the whole selected version rather than only its changes.
    bool historyShowsWholeText() const { return historyWholeText_; }
    HistoryPane historyPane() const { return historyPane_; }
    // First line of the text column that is shown.
    std::size_t historyScroll() const { return historyScroll_; }
    // The lines of the text column: the whole selected version, or only its changed lines.
    std::vector<DiffLine> historyLines() const;

    // Called when the console is closing: writes unsaved changes to a named document.
    // Unnamed documents are left alone (they have no file to write to yet).
    void saveOnClose();
    // Recent files are kept in this file (one path per line), read now and rewritten on
    // every save and open.
    void setRecentsFile(std::string path);
    // The user's settings are kept in this file, read now and rewritten when "always upgrade" is chosen.
    // Without one, nothing is remembered between runs.
    void setSettingsFile(std::string path);
    const std::vector<std::string>& recents() const { return recents_; }
    // What the status row says in ConfirmUpgrade mode: why the question is being asked.
    static std::string upgradePrompt();

    // Opens a file: a .bnote file as an internal document, anything else as plain text.
    // Returns false, with a message, if it could not be read.
    bool openDocument(const std::string& path);
    // Shows the files to pick from. Enter opens the highlighted one; Esc keeps a blank document.
    void offerOpenChoices(std::vector<OpenChoice> choices);
    void offerRecentFiles();  // the recent files to pick from, or a message if there are none
    // Sets the status row text.
    void notify(const std::string& text) { message_ = text; }
    const std::vector<OpenChoice>& openChoices() const { return choices_; }
    const std::string& findText() const { return findText_; }  // the text being searched for
    std::size_t openSelection() const { return choice_; }

    // Unsaved text from earlier sessions. Each one is offered in turn: restore it,
    // leave it for the next launch, or delete it.
    void offerRecovery(std::vector<RecoveryItem> items);

    // Where unnamed text goes when the console closes. Without one, it is not saved.
    void setRecoveryPath(std::string path);

    // The keys that work right now, in the order they should be shown.
    std::vector<Shortcut> shortcuts() const;
    // The file name the document is saved to, or "Untitled" before its first save.
    std::string documentName() const;
    bool hasUnsavedChanges() const;

private:
    // F4 and F3 take extra keys, either together with them (the key is held down while the others
    // are pressed) or, when the terminal cannot tell what is held, as a chord: the keys that follow
    // are read the same way until one that is not part of it ends it and is handled as usual.
    //   Color: with F4, r / g / b mix the color of the highlight, and Backspace removes it.
    //   Jump:  with F3 or Shift+F3, r / g / b mix the color of the highlights to jump between,
    //          a goes back to all colors, and F3 / Shift+F3 keep jumping.
    enum class Chord { None, Color, Jump };
    void handleEditing(const KeyEvent& event);
    void handlePrompt(const KeyEvent& event);
    void handleHistory(const KeyEvent& event);
    void handleExitConfirm(const KeyEvent& event);
    void handleRecovery(const KeyEvent& event);
    void handleOpen(const KeyEvent& event);
    void handleFind(const KeyEvent& event);
    void handleUpgradeConfirm(const KeyEvent& event);
    void runFind(bool skipCurrent);
    void rememberRecent(const std::string& path);
    // Takes the edit lock on `path` for this session. False if another session has it.
    bool claim(const std::string& path);
    void acquireLock(const std::string& path);  // for a document just opened
    void releaseLock();
    // Why the document is read-only, and what the refusal to edit it says.
    enum class ReadOnlyReason { OtherSession, NotUpgraded, NotRepaired };
    void makeReadOnly(ReadOnlyReason reason);
    std::string readOnlyNotice() const;
    // A document in an older file format was just opened and may be written: upgrades it at once if the
    // user chose to always do so, and otherwise asks.
    void offerUpgrade();
    // Rewrites the open document in the current format, keeping its text, versions and highlights.
    // On failure the file is left as it was and the document is opened read-only.
    bool upgradeCurrent();
    // The same for a document that was damaged when it was opened: what could be read of it is written
    // back whole, in the current format.
    bool repairCurrent();
    // Keeps the file as it is now as the newest backup, then writes the open document over it. On failure
    // the file is left as it was and the document is opened read-only, for `reason`; `action` ("upgrade"
    // or "repair") is what the message says could not be done.
    bool rewriteKeepingBackup(ReadOnlyReason reason, const std::string& action);
    // What the status row adds about a document that was damaged when it was opened and has been
    // rewritten: that, and where the original is.
    std::string repairedNote() const;
    void finishUpgrade(bool always);  // the user agreed; `always` also remembers the choice
    void declineUpgrade();
    void showRecovery();  // sets the message for the first item, or leaves recovery
    void restoreRecovery();
    void deleteRecovery();
    void skipRecovery();  // leave the first item for the next launch

    void confirmPrompt();
    void openPrompt(SaveTarget target);
    void quit();
    void requestExit();   // Ctrl+C with nothing selected
    void copySelection();
    void saveAndExit();
    bool dirty() const;
    // True when highlights can be saved with this document (not when it is a plain text file).
    bool keepsHighlights() const;
    // True when F4 can highlight: the document keeps highlights and this session may edit it.
    bool canHighlight() const { return !readOnly_ && keepsHighlights(); }
    // F4: highlights the selection, and starts the color chord if the terminal cannot report held keys.
    void startColor();
    // The next key of the active chord. Returns false, doing nothing, if `event` is not part of it.
    bool continueChord(Chord chord, const KeyEvent& event);
    // A key pressed while F3 or F4 is held. Returns false, doing nothing, if it means nothing there.
    bool applyHeldKey(const KeyEvent& event);
    // What r / g / b / Backspace do to the selected highlights, however F4 is being used. Returns
    // false, doing nothing, for any other key.
    bool applyColorKey(const KeyEvent& event);
    std::string colorMessage() const;
    // F3 and Shift+F3: jump to the next or previous highlight (and start the jump chord, if there is one).
    void startJump(bool forward);
    // What r / g / b / a / F3 do while choosing which highlights to jump between. False for any other key.
    bool applyJumpKey(const KeyEvent& event);
    // Jumps from `origin` with the current filter, and says what happened.
    void jump(bool forward, const BufferPosition& origin);
    std::string jumpMessage(const std::optional<JumpTarget>& target, bool forward) const;

    // Why a document is being saved. Autosave records a version only when the document's rules say so;
    // saving by hand and closing record one whenever the text has changed since the newest version.
    enum class SaveReason { Autosave, Manual, Close };
    // Saves to the chosen target. Returns false (and sets the message) on failure.
    bool save(SaveReason reason = SaveReason::Manual);
    bool saveInternal(const std::string& path, SaveReason reason);
    // Called when an internal document is closed without anything left to save: records a version of text
    // that autosave wrote but did not record one for. Failing to is no reason to stay open: the text is
    // already in the file.
    void recordVersionOnClose();
    // Called on every edit to the open document.
    void noteEdit();
    bool saveExternal(const std::string& path);
    void revertSelected();
    // Writes the internal document `path`. False if the store could not.
    bool writeDocument(const std::string& path, const std::string& text, const VersionHistory& history,
                       const std::vector<Highlight>& highlights);

    DocumentStore& store_;
    std::function<std::int64_t()> clock_;
    std::string defaultDirectory_;

    Editor editor_;
    VersionHistory history_;
    AutosavePolicy autosave_;
    VersionPolicy versionPolicy_;  // holds the open document's rules for recording versions
    bool damagedOnOpen_ = false;   // the open document was damaged when it was read

    SessionMode mode_ = SessionMode::Editing;
    bool historyWholeText_ = false;  // history view: whole version (true) or changes only
    HistoryPane historyPane_ = HistoryPane::Versions;
    std::size_t historyScroll_ = 0;
    // The furthest the text column can scroll, so its last line is at the bottom.
    std::size_t historyMaxScroll() const;
    SaveTarget promptTarget_ = SaveTarget::Internal;
    std::string prompt_;
    std::string message_;
    std::size_t selection_ = 0;

    Chord chord_ = Chord::None;
    // The color mixed so far by the keys pressed with F4 or F3 (the color being given, or the color being
    // looked for); none until the first key.
    std::optional<HighlightColor> mixColor_;

    // Which highlights F3 and Shift+F3 visit. It lasts until it is changed, but is not saved.
    ColorFilter jumpFilter_;
    // Where the last jump key was pressed and which way it went, so that choosing another
    // filter looks again from there rather than from where that jump landed.
    BufferPosition jumpOrigin_{0, 0};
    bool jumpForward_ = true;

    std::string internalPath_;  // empty until a name is chosen
    std::string externalPath_;  // empty until a file is chosen
    std::string pendingOverwrite_;  // existing external path awaiting a second confirm
    std::string savedText_;     // text as of the last successful save
    std::vector<Highlight> savedHighlights_;  // highlights as of the last successful save
    std::string recoveryPath_;  // empty when no recovery file is set
    std::vector<RecoveryItem> recovery_;  // pending items, the one offered first
    std::vector<OpenChoice> choices_;     // files offered by the open picker
    std::size_t choice_ = 0;              // highlighted entry of the open picker
    std::string findText_;                // the last text searched for
    std::string recentsPath_;             // empty when recent files are not kept
    std::string lockedPath_;              // the file whose edit lock this session holds
    bool readOnly_ = false;
    ReadOnlyReason readOnlyReason_ = ReadOnlyReason::OtherSession;  // meaningful while readOnly_
    std::vector<std::string> recents_;    // newest first
    std::string settingsPath_;            // empty when settings are not kept
    Settings settings_;
    bool quitWarned_ = false;
    bool quitAfterSave_ = false;  // the name prompt was opened by "save and exit"
    bool quit_ = false;
    bool holdReporting_ = false;
    std::function<bool(const std::string&)> clipboard_;
};

}  // namespace bnote
