#include <iostream>
#include <string>
#include <vector>

#include "bnote/cli/command_line.h"
#include "bnote/editor/editor.h"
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
    bnote::Editor editor;
    bnote::KeyDecoder decoder;

    editor.setViewSize(terminal.size().rows, terminal.size().cols);
    terminal.write(bnote::renderFrame(editor.layout(), editor.viewport()));
    while (editor.running()) {
        const auto byte = terminal.readByte();
        if (!byte) {
            break; // input closed
        }
        // Re-read the window size on every key so resizing the console takes effect.
        const bnote::ScreenSize screen = terminal.size();
        editor.setViewSize(screen.rows, screen.cols);
        for (const auto& event : decoder.feed(*byte)) {
            editor.handle(event);
        }
        terminal.write(bnote::renderFrame(editor.layout(), editor.viewport()));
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
