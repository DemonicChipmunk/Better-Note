#ifndef BNOTE_CLI_CONTROLS_H
#define BNOTE_CLI_CONTROLS_H

#include <string>
#include <vector>

namespace bnote {

// One key or key combination and what it does.
struct ControlEntry {
    std::string keys;    // e.g. "Ctrl+S"
    std::string action;  // e.g. "Save"
};

// A group of entries that share a mode, such as "Editing" or "Version history".
struct ControlSection {
    std::string title;
    std::vector<ControlEntry> entries;
};

// Every user input shortcut, grouped by the place it works.
const std::vector<ControlSection>& controlSections();

// The text `bnote --controls` prints: each section with its keys aligned in a column.
std::string formatControls();

} // namespace bnote

#endif // BNOTE_CLI_CONTROLS_H
