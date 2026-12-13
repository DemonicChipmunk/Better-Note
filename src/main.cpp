#include <chrono>
#include <optional>
#include <cstdint>
#include <ctime>
#include <iostream>
#include <mutex>
#include <thread>
#include <string>
#include <vector>

#include "bnote/cli/command_line.h"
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
              << "  --open [target]  Open a file by name or path, or pick from a folder or the\n"
              << "                   recent files when no target is given\n"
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

int runEditor(bool opening, const std::optional<std::string>& target) {
    bnote::Terminal terminal;
    bnote::FileDocumentStore store;
    bnote::Session session(
        store, [] { return static_cast<std::int64_t>(std::time(nullptr)); },
        terminal.currentDirectory());
    session.setClipboardWriter(
        [&terminal](const std::string& text) { return terminal.copyToClipboard(text); });
    if (const auto recents = bnote::recentFilesPath()) session.setRecentsFile(*recents);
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
            for (const auto& event : decoder.feed(*byte)) {
                session.handle(event);
                handled = true;
            }
        } else {
            for (const auto& event : decoder.flush()) {
                session.handle(event);
                handled = true;
            }
            if (!handled) {
                std::this_thread::sleep_for(std::chrono::milliseconds(50));
            }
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
