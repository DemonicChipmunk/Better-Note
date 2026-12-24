#include "bnote/app/session.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <optional>
#include <utility>

#include "bnote/storage/document_file.h"
#include "bnote/storage/recent_files.h"
#include "bnote/text/utf8.h"

namespace bnote {

namespace {

const char* const kQuitWarning = "Unsaved changes. Press Ctrl+Q again to quit.";

// Same whitespace set validateInternalName trims.
std::string trimmed(const std::string& s) {
    const char* ws = " \t\r\n";
    const std::size_t b = s.find_first_not_of(ws);
    if (b == std::string::npos) return std::string();
    const std::size_t e = s.find_last_not_of(ws);
    return s.substr(b, e - b + 1);
}

// Where a copy of a document made before it was upgraded is kept: the same name plus ".bak" for the
// newest (age 0), ".bak.1" for the one before it, and so on. None of these ends in ".bnote", so
// none is mistaken for a document.
std::string backupPathFor(const std::string& documentPath, int age) {
    return age == 0 ? documentPath + ".bak" : documentPath + ".bak." + std::to_string(age);
}

// Adds `bytes`, the file as it is about to be upgraded, as the newest backup of `path`. Each earlier
// backup moves one place along first, oldest first, so every one is copied before the place it
// takes is written over. Only the one past the limit is lost. A gap left by a deleted backup stays
// a gap. False if any copy could not be made, in which case nothing that was kept is gone.
bool addBackup(DocumentStore& store, const std::string& path, const std::string& bytes) {
    for (int age = kMaxUpgradeBackups - 1; age >= 1; --age) {
        const std::string newer = backupPathFor(path, age - 1);
        if (!store.exists(newer)) continue;
        std::string content;
        if (!store.read(newer, content) || !store.write(backupPathFor(path, age), content)) return false;
    }
    return store.write(backupPathFor(path, 0), bytes);
}

bool isSeparator(char c) { return c == '\\' || c == '/'; }

// The separator a folder path uses: "/" for a Linux path, otherwise "\" (Windows).
char folderSeparator(const std::string& folder) {
    return folder.find('/') != std::string::npos ? '/' : '\\';
}

// The lines of a version's text, without the newlines. Empty text is one empty line.
std::vector<std::string> splitLines(const std::string& text) {
    std::vector<std::string> lines;
    std::size_t start = 0;
    while (true) {
        const std::size_t end = text.find('\n', start);
        if (end == std::string::npos) {
            lines.push_back(text.substr(start));
            break;
        }
        lines.push_back(text.substr(start, end - start));
        start = end + 1;
    }
    return lines;
}

// The highlights as they are written in a document file, and back.
std::vector<StoredHighlight> toStored(const std::vector<Highlight>& highlights) {
    std::vector<StoredHighlight> stored;
    stored.reserve(highlights.size());
    for (const Highlight& h : highlights) {
        stored.push_back({static_cast<std::int64_t>(h.range.start.row),
                          static_cast<std::int64_t>(h.range.start.col),
                          static_cast<std::int64_t>(h.range.end.row),
                          static_cast<std::int64_t>(h.range.end.col), h.color});
    }
    return stored;
}

std::vector<Highlight> fromStored(const std::vector<StoredHighlight>& stored) {
    std::vector<Highlight> highlights;
    highlights.reserve(stored.size());
    for (const StoredHighlight& h : stored) {
        highlights.push_back({{{static_cast<std::size_t>(h.startRow), static_cast<std::size_t>(h.startCol)},
                               {static_cast<std::size_t>(h.endRow), static_cast<std::size_t>(h.endCol)}},
                              static_cast<HighlightColor>(h.color)});
    }
    return highlights;
}

// True if `path` ends in ".bnote", ignoring ASCII case.
bool hasInternalExtension(const std::string& path) {
    const std::string ext = ".bnote";
    if (path.size() < ext.size()) return false;
    return std::equal(ext.begin(), ext.end(), path.end() - static_cast<std::ptrdiff_t>(ext.size()),
                      [](char e, char c) {
                          return e == static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                      });
}

// Removes the last UTF-8 code point.
void popCodePoint(std::string& s) {
    while (!s.empty()) {
        const unsigned char c = static_cast<unsigned char>(s.back());
        s.pop_back();
        if ((c & 0xC0) != 0x80) break;  // stop after the lead byte
    }
}

}  // namespace

Session::Session(DocumentStore& store, std::function<std::int64_t()> clock,
                 std::string defaultDirectory)
    : store_(store), clock_(std::move(clock)), defaultDirectory_(std::move(defaultDirectory)) {}

Session::~Session() { releaseLock(); }

void Session::releaseLock() {
    if (lockedPath_.empty()) return;
    store_.unlock(lockedPath_);
    lockedPath_.clear();
}

bool Session::claim(const std::string& path) {
    if (path == lockedPath_) return true;
    // Take the new lock before giving up the old one, so a refusal changes nothing.
    if (!store_.tryLock(path)) return false;
    if (!lockedPath_.empty()) store_.unlock(lockedPath_);
    lockedPath_ = path;
    return true;
}

void Session::acquireLock(const std::string& path) {
    releaseLock();
    readOnly_ = !store_.tryLock(path);
    readOnlyReason_ = ReadOnlyReason::OtherSession;
    if (!readOnly_) lockedPath_ = path;
}

void Session::makeReadOnly(ReadOnlyReason reason) {
    releaseLock();  // nothing here will be written, so another session may as well edit it
    readOnly_ = true;
    readOnlyReason_ = reason;
}

std::string Session::readOnlyNotice() const {
    switch (readOnlyReason_) {
    case ReadOnlyReason::NotUpgraded: return "Read-only: this file is in an older format and was not upgraded.";
    case ReadOnlyReason::NotRepaired: return "Read-only: this file was damaged and could not be repaired.";
    case ReadOnlyReason::OtherSession: break;
    }
    return "Read-only: this file is open in another session.";
}

void Session::handle(const KeyEvent& event) {
    message_.clear();
    switch (mode_) {
    case SessionMode::Editing:     handleEditing(event); break;
    case SessionMode::NamePrompt:  handlePrompt(event); break;
    case SessionMode::History:     handleHistory(event); break;
    case SessionMode::ConfirmExit: handleExitConfirm(event); break;
    case SessionMode::Recovery:    handleRecovery(event); break;
    case SessionMode::Open:        handleOpen(event); break;
    case SessionMode::Find:        handleFind(event); break;
    case SessionMode::ConfirmUpgrade: handleUpgradeConfirm(event); break;
    }
    // The quit warning only holds for the key press straight after it.
    if (event.type != KeyType::Quit) quitWarned_ = false;
}

void Session::setScreenSize(std::size_t rows, std::size_t cols) {
    // The last two rows are the status row and the shortcut bar.
    editor_.setViewSize(rows > 2 ? rows - 2 : 1, cols);
}

std::vector<Shortcut> Session::shortcuts() const {
    switch (mode_) {
    case SessionMode::Editing: {
        switch (chord_) {
        case Chord::Color:
            return {{"r/g/b", "Color"}, {"Backspace", "Remove"}, {"Esc", "Done"}};
        case Chord::Jump:
            return {{"r/g/b", "Filter color"}, {"a", "All colors"}, {"F3", "Next"}, {"Shift+F3", "Previous"},
                    {"Esc", "Done"}};
        case Chord::None:
            break;
        }
        std::vector<Shortcut> keys;
        if (!readOnly_) keys.push_back({"F2", "Save"});
        keys.insert(keys.end(), {
            {"F12", "Save as"},
            {"Ctrl+R", "History"},
            {"Ctrl+F", "Find"},
            {"Ctrl+W", editor_.wrapping() ? "Wrap: on" : "Wrap: off"},
            {"Shift+Arrows", "Select"},
        });
        if (!editor_.highlights().empty()) {
            keys.push_back({"F3", "Next highlight"});
            if (holdReporting_) keys.push_back({"Hold F3 + r/g/b/a", "Filter color"});
        }
        if (editor_.hasSelection()) {
            if (canHighlight()) {
                keys.push_back({"F4", "Highlight"});
                if (holdReporting_) {
                    keys.push_back({"Hold F4 + r/g/b", "Color"});
                    keys.push_back({"Hold F4 + Backspace", "Remove"});
                }
            }
            keys.push_back({"Ctrl+C", "Copy"});
            keys.push_back({"Esc", "Clear selection"});
        } else {
            keys.push_back({"Ctrl+C", "Exit"});
        }
        keys.push_back({"Ctrl+Q", "Quit"});
        return keys;
    }
    case SessionMode::NamePrompt:
        return {{"Enter or F2", "Save"}, {"Esc", "Cancel"}};
    case SessionMode::History:
        if (historyPane_ == HistoryPane::Text) {
            return {{"Up/Down", "Scroll"}, {"Tab", "Versions"}, {"r", "Revert"},
                    {"t", historyWholeText_ ? "Changes only" : "Whole text"}, {"Esc", "Close"}};
        }
        return {{"Up/Down", "Select"}, {"Tab", "Scroll text"}, {"r", "Revert"},
                {"t", historyWholeText_ ? "Changes only" : "Whole text"}, {"Esc", "Close"}};
    case SessionMode::ConfirmExit:
        return {{"S", "Save and exit"}, {"D", "Discard and exit"}, {"Esc", "Cancel"}};
    case SessionMode::Recovery:
        return {{"R", "Restore now"}, {"L", "Later"}, {"D", "Delete"}};
    case SessionMode::Open:
        return {{"Up/Down", "Select file"}, {"Enter", "Open"}, {"Esc", "Cancel"}};
    case SessionMode::Find:
        return {{"Enter", "Next match"}, {"Esc", "Done"}};
    case SessionMode::ConfirmUpgrade:
        return {{"Y", "Upgrade"}, {"A", "Always upgrade"}, {"N or Esc", "Not now (read-only)"}};
    }
    return {};
}

std::string Session::documentName() const {
    const std::string& path = internalPath_.empty() ? externalPath_ : internalPath_;
    if (path.empty()) return "Untitled";
    const std::size_t slash = path.find_last_of("\\/");
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

bool Session::hasUnsavedChanges() const { return dirty(); }

void Session::setRecoveryPath(std::string path) { recoveryPath_ = std::move(path); }

void Session::saveOnClose() {
    if (readOnly_) return;
    if (!dirty()) {
        recordVersionOnClose();
        return;
    }
    if (!internalPath_.empty() || !externalPath_.empty()) {
        save(SaveReason::Close);
        return;
    }
    // Nothing to name the document by yet, so keep the text in the recovery file.
    // A draft with nothing but whitespace is not worth keeping.
    if (recoveryPath_.empty() || trimmed(editor_.text()).empty()) return;
    store_.write(recoveryPath_, editor_.text());
}

void Session::tick() {
    if (internalPath_.empty() || readOnly_) return;  // only named internal documents autosave
    const std::int64_t now = clock_();
    if (!autosave_.due(now)) return;
    if (!dirty()) {
        autosave_.noteSaved();
        return;
    }
    if (!saveInternal(internalPath_, SaveReason::Autosave)) {
        // Still dirty; try again after the idle interval rather than on every tick.
        autosave_.noteSaved();
        autosave_.noteEdit(now);
    }
}

void Session::handleEditing(const KeyEvent& event) {
    if (applyHeldKey(event)) return;
    // Any key ends a chord unless the chord takes it.
    const Chord chord = std::exchange(chord_, Chord::None);
    if (chord != Chord::None && continueChord(chord, event)) return;

    const bool changesText = event.type == KeyType::Char || event.type == KeyType::Enter ||
                             event.type == KeyType::Backspace || event.type == KeyType::Save ||
                             event.type == KeyType::Tab || event.type == KeyType::BackTab ||
                             event.type == KeyType::Highlight;
    if (readOnly_ && changesText) {
        message_ = readOnlyNotice();
        return;
    }
    switch (event.type) {
    case KeyType::Save:
        if (internalPath_.empty() && externalPath_.empty()) {
            openPrompt(SaveTarget::Internal);
        } else {
            save();
        }
        return;
    case KeyType::SaveExternal:
        if (externalPath_.empty()) {
            openPrompt(SaveTarget::External);
        } else {
            saveExternal(externalPath_);
        }
        return;
    case KeyType::Find:
        mode_ = SessionMode::Find;
        message_ = "Type the text to find.";
        return;
    case KeyType::History:
        if (history_.size() == 0) {
            message_ = "No versions yet.";
            return;
        }
        selection_ = history_.size() - 1;
        historyPane_ = HistoryPane::Versions;
        historyScroll_ = 0;
        mode_ = SessionMode::History;
        return;
    case KeyType::Quit:
        quit();
        return;
    case KeyType::Copy:
        if (editor_.hasSelection()) {
            copySelection();
        } else {
            requestExit();
        }
        return;
    case KeyType::Highlight:
        startColor();
        return;
    case KeyType::JumpNext:
    case KeyType::JumpPrevious:
        startJump(event.type == KeyType::JumpNext);
        return;
    case KeyType::Char:
    case KeyType::Enter:
    case KeyType::Backspace:
    case KeyType::Tab:
    case KeyType::BackTab:
        editor_.handle(event);
        noteEdit();
        return;
    case KeyType::Up:
    case KeyType::Down:
    case KeyType::Left:
    case KeyType::Right:
    case KeyType::Home:
    case KeyType::End:
    case KeyType::WordLeft:
    case KeyType::WordRight:
    case KeyType::ShiftUp:
    case KeyType::ShiftDown:
    case KeyType::ShiftLeft:
    case KeyType::ShiftRight:
    case KeyType::ShiftHome:
    case KeyType::ShiftEnd:
    case KeyType::ShiftWordLeft:
    case KeyType::ShiftWordRight:
    case KeyType::ToggleWrap:
    case KeyType::Escape:
    case KeyType::Unknown:
        editor_.handle(event);
        return;
    }
}

void Session::setRecentsFile(std::string path) {
    recentsPath_ = std::move(path);
    recents_.clear();
    std::string text;
    if (store_.read(recentsPath_, text)) recents_ = parseRecentFiles(text);
}

void Session::rememberRecent(const std::string& path) {
    if (!touchRecentFile(recents_, path) || recentsPath_.empty()) return;
    store_.write(recentsPath_, serializeRecentFiles(recents_));
}

void Session::setSettingsFile(std::string path) {
    settingsPath_ = std::move(path);
    std::string text;
    if (store_.read(settingsPath_, text)) settings_ = parseSettings(text);
}

std::string Session::upgradePrompt() {
    return "Older file format. Upgrading makes it unreadable by earlier versions of bnote.";
}

bool Session::openDocument(const std::string& path) {
    std::string bytes;
    if (!store_.read(path, bytes)) {
        message_ = "Could not open " + displayName(path) + ".";
        return false;
    }
    bool olderFormat = false;  // a bnote document in a format this version no longer writes
    if (isInternalPath(path)) {
        if (const std::optional<int> newer = newerFormatOf(bytes)) {
            message_ = "Could not open " + displayName(path) + ": it was saved by a newer bnote (file format " +
                       std::to_string(*newer) + "; this one reads up to " + std::to_string(kFormatVersion) + ").";
            return false;
        }
        // A file that cannot be read in full is read as far as it can be, as long as its text is there.
        std::optional<StoredDocument> doc = parseDocument(bytes);
        if (!doc) doc = salvageDocument(bytes);
        if (!doc) {
            message_ = "Could not open " + displayName(path) + ": the file is damaged.";
            return false;
        }
        olderFormat = doc->format < kFormatVersion;
        damagedOnOpen_ = doc->damaged;
        acquireLock(path);
        editor_.setText(doc->current);
        editor_.setHighlights(fromStored(doc->highlights));
        history_ = VersionHistory(doc->versions);
        internalPath_ = path;
        externalPath_.clear();
        savedText_ = doc->current;
        savedHighlights_ = editor_.highlights().all();
        // The document goes on following its own rules. Text newer than the newest version has been
        // waiting since before this session began; its time counts from now.
        versionPolicy_ = VersionPolicy(doc->rules);
        if (history_.size() == 0 || history_.at(history_.size() - 1).text != doc->current) {
            versionPolicy_.noteEdit(clock_());
        }
    } else {
        damagedOnOpen_ = false;
        acquireLock(path);
        editor_.setText(bytes);
        versionPolicy_ = VersionPolicy();
        history_ = VersionHistory();
        internalPath_.clear();
        externalPath_ = path;
        savedText_ = bytes;
        savedHighlights_.clear();
    }
    selection_ = 0;
    chord_ = Chord::None;
    pendingOverwrite_.clear();
    quitAfterSave_ = false;
    autosave_.noteSaved();
    mode_ = SessionMode::Editing;
    rememberRecent(path);
    if (readOnly_) {
        message_ = "Opened " + displayName(path) + " read-only: another session has it open." +
                   (damagedOnOpen_ ? " Part of the file was damaged; what could be read is shown." : "");
    } else if (olderFormat) {
        offerUpgrade();  // a damaged file is repaired by the upgrade, if it is agreed to
    } else if (damagedOnOpen_) {
        if (repairCurrent()) message_ = "Opened " + displayName(path) + "." + repairedNote();
    } else {
        message_ = "Opened " + displayName(path) + ".";
    }
    return true;
}

void Session::offerUpgrade() {
    if (!settings_.autoUpgrade) {
        mode_ = SessionMode::ConfirmUpgrade;  // nothing is written until the user answers
        return;
    }
    if (upgradeCurrent()) {
        message_ = "Opened " + displayName(internalPath_) + " (upgraded to the current format)." + repairedNote();
    }
}

bool Session::upgradeCurrent() { return rewriteKeepingBackup(ReadOnlyReason::NotUpgraded, "upgrade"); }

bool Session::repairCurrent() { return rewriteKeepingBackup(ReadOnlyReason::NotRepaired, "repair"); }

bool Session::rewriteKeepingBackup(ReadOnlyReason reason, const std::string& action) {
    // The old file is kept beside the new one, so a rewrite that turns out badly can be undone by
    // hand. Backups from earlier ones are kept too (up to kMaxUpgradeBackups) and nothing is
    // rewritten unless the new copy was made.
    std::string original;
    if (!store_.read(internalPath_, original) || !addBackup(store_, internalPath_, original)) {
        makeReadOnly(reason);
        message_ = "Could not " + action + " " + displayName(internalPath_) + ": its backup could not be written.";
        return false;
    }
    if (!writeDocument(internalPath_, editor_.text(), history_, editor_.highlights().all())) {
        makeReadOnly(reason);
        message_ = "Could not " + action + " " + displayName(internalPath_) + ": writing the file failed.";
        return false;
    }
    autosave_.noteSaved();
    return true;
}

std::string Session::repairedNote() const {
    if (!damagedOnOpen_) return "";
    const std::string backup = backupPathFor(internalPath_, 0);
    const std::size_t slash = backup.find_last_of("\\/");
    return " Part of the file was damaged and has been repaired; the original is kept as " +
           (slash == std::string::npos ? backup : backup.substr(slash + 1)) + ".";
}

void Session::handleUpgradeConfirm(const KeyEvent& event) {
    if (event.type == KeyType::Quit) {
        quit_ = true;  // the file stays as it is
    } else if (event.type == KeyType::Escape) {
        declineUpgrade();
    } else if (event.type == KeyType::Char) {
        switch (event.ch) {
        case U'y': case U'Y': finishUpgrade(false); break;
        case U'a': case U'A': finishUpgrade(true); break;
        case U'n': case U'N': declineUpgrade(); break;
        default: break;
        }
    }
}

void Session::finishUpgrade(bool always) {
    mode_ = SessionMode::Editing;
    if (!upgradeCurrent()) return;
    bool remembered = true;
    if (always) {
        settings_.autoUpgrade = true;
        remembered = settingsPath_.empty() || store_.write(settingsPath_, serializeSettings(settings_));
    }
    message_ = "Upgraded " + displayName(internalPath_) + (remembered ? "" : ", but the choice could not be saved") +
               ". Earlier versions of bnote can no longer open it." + repairedNote();
}

void Session::declineUpgrade() {
    mode_ = SessionMode::Editing;
    makeReadOnly(ReadOnlyReason::NotUpgraded);
    message_ = "Opened " + displayName(internalPath_) + " read-only: it was not upgraded." +
               (damagedOnOpen_ ? " Part of the file was damaged; what could be read is shown." : "");
}

void Session::offerOpenChoices(std::vector<OpenChoice> choices) {
    if (choices.empty()) {
        message_ = "Nothing to open.";
        return;
    }
    choices_ = std::move(choices);
    choice_ = 0;
    mode_ = SessionMode::Open;
    message_ = "Choose a file to open.";
}

void Session::offerRecentFiles() {
    if (recents_.empty()) {
        message_ = "No recent files.";
        return;
    }
    std::vector<OpenChoice> choices;
    for (const std::string& path : recents_) choices.push_back(choiceFor(path));
    offerOpenChoices(std::move(choices));
}

void Session::handleOpen(const KeyEvent& event) {
    switch (event.type) {
    case KeyType::Up:
        if (choice_ > 0) --choice_;
        return;
    case KeyType::Down:
        if (choice_ + 1 < choices_.size()) ++choice_;
        return;
    case KeyType::Enter: {
        const std::string path = choices_[choice_].path;
        choices_.clear();
        mode_ = SessionMode::Editing;  // on failure the message says why
        openDocument(path);
        return;
    }
    case KeyType::Escape:
        choices_.clear();
        mode_ = SessionMode::Editing;
        return;
    case KeyType::Quit:
        quit_ = true;
        return;
    default:
        return;
    }
}

void Session::handleFind(const KeyEvent& event) {
    switch (event.type) {
    case KeyType::Char:
        findText_ += encodeUtf8(event.ch);
        runFind(false);  // incremental: the match is refined as the text is typed
        return;
    case KeyType::Backspace:
        popCodePoint(findText_);
        runFind(false);
        return;
    case KeyType::Enter:
    case KeyType::Find:
        runFind(true);  // the next match after the current one
        return;
    case KeyType::Escape:
        mode_ = SessionMode::Editing;  // the match stays selected, ready to copy
        return;
    case KeyType::Quit:
        quit();
        return;
    default:
        return;
    }
}

void Session::runFind(bool skipCurrent) {
    if (findText_.empty()) {
        message_ = "Type the text to find.";
        return;
    }
    switch (editor_.selectMatch(findText_, skipCurrent)) {
    case Editor::FindResult::Found:
        return;
    case Editor::FindResult::Wrapped:
        message_ = "Search wrapped to the start.";
        return;
    case Editor::FindResult::NotFound:
        message_ = "No match for \"" + findText_ + "\".";
        return;
    }
}

void Session::offerRecovery(std::vector<RecoveryItem> items) {
    // Blank recovery files hold nothing worth restoring, so they are not offered.
    items.erase(std::remove_if(items.begin(), items.end(),
                               [](const RecoveryItem& item) { return trimmed(item.text).empty(); }),
                items.end());
    recovery_ = std::move(items);
    showRecovery();
}

void Session::showRecovery() {
    if (recovery_.empty()) {
        mode_ = SessionMode::Editing;
        return;
    }
    mode_ = SessionMode::Recovery;
    message_ = "Unsaved text from an earlier session (" + std::to_string(recovery_.size()) +
               (recovery_.size() == 1 ? " item left)." : " items left).");
}

void Session::handleRecovery(const KeyEvent& event) {
    if (event.type == KeyType::Quit) {
        quit_ = true;  // everything not yet decided stays for the next launch
        return;
    }
    if (event.type == KeyType::Escape) {
        skipRecovery();
        return;
    }
    if (event.type != KeyType::Char) return;
    switch (event.ch) {
    case U'r':
    case U'R': restoreRecovery(); break;
    case U'l':
    case U'L': skipRecovery(); break;
    case U'd':
    case U'D': deleteRecovery(); break;
    default: break;
    }
}

void Session::restoreRecovery() {
    // Once restored the text is in the editor, so the file is removed. Anything else
    // still pending stays for the next launch: the editor holds one document.
    const RecoveryItem item = recovery_.front();
    recovery_.clear();
    editor_.setText(item.text);
    mode_ = SessionMode::Editing;
    message_ = store_.remove(item.path) ? "Restored unsaved text."
                                        : "Restored, but the recovery file could not be deleted.";
}

void Session::deleteRecovery() {
    const RecoveryItem item = recovery_.front();
    recovery_.erase(recovery_.begin());
    const bool removed = store_.remove(item.path);
    showRecovery();
    if (!removed) message_ = "Could not delete the recovery file.";
}

void Session::skipRecovery() {
    recovery_.erase(recovery_.begin());
    showRecovery();
}

void Session::handleExitConfirm(const KeyEvent& event) {
    if (event.type == KeyType::Escape) {
        mode_ = SessionMode::Editing;
        return;
    }
    if (event.type != KeyType::Char) return;
    if (event.ch == U's' || event.ch == U'S') {
        saveAndExit();
    } else if (event.ch == U'd' || event.ch == U'D') {
        quit_ = true;  // discard the unsaved changes
    }
}

void Session::setClipboardWriter(std::function<bool(const std::string&)> writer) {
    clipboard_ = std::move(writer);
}

void Session::requestExit() {
    if (!dirty()) {
        recordVersionOnClose();
        quit_ = true;
        return;
    }
    mode_ = SessionMode::ConfirmExit;
    message_ = "Unsaved changes.";
}

void Session::copySelection() {
    const std::string text = editor_.selectedText();
    if (!clipboard_ || !clipboard_(text)) {
        message_ = "Could not copy to the clipboard.";
        return;
    }
    const std::size_t count = codePointCount(text);
    message_ = "Copied " + std::to_string(count) + (count == 1 ? " character." : " characters.");
}

void Session::saveAndExit() {
    if (internalPath_.empty() && externalPath_.empty()) {
        // Nothing has been named yet: ask for a name, then quit once it is saved.
        quitAfterSave_ = true;
        openPrompt(SaveTarget::Internal);
        return;
    }
    if (save(SaveReason::Close)) {
        quit_ = true;
    } else {
        mode_ = SessionMode::Editing;  // the save error is shown; the user keeps editing
    }
}

void Session::handlePrompt(const KeyEvent& event) {
    switch (event.type) {
    case KeyType::Char:
        prompt_ += encodeUtf8(event.ch);
        pendingOverwrite_.clear();
        return;
    case KeyType::Backspace:
        popCodePoint(prompt_);
        pendingOverwrite_.clear();
        return;
    case KeyType::Save:
    case KeyType::Enter:
        confirmPrompt();
        return;
    case KeyType::Escape:
        prompt_.clear();
        pendingOverwrite_.clear();
        quitAfterSave_ = false;
        mode_ = SessionMode::Editing;
        return;
    default:
        return;  // everything else is ignored here
    }
}

std::vector<DiffLine> Session::historyLines() const {
    std::vector<DiffLine> lines;
    if (selection_ >= history_.size()) return lines;
    if (historyWholeText_) {
        for (const std::string& line : splitLines(history_.at(selection_).text)) {
            lines.push_back(DiffLine{DiffKind::Same, line});
        }
        return lines;
    }
    for (const DiffLine& line : history_.changesIn(selection_)) {
        if (line.kind != DiffKind::Same) lines.push_back(line);
    }
    return lines;
}

std::size_t Session::historyMaxScroll() const {
    const std::size_t total = historyLines().size();
    const std::size_t shown = editor_.viewport().height();
    return total > shown ? total - shown : 0;
}

void Session::handleHistory(const KeyEvent& event) {
    switch (event.type) {
    case KeyType::Tab:
        historyPane_ = historyPane_ == HistoryPane::Versions ? HistoryPane::Text : HistoryPane::Versions;
        message_ = historyPane_ == HistoryPane::Text ? "Scrolling the text." : "Choosing a version.";
        return;
    case KeyType::Up:  // newer; the list shows newest first
        if (historyPane_ == HistoryPane::Text) {
            if (historyScroll_ > 0) --historyScroll_;
        } else if (selection_ + 1 < history_.size()) {
            ++selection_;
            historyScroll_ = 0;
        }
        return;
    case KeyType::Down:  // older
        if (historyPane_ == HistoryPane::Text) {
            if (historyScroll_ < historyMaxScroll()) ++historyScroll_;
        } else if (selection_ > 0) {
            --selection_;
            historyScroll_ = 0;
        }
        return;
    case KeyType::Char:
        if (event.ch == U't' || event.ch == U'T') {
            historyWholeText_ = !historyWholeText_;
            historyScroll_ = 0;
            message_ = historyWholeText_ ? "Showing the whole version." : "Showing only the changes.";
            return;
        }
        if (event.ch != U'r' && event.ch != U'R') return;
        if (readOnly_) {
            message_ = readOnlyNotice();
            return;
        }
        revertSelected();
        return;
    case KeyType::Escape:
        mode_ = SessionMode::Editing;
        return;
    default:
        return;
    }
}

void Session::openPrompt(SaveTarget target) {
    promptTarget_ = target;
    prompt_.clear();
    if (target == SaveTarget::External && !defaultDirectory_.empty()) {
        prompt_ = defaultDirectory_;
        while (!prompt_.empty() && isSeparator(prompt_.back())) prompt_.pop_back();
        prompt_ += folderSeparator(defaultDirectory_);
    }
    mode_ = SessionMode::NamePrompt;
}

void Session::confirmPrompt() {
    if (promptTarget_ == SaveTarget::Internal) {
        if (std::optional<std::string> error = validateInternalName(prompt_)) {
            message_ = *error;
            return;
        }
        const std::string name = trimmed(prompt_);
        const std::optional<std::string> path = internalPathFor(name);
        if (!path) {
            message_ = "Could not save: the documents folder is not available.";
            return;
        }
        if (store_.exists(*path)) {
            message_ = "A document named \"" + name + "\" already exists.";
            return;
        }
        if (!claim(*path)) {
            message_ = "That document is open in another session.";
            return;
        }
        if (!saveInternal(*path, quitAfterSave_ ? SaveReason::Close : SaveReason::Manual)) return;
        internalPath_ = *path;
    } else {
        // Windows drops trailing dots and spaces from a file name, so compare and
        // write the path it will actually resolve to.
        std::string path = prompt_;
        while (!path.empty() && (path.back() == '.' || path.back() == ' ')) path.pop_back();
        if (path.empty() || isSeparator(path.back())) {
            message_ = "Type a file name.";
            return;
        }
        if (hasInternalExtension(path)) {
            message_ = "Refusing to overwrite an internal document.";
            return;
        }
        // An existing file is only replaced after a second confirm on the same path.
        if (path != externalPath_ && path != pendingOverwrite_ && store_.exists(path)) {
            pendingOverwrite_ = path;
            message_ = "File exists. Press F2 again to overwrite.";
            return;
        }
        // A copy saved from a named document leaves the document's own lock where it is.
        if (internalPath_.empty() && !claim(path)) {
            message_ = "That file is open in another session.";
            return;
        }
        if (!saveExternal(path)) return;
        externalPath_ = path;
    }
    pendingOverwrite_.clear();
    prompt_.clear();
    mode_ = SessionMode::Editing;
    if (quitAfterSave_) {
        quitAfterSave_ = false;
        quit_ = true;
    }
}

void Session::quit() {
    if (!dirty()) {
        recordVersionOnClose();
        quit_ = true;
        return;
    }
    if (!quitWarned_) {
        message_ = kQuitWarning;
        quitWarned_ = true;
        return;
    }
    // Second press: a named internal document is saved rather than lost. If that
    // save fails, keep running and show the error.
    if (!internalPath_.empty() && !saveInternal(internalPath_, SaveReason::Close)) return;
    quit_ = true;
}

bool Session::dirty() const {
    if (editor_.text() != savedText_) return true;
    return keepsHighlights() && editor_.highlights().all() != savedHighlights_;
}

// The color channel the key turns on or off in the color chord, if it is one of r, g and b.
static std::optional<HighlightColor> colorChannelFor(const KeyEvent& event) {
    if (event.type != KeyType::Char) return std::nullopt;
    switch (event.ch) {
    case U'r': return kRedChannel;
    case U'g': return kGreenChannel;
    case U'b': return kBlueChannel;
    default:   return std::nullopt;
    }
}

// `color` with `channel` turned on if it was off, or off if it was on. No color yet counts as black.
static HighlightColor mixed(const std::optional<HighlightColor>& color, HighlightColor channel) {
    return static_cast<HighlightColor>(color.value_or(kBlack) ^ channel);
}

// A plain text file has nowhere to put highlights; every other document does.
bool Session::keepsHighlights() const { return !internalPath_.empty() || externalPath_.empty(); }

void Session::startColor() {
    if (!keepsHighlights()) {
        message_ = "Highlights are only kept in bnote documents.";
        return;
    }
    if (!editor_.highlightSelection()) {
        message_ = "Select text first (Shift+Arrows), then press F4.";
        return;
    }
    if (!holdReporting_) chord_ = Chord::Color;
    mixColor_.reset();
    message_ = colorMessage();
    noteEdit();
}

bool Session::continueChord(Chord chord, const KeyEvent& event) {
    switch (chord) {
    case Chord::Color:
        if (!applyColorKey(event)) return false;
        if (event.type != KeyType::Backspace) chord_ = Chord::Color;  // removing the highlights ends it
        return true;
    case Chord::Jump:  return applyJumpKey(event);
    case Chord::None:  break;
    }
    return false;
}

bool Session::applyHeldKey(const KeyEvent& event) {
    switch (event.held) {
    case HeldKey::Highlight: return canHighlight() && applyColorKey(event);
    case HeldKey::Jump:      return !editor_.highlights().empty() && applyJumpKey(event);  // else the letters are text
    case HeldKey::None:      break;
    }
    return false;
}

bool Session::applyColorKey(const KeyEvent& event) {
    if (event.type == KeyType::Backspace) {
        editor_.removeHighlightsInSelection();
    } else if (const std::optional<HighlightColor> channel = colorChannelFor(event)) {
        mixColor_ = mixed(mixColor_, *channel);
        editor_.recolorSelection(*mixColor_);
        message_ = colorMessage();
    } else {
        return false;
    }
    noteEdit();
    return true;
}

void Session::startJump(bool forward) {
    mixColor_.reset();
    jump(forward, editor_.jumpOrigin());
}

bool Session::applyJumpKey(const KeyEvent& event) {
    if (event.type == KeyType::JumpNext || event.type == KeyType::JumpPrevious) {
        jump(event.type == KeyType::JumpNext, editor_.jumpOrigin());
    } else if (const std::optional<HighlightColor> channel = colorChannelFor(event)) {
        mixColor_ = mixed(mixColor_, *channel);
        jumpFilter_ = mixColor_;
        jump(jumpForward_, jumpOrigin_);
    } else if (event.type == KeyType::Char && event.ch == U'a') {
        mixColor_.reset();
        jumpFilter_.reset();
        jump(jumpForward_, jumpOrigin_);
    } else {
        return false;
    }
    return true;
}

void Session::jump(bool forward, const BufferPosition& origin) {
    jumpOrigin_ = origin;
    jumpForward_ = forward;
    const std::optional<JumpTarget> target = editor_.jumpToHighlight(forward, jumpFilter_, origin);
    message_ = jumpMessage(target, forward);
    // With no highlights in the document there is nothing to filter, so the letters stay letters.
    if (!holdReporting_ && !editor_.highlights().empty()) chord_ = Chord::Jump;
}

std::string Session::jumpMessage(const std::optional<JumpTarget>& target, bool forward) const {
    const std::string color = jumpFilter_ ? highlightColorName(*jumpFilter_) : "";
    if (!target) return color.empty() ? "No highlights." : "No " + color + " highlights.";
    const std::string filtered = color.empty() ? "" : " (" + color + ")";
    if (target->wrapped) return std::string("Wrapped to the ") + (forward ? "first" : "last") + " highlight" + filtered;
    return "Highlight " + std::to_string(target->index) + " of " +
           std::to_string(editor_.highlights().count(jumpFilter_)) + filtered;
}

std::string Session::colorMessage() const {
    const std::string color = mixColor_ ? std::string(highlightColorName(*mixColor_)) + " | " : "";
    return "Color: " + color + (holdReporting_ ? "hold F4 and press r g b to mix, Backspace removes."
                                              : "r g b to mix, Backspace removes, other key done.");
}

bool Session::save(SaveReason reason) {
    if (!internalPath_.empty()) return saveInternal(internalPath_, reason);
    return saveExternal(externalPath_);
}

void Session::noteEdit() {
    if (internalPath_.empty()) return;
    const std::int64_t now = clock_();
    autosave_.noteEdit(now);
    versionPolicy_.noteEdit(now);
}

void Session::recordVersionOnClose() {
    // Nothing is written while the question about upgrading is open, or by a session that may not write.
    if (internalPath_.empty() || readOnly_ || mode_ == SessionMode::ConfirmUpgrade) return;
    if (history_.size() > 0 && history_.at(history_.size() - 1).text == editor_.text()) return;
    saveInternal(internalPath_, SaveReason::Close);
}

bool Session::saveInternal(const std::string& path, SaveReason reason) {
    const std::string text = editor_.text();
    const std::int64_t now = clock_();
    const std::string newest = history_.size() == 0 ? std::string() : history_.at(history_.size() - 1).text;

    // The text is always written as the document's current text; whether it also becomes a version
    // depends on why it is being saved. A document with no version at all gets its first when it is
    // saved by hand or closed; an autosave of one waits for the rules, like any other.
    std::optional<VersionTrigger> trigger;
    if (history_.size() == 0 || newest != text) {
        switch (reason) {
        case SaveReason::Manual:   trigger = VersionTrigger::Manual; break;
        case SaveReason::Close:    trigger = VersionTrigger::Close; break;
        case SaveReason::Autosave: trigger = versionPolicy_.due(now, newest, text); break;
        }
    }
    VersionHistory next = history_;
    if (trigger) next.record(text, now, *trigger);
    const std::vector<Highlight>& highlights = editor_.highlights().all();
    if (!writeDocument(path, text, next, highlights)) {
        message_ = "Could not save: writing the file failed.";
        return false;
    }
    history_ = std::move(next);
    if (history_.size() > 0 && history_.at(history_.size() - 1).text == text) versionPolicy_.noteRecorded();
    savedText_ = text;
    savedHighlights_ = highlights;
    autosave_.noteSaved();
    rememberRecent(path);
    message_ = "Saved";
    return true;
}

bool Session::writeDocument(const std::string& path, const std::string& text, const VersionHistory& history,
                            const std::vector<Highlight>& highlights) {
    StoredDocument doc{text, history.versions(), toStored(highlights)};
    doc.rules = versionPolicy_.rules();
    return store_.write(path, serializeDocument(doc));
}

bool Session::saveExternal(const std::string& path) {
    const std::string text = editor_.text();
    if (!store_.write(path, text)) {
        message_ = "Could not save: writing the file failed.";
        return false;
    }
    // An external copy of an internal document does not make the internal file current.
    if (internalPath_.empty()) savedText_ = text;
    rememberRecent(path);
    message_ = "Saved";
    return true;
}

void Session::revertSelected() {
    if (internalPath_.empty()) return;
    const std::int64_t now = clock_();
    const std::string current = editor_.text();
    const std::string restored = history_.at(selection_).text;

    VersionHistory next = history_;
    // Keep unsaved edits as a version, so reverting never loses text.
    if (next.at(next.size() - 1).text != current) next.record(current, now, VersionTrigger::Revert);
    next.revertTo(selection_, now);

    // Versions hold no highlights. The current ones stay, cut to fit the restored text.
    const std::vector<Highlight> kept = Highlights::fitted(editor_.highlights().all(), splitLines(restored));

    if (!writeDocument(internalPath_, restored, next, kept)) {
        message_ = "Could not save: writing the file failed.";
        return;
    }
    history_ = std::move(next);
    versionPolicy_.noteRecorded();
    editor_.setText(restored);
    editor_.setHighlights(kept);
    savedText_ = restored;
    savedHighlights_ = kept;
    autosave_.noteSaved();
    mode_ = SessionMode::Editing;
    message_ = "Reverted to version " + std::to_string(selection_ + 1);
}

}  // namespace bnote
