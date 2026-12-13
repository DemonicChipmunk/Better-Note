#include <chrono>
#include <cstdint>
#include <ctime>
#include <iostream>
#include <thread>
#include <string>
#include <vector>

#include "bnote/cli/command_line.h"
#include "bnote/app/session.h"
#include "bnote/storage/document_store.h"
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
              << "  -h, --help       Show this help message and exit\n"
              << "  -v, --version    Show version information and exit\n";
}

void printVersion() {
    std::cout << "bnote " << bnote::kVersion << '\n';
}

int runEditor() {
    bnote::Terminal terminal;
    bnote::FileDocumentStore store;
    bnote::Session session(
        store, [] { return static_cast<std::int64_t>(std::time(nullptr)); },
        terminal.currentDirectory());
    bnote::KeyDecoder decoder;

    auto redraw = [&] { terminal.write(bnote::renderSession(session, terminal.size())); };
    redraw();

    while (!session.quitRequested()) {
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
        if (handled || session.message() != before) {
            redraw();
        }
    }
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    const std::string programName = (argc > 0 && argv[0]) ? argv[0] : "bnote";
    const std::vector<std::string> args(argv + 1, argv + argc);

    const auto command = bnote::parseCommandLine(args);
    switch (command.kind) {
    case bnote::CommandKind::Run:
        return runEditor();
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
