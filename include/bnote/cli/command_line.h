#ifndef BNOTE_CLI_COMMAND_LINE_H
#define BNOTE_CLI_COMMAND_LINE_H

#include <optional>
#include <string>
#include <vector>

namespace bnote {

// Run opens the editor; Open opens it on a file (or picks one) given by `target`.
// Uninstall deletes bnote.exe; UninstallClean also deletes every file bnote saved.
// Controls prints every user input shortcut and exits.
enum class CommandKind { Run, Help, Version, List, Controls, Open, Delete, Uninstall, UninstallClean, Error };

struct Command {
    CommandKind kind;
    std::string message;                  // Set for Error: describes what was wrong.
    std::optional<std::string> target = std::nullopt;  // Open: the file name or path given, if any.
    std::vector<std::string> targets;                  // Delete: the names or paths given, if any.
};

// Decides what the program should do from its arguments (excluding the program name).
Command parseCommandLine(const std::vector<std::string>& args);

} // namespace bnote

#endif // BNOTE_CLI_COMMAND_LINE_H
