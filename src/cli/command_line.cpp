#include "bnote/cli/command_line.h"

namespace bnote {

Command parseCommandLine(const std::vector<std::string>& args) {
    if (args.empty()) {
        return {CommandKind::Run, ""};
    }

    // Only the first argument is considered for now; anything else is an error.
    const std::string& arg = args.front();
    if (arg == "-h" || arg == "--help") {
        return {CommandKind::Help, ""};
    }
    if (arg == "-v" || arg == "--version") {
        return {CommandKind::Version, ""};
    }
    return {CommandKind::Error, "unknown argument '" + arg + "'"};
}

} // namespace bnote
