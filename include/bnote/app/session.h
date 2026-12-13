#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

#include "bnote/editor/editor.h"
#include "bnote/history/version_history.h"
#include "bnote/input/key_event.h"
#include "bnote/storage/autosave_policy.h"
#include "bnote/storage/document_store.h"

namespace bnote {

enum class SessionMode { Editing, NamePrompt, History };
enum class SaveTarget { Internal, External };

// One open document: routes keys to the editor, the name prompt, or the
// version history, and decides when and where the document is saved.
// Knows nothing about the terminal or the operating system.
class Session {
public:
    // `clock` returns the current time in Unix seconds. `defaultDirectory` is the
    // folder the external-save prompt starts in.
    Session(DocumentStore& store, std::function<std::int64_t()> clock,
            std::string defaultDirectory);

    void handle(const KeyEvent& event);
    void tick();  // runs autosave if due; called by the main loop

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

private:
    void handleEditing(const KeyEvent& event);
    void handlePrompt(const KeyEvent& event);
    void handleHistory(const KeyEvent& event);

    void confirmPrompt();
    void openPrompt(SaveTarget target);
    void quit();
    bool dirty() const;

    // Saves to the chosen target. Returns false (and sets the message) on failure.
    bool save();
    bool saveInternal(const std::string& path);
    bool saveExternal(const std::string& path);
    void revertSelected();

    DocumentStore& store_;
    std::function<std::int64_t()> clock_;
    std::string defaultDirectory_;

    Editor editor_;
    VersionHistory history_;
    AutosavePolicy autosave_;

    SessionMode mode_ = SessionMode::Editing;
    SaveTarget promptTarget_ = SaveTarget::Internal;
    std::string prompt_;
    std::string message_;
    std::size_t selection_ = 0;

    std::string internalPath_;  // empty until a name is chosen
    std::string externalPath_;  // empty until a file is chosen
    std::string pendingOverwrite_;  // existing external path awaiting a second confirm
    std::string savedText_;     // text as of the last successful save
    bool quitWarned_ = false;
    bool quit_ = false;
};

}  // namespace bnote
