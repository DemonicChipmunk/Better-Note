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
    if (arg == "--list") {
        if (args.size() > 1) return {CommandKind::Error, "--list takes no other arguments"};
        return {CommandKind::List, ""};
    }
    if (arg == "--controls") {
        if (args.size() > 1) return {CommandKind::Error, "--controls takes no other arguments"};
        return {CommandKind::Controls, ""};
    }
    if (arg == "--open") {
        if (args.size() > 2) return {CommandKind::Error, "--open takes one file name or path"};
        if (args.size() == 2) return {CommandKind::Open, "", args[1]};
        return {CommandKind::Open, ""};
    }
    if (arg == "--delete") {
        return {CommandKind::Delete, "", std::nullopt, std::vector<std::string>(args.begin() + 1, args.end())};
    }
    if (arg == "--uninstall") {
        if (args.size() > 1) return {CommandKind::Error, "--uninstall takes no other arguments"};
        return {CommandKind::Uninstall, ""};
    }
    if (arg == "--uninstall-clean") {
        if (args.size() > 1) return {CommandKind::Error, "--uninstall-clean takes no other arguments"};
        return {CommandKind::UninstallClean, ""};
    }
    return {CommandKind::Error, "unknown argument '" + arg + "'"};
}

} // namespace bnote
