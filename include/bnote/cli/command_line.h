#ifndef BNOTE_CLI_COMMAND_LINE_H
#define BNOTE_CLI_COMMAND_LINE_H

#include <string>
#include <vector>

namespace bnote {

enum class CommandKind { Run, Help, Version, Error };

struct Command {
    CommandKind kind;
    std::string message; // Set for Error: describes what was wrong.
};

// Decides what the program should do from its arguments (excluding the program name).
Command parseCommandLine(const std::vector<std::string>& args);

} // namespace bnote

#endif // BNOTE_CLI_COMMAND_LINE_H
