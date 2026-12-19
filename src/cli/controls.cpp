#include "bnote/cli/controls.h"

#include <algorithm>
#include <cstddef>

namespace bnote {

// Keep this in step with the key handling in app/session.cpp and input/key_decoder.cpp.
const std::vector<ControlSection>& controlSections() {
    static const std::vector<ControlSection> sections = {
        {"Editing", {
            {"Printable keys", "Insert text at the cursor"},
            {"Enter", "Start a new line"},
            {"Backspace", "Delete the character before the cursor"},
            {"Arrow keys", "Move the cursor (Up/Down move by screen row when wrapping)"},
            {"Shift+Arrows", "Select text from the cursor; typing or Backspace replaces the selection"},
            {"Home / End", "Move to the start or end of the line"},
            {"Shift+Home / Shift+End", "Extend the selection to the start or end of the line"},
            {"Ctrl+Left / Ctrl+Right", "Move by word"},
            {"Ctrl+Shift+Left / Ctrl+Shift+Right", "Extend the selection by word"},
            {"Tab", "Indent: insert spaces to the next tab stop, or indent the selected lines"},
            {"Shift+Tab", "Remove indentation from the current or selected lines"},
            {"Esc", "Clear the selection"},
            {"Ctrl+C", "Copy the selection to the clipboard; with nothing selected, exit (asks to save first if there are unsaved changes)"},
            {"Ctrl+W", "Turn line wrapping on or off"},
            {"F2 or Ctrl+S", "Save (a new document asks for a name first)"},
            {"F12", "Save a plain-text copy to a path you choose"},
            {"Ctrl+R", "Open version history"},
            {"Ctrl+F", "Find text"},
            {"F4", "Highlight the selected text in yellow (kept with the document)"},
            {"r / g / b (with F4)", "Mix the highlight color: each key turns red, green or blue on or off, giving all eight mixes. Hold F4 while pressing them; where the terminal cannot tell that F4 is held, press F4 first, then the keys, and any other key ends it"},
            {"Backspace (with F4)", "Remove the highlight from the selected text, pressed the same way as r / g / b with F4"},
            {"F3 / Shift+F3", "Jump to the next or previous highlight and select it (wraps around); also works in a read-only document"},
            {"r / g / b / a (with F3)", "Jump only between highlights of one color: r, g and b mix the color to look for, a goes back to all colors. Hold F3 while pressing them; where the terminal cannot tell that F3 is held, press F3 first, then the keys (F3 / Shift+F3 keep jumping, any other key ends it)"},
            {"Ctrl+Q", "Quit (with unsaved changes, press it twice)"},
        }},
        {"Name prompt (saving a new document or a plain-text copy)", {
            {"Printable keys", "Type the name or path"},
            {"Backspace", "Delete the character before the cursor"},
            {"Enter or F2 or Ctrl+S", "Save"},
            {"Esc", "Cancel"},
        }},
        {"Find", {
            {"Printable keys", "Search as you type"},
            {"Backspace", "Delete the last character of the search"},
            {"Enter or Ctrl+F", "Go to the next match (wraps to the top)"},
            {"Esc", "Finish searching; the match stays selected"},
            {"Ctrl+Q", "Quit"},
        }},
        {"Version history", {
            {"Tab", "Move between the version list and the text"},
            {"Up / Down", "Select a version (list) or scroll the text"},
            {"r", "Revert the document to the selected version"},
            {"t", "Switch between the changes only and the whole version"},
            {"Esc", "Close version history"},
        }},
        {"Open a file", {
            {"Up / Down", "Select a file"},
            {"Enter", "Open the selected file"},
            {"Esc", "Cancel"},
            {"Ctrl+Q", "Quit"},
        }},
        {"Older file format when opening a document", {
            {"Y", "Upgrade it now; earlier versions of bnote can no longer open it"},
            {"A", "Upgrade it, and upgrade older documents without asking from now on"},
            {"N or Esc", "Open it read-only, leaving the file as it is"},
            {"Ctrl+Q", "Quit"},
        }},
        {"Unsaved changes when exiting", {
            {"S", "Save and exit"},
            {"D", "Discard the changes and exit"},
            {"Esc", "Cancel"},
        }},
        {"Unsaved text from an earlier session", {
            {"R", "Restore it into the editor"},
            {"L", "Leave it for the next launch"},
            {"D", "Delete it"},
            {"Esc", "Leave it for the next launch"},
            {"Ctrl+Q", "Quit; the rest stay for the next launch"},
        }},
    };
    return sections;
}

std::string formatControls() {
    std::string out;
    bool first = true;
    for (const ControlSection& section : controlSections()) {
        if (!first) out += '\n';
        first = false;
        out += section.title + ":\n";

        std::size_t keyWidth = 0;
        for (const ControlEntry& entry : section.entries) {
            keyWidth = std::max(keyWidth, entry.keys.size());
        }
        for (const ControlEntry& entry : section.entries) {
            out += "  " + entry.keys + std::string(keyWidth - entry.keys.size() + 2, ' ') + entry.action + '\n';
        }
    }
    return out;
}

} // namespace bnote
