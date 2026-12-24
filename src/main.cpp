#include <chrono>
#include <algorithm>
#include <filesystem>
#include <optional>
#include <cstdint>
#include <ctime>
#include <iostream>
#include <mutex>
#include <thread>
#include <string>
#include <vector>

#include "bnote/cli/command_line.h"
#include "bnote/cli/controls.h"
#include "bnote/app/file_deletion.h"
#include "bnote/app/uninstall.h"
#include "bnote/app/session.h"
#include "bnote/storage/document_store.h"
#include "bnote/storage/open_targets.h"
#include "bnote/storage/recent_files.h"
#include "bnote/input/key_decoder.h"
#include "bnote/render/renderer.h"
#include "bnote/terminal/terminal.h"
#include "bnote/version.h"

namespace {

void printUsage(const std::string& programName) {
    std::cout << "Usage: " << programName << " [options]\n"
              << "\n"
              << "Run without options to open the editor.\n"
              << "\n"
              << "Options:\n"
              << "  --list           List internal documents and recent external files\n"
              << "  --controls       List every keyboard shortcut and what it does, then exit\n"
              << "  --open [target]  Open a file by name or path, or pick from a folder or the\n"
              << "                   recent files when no target is given\n"
              << "  --delete [target...]  Permanently delete files: the named ones, or pick one\n"
              << "                   from a list when no target is given. Asks before deleting\n"
              << "  --uninstall      Delete bnote.exe itself. Saved documents are kept. Asks first\n"
              << "  --uninstall-clean  Delete bnote.exe and every file bnote saved. Asks first\n"
              << "  -h, --help       Show this help message and exit\n"
              << "  -v, --version    Show version information and exit\n";
}

void printVersion() {
    std::cout << "bnote " << bnote::kVersion << '\n';
}

// Lists the internal documents and the recent external files, then returns.
int listDocuments() {
    std::cout << "Internal documents:\n";
    const std::vector<std::string> internal = bnote::listInternalDocuments();
    if (internal.empty()) std::cout << "  (none)\n";
    for (const std::string& path : internal) {
        std::cout << "  " << bnote::displayName(path) << '\n';
    }

    std::cout << "External files (recent):\n";
    bool any = false;
    bnote::FileDocumentStore store;
    if (const auto recents = bnote::recentFilesPath()) {
        std::string text;
        if (store.read(*recents, text)) {
            for (const std::string& path : bnote::parseRecentFiles(text)) {
                if (bnote::isInternalPath(path) || !store.exists(path)) continue;
                std::cout << "  " << path << '\n';
                any = true;
            }
        }
    }
    if (!any) std::cout << "  (none)\n";
    return 0;
}

// Opens what --open named: a file, a folder (pick a file in it), or a name that matches
// internal documents and recent files (pick one if several match). No name lists the recents.
void openFromCommandLine(bnote::Session& session, bnote::DocumentStore& store,
                         const std::optional<std::string>& target) {
    if (!target) {
        session.offerRecentFiles();
        return;
    }
    const std::string full = bnote::absolutePath(*target);
    if (store.exists(full)) {
        session.openDocument(full);
        return;
    }
    if (bnote::isDirectory(full)) {
        std::vector<bnote::OpenChoice> choices;
        for (const std::string& path : bnote::listFiles(full)) choices.push_back(bnote::choiceFor(path));
        if (choices.empty()) {
            session.notify("No files in " + full + ".");
        } else {
            session.offerOpenChoices(std::move(choices));
        }
        return;
    }
    const std::vector<bnote::OpenChoice> matches =
        bnote::matchOpenTargets(*target, bnote::listInternalDocuments(), session.recents());
    if (matches.empty()) {
        session.notify("No file matches '" + *target + "'.");
    } else if (matches.size() == 1) {
        session.openDocument(matches.front().path);
    } else {
        session.offerOpenChoices(matches);
    }
}

// Asks a question on the console and returns the line typed in reply.
std::string askLine(const std::string& question) {
    std::cout << question << std::flush;
    std::string line;
    std::getline(std::cin, line);
    return line;
}

// Lists the choices numbered from 1 and returns the one picked, or nullopt when the
// answer is blank or not a number in range.
std::optional<std::string> pickNumbered(const std::string& heading,
                                        const std::vector<bnote::OpenChoice>& choices) {
    std::cout << heading << '\n';
    for (std::size_t i = 0; i < choices.size(); ++i) {
        std::cout << "  " << (i + 1) << ". " << choices[i].label << '\n';
    }
    const std::string answer = askLine("Number (blank to cancel): ");
    if (answer.empty() || answer.find_first_not_of("0123456789") != std::string::npos) return std::nullopt;
    const std::size_t number = std::stoul(answer);
    if (number < 1 || number > choices.size()) return std::nullopt;
    return choices[number - 1].path;
}

// Deletes the named files, or one picked from a list when no names are given. Files are
// only removed after the user types y to confirm the list shown.
int deleteFiles(const std::vector<std::string>& targets) {
    bnote::FileDocumentStore store;
    const std::optional<std::string> recentsPath = bnote::recentFilesPath();
    std::vector<std::string> recents;
    std::string text;
    if (recentsPath && store.read(*recentsPath, text)) recents = bnote::parseRecentFiles(text);

    const std::vector<std::string> internal = bnote::listInternalDocuments();
    std::vector<std::string> chosen;
    auto choose = [&chosen](const std::string& path) {
        if (std::find(chosen.begin(), chosen.end(), path) == chosen.end()) chosen.push_back(path);
    };
    int failures = 0;

    if (targets.empty()) {
        std::vector<bnote::OpenChoice> choices;
        for (const std::string& path : internal) choices.push_back(bnote::choiceFor(path));
        for (const std::string& path : recents) {
            if (!bnote::isInternalPath(path) && store.exists(path)) choices.push_back(bnote::choiceFor(path));
        }
        if (choices.empty()) {
            std::cout << "Nothing to delete.\n";
            return 0;
        }
        if (const auto picked = pickNumbered("Choose a file to delete:", choices)) choose(*picked);
    } else {
        for (const std::string& target : targets) {
            const std::string full = bnote::absolutePath(target);
            if (store.exists(full)) {
                choose(full);
            } else if (bnote::isDirectory(full)) {
                std::cout << "'" << target << "' is a folder, not a file.\n";
                ++failures;
            } else {
                const std::vector<bnote::OpenChoice> matches =
                    bnote::matchOpenTargets(target, internal, recents);
                if (matches.empty()) {
                    std::cout << "No file matches '" << target << "'.\n";
                    ++failures;
                } else if (matches.size() == 1) {
                    choose(matches.front().path);
                } else if (const auto picked = pickNumbered("'" + target + "' matches several files:", matches)) {
                    choose(*picked);
                }
            }
        }
    }
    if (chosen.empty()) {
        if (failures == 0) std::cout << "Nothing deleted.\n";
        return failures == 0 ? 0 : 1;
    }

    std::cout << "These files will be permanently deleted:\n";
    for (const std::string& path : chosen) std::cout << "  " << path << '\n';
    const std::string answer = askLine("Type y to delete them: ");
    if (answer != "y" && answer != "Y" && answer != "yes" && answer != "YES") {
        std::cout << "Nothing deleted.\n";
        return failures == 0 ? 0 : 1;
    }

    for (const std::string& path : chosen) {
        const std::string error = bnote::deleteDocument(store, path, recents);
        if (error.empty()) {
            std::cout << "Deleted " << path << '\n';
        } else {
            std::cout << "Could not delete " << path << ": " << error << '\n';
            ++failures;
        }
    }
    if (recentsPath) store.write(*recentsPath, bnote::serializeRecentFiles(recents));
    return failures == 0 ? 0 : 1;
}

// Asks for the UNINstall confirmation. Says nothing is removed when the answer is not it.
bool confirmUninstall() {
    const std::string answer = askLine("Type UNINstall to confirm, or press Enter to cancel: ");
    if (bnote::isUninstallConfirmed(answer)) return true;
    std::cout << "Nothing removed.\n";
    return false;
}

// Removes bnote.exe once this program exits. The executable is the last thing removed,
// so a failure earlier leaves bnote in place to try again.
int removeExecutable(const std::string& exePath) {
    const std::string error = bnote::deleteExecutableAfterExit(exePath);
    if (!error.empty()) {
        std::cerr << "bnote: could not remove " << exePath << ": " << error << '\n';
        return 1;
    }
    std::cout << "Removing " << exePath << ".\n";
    return 0;
}

// --uninstall deletes only bnote.exe. --uninstall-clean also deletes every file bnote saved.
int uninstall(bool clean) {
    const std::string exePath = bnote::currentExecutablePath();
    const std::optional<std::string> root = clean ? bnote::storageRootPath() : std::nullopt;
    if (exePath.empty() || (clean && !root)) {
        std::cerr << "bnote: could not find its program or storage folder.\n";
        return 1;
    }

    std::vector<std::string> documents;
    if (clean) {
        documents = bnote::listInternalDocuments();
        // A document another session has open is locked. Deleting it now would lose that
        // session's work, so stop before anything is removed.
        bnote::FileDocumentStore store;
        for (const std::string& path : documents) {
            if (!store.tryLock(path)) {
                std::cerr << "bnote: '" << bnote::displayName(path) << "' is open in another bnote session.\n"
                          << "Close that session and run --uninstall-clean again. Nothing was removed.\n";
                return 1;
            }
            store.unlock(path);
        }
    }

    std::cout << "WARNING: This permanently deletes bnote itself:\n"
              << "  " << exePath << "\n";
    if (clean) {
        std::cout << "and all of its saved data:\n"
                  << "  - " << documents.size() << " saved document(s), with all their saved versions:\n";
        for (const std::string& path : documents) std::cout << "      " << bnote::displayName(path) << '\n';
        std::cout << "  - unsaved text kept for recovery, and the list of recent files\n"
                  << "  - everything in " << *root << "\n"
                  << "\n"
                  << "Files you saved outside bnote (F12 copies and other files) are not touched.\n";
    } else {
        std::cout << "\n"
                  << "Your saved documents and their version history are kept.\n"
                  << "Use --uninstall-clean to delete those too.\n";
    }
    std::cout << "The folder is not removed from your PATH. This cannot be undone.\n\n";
    if (!confirmUninstall()) return 0;

    if (clean) {
        std::error_code ec;
        std::filesystem::remove_all(*root, ec);
        if (ec) {
            std::cerr << "bnote: could not delete all of bnote's saved files in " << *root << ": "
                      << ec.message() << '\n'
                      << "bnote.exe was not deleted. Fix the problem and run --uninstall-clean again.\n";
            return 1;
        }
        std::cout << "Deleted " << *root << '\n';
    }
    return removeExecutable(exePath);
}

int runEditor(bool opening, const std::optional<std::string>& target) {
    bnote::Terminal terminal;
    bnote::FileDocumentStore store;
    bnote::Session session(
        store, [] { return static_cast<std::int64_t>(std::time(nullptr)); },
        terminal.currentDirectory());
    session.setClipboardWriter(
        [&terminal](const std::string& text) { return terminal.copyToClipboard(text); });
    session.setHoldReporting(terminal.reportsHeldKeys());
    if (const auto recents = bnote::recentFilesPath()) session.setRecentsFile(*recents);
    if (const auto settings = bnote::settingsFilePath()) session.setSettingsFile(*settings);
    bnote::KeyDecoder decoder;
    // The main loop and the console close handler (another thread) both use the session.
    std::mutex sessionMutex;
    if (const auto recovery = bnote::recoveryPathFor(static_cast<std::int64_t>(std::time(nullptr)))) {
        session.setRecoveryPath(*recovery);
    }
    if (opening) {
        // Opening a file skips the recovery prompt; the unsaved text is kept for the next launch.
        openFromCommandLine(session, store, target);
    } else {
        // Unsaved text left by an earlier session is offered before editing starts.
        std::vector<bnote::RecoveryItem> pending;
        for (const std::string& path : bnote::listRecoveryFiles()) {
            std::string text;
            if (store.read(path, text)) pending.push_back({path, text});
        }
        session.offerRecovery(std::move(pending));
    }
    terminal.setCloseHandler([&] {
        std::lock_guard<std::mutex> lock(sessionMutex);
        session.saveOnClose();
    });

    bnote::ScreenSize screen = terminal.size();
    auto redraw = [&] {
        session.setScreenSize(screen.rows, screen.cols);
        terminal.write(bnote::renderSession(session, screen));
    };
    redraw();

    while (!session.quitRequested()) {
        bool idle = false;
        {
            std::lock_guard<std::mutex> lock(sessionMutex);
            // The editor's view follows the console size, so wrapping and scrolling
            // match what is on screen.
            const bnote::ScreenSize current = terminal.size();
            const bool resized = current.rows != screen.rows || current.cols != screen.cols;
            screen = current;
            session.setScreenSize(screen.rows, screen.cols);
            bool handled = false;
            if (terminal.keyAvailable()) {
                const auto byte = terminal.readByte();
                if (!byte) {
                    break; // input closed
                }
                for (bnote::KeyEvent event : decoder.feed(*byte)) {
                    event.held = terminal.heldWithLastByte();
                    session.handle(event);
                    handled = true;
                }
            } else {
                for (const auto& event : decoder.flush()) {
                    session.handle(event);
                    handled = true;
                }
                idle = !handled;
            }
            if (session.quitRequested()) {
                break;
            }
            const std::string before = session.message();
            session.tick();
            if (handled || resized || session.message() != before) {
                redraw();
            }
        }
        // Sleep without holding the lock, or the close handler thread could not run.
        if (idle) {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
    }
    terminal.setCloseHandler(nullptr);
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    const std::string programName = (argc > 0 && argv[0]) ? argv[0] : "bnote";
    const std::vector<std::string> args(argv + 1, argv + argc);

    const auto command = bnote::parseCommandLine(args);
    switch (command.kind) {
    case bnote::CommandKind::Run:
        return runEditor(false, std::nullopt);
    case bnote::CommandKind::Open:
        return runEditor(true, command.target);
    case bnote::CommandKind::List:
        return listDocuments();
    case bnote::CommandKind::Controls:
        std::cout << bnote::formatControls();
        return 0;
    case bnote::CommandKind::Delete:
        return deleteFiles(command.targets);
    case bnote::CommandKind::Uninstall:
        return uninstall(false);
    case bnote::CommandKind::UninstallClean:
        return uninstall(true);
    case bnote::CommandKind::Help:
        printUsage(programName);
        return 0;
    case bnote::CommandKind::Version:
        printVersion();
        return 0;
    case bnote::CommandKind::Error:
        std::cerr << "bnote: " << command.message << '\n';
        printUsage(programName);
        return 1;
    }
    return 1;
}
