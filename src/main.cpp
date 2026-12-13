#include <iostream>
#include <string>
#include <vector>

#include "bnote/version.h"

namespace {

void printUsage(const std::string& programName) {
    std::cout << "Usage: " << programName << " [options]\n"
              << "\n"
              << "Options:\n"
              << "  -h, --help       Show this help message and exit\n"
              << "  -v, --version    Show version information and exit\n";
}

void printVersion() {
    std::cout << "bnote " << bnote::kVersion << '\n';
}

} // namespace

int main(int argc, char* argv[]) {
    const std::string programName = (argc > 0 && argv[0]) ? argv[0] : "bnote";
    const std::vector<std::string> args(argv + 1, argv + argc);

    if (args.empty()) {
        printUsage(programName);
        return 0;
    }

    for (const auto& arg : args) {
        if (arg == "-h" || arg == "--help") {
            printUsage(programName);
            return 0;
        }
        if (arg == "-v" || arg == "--version") {
            printVersion();
            return 0;
        }
    }

    std::cerr << "bnote: unknown argument '" << args.front() << "'\n";
    printUsage(programName);
    return 1;
}
