#pragma once

#include <string>
#include <vector>

namespace bnote {

// One file the user can pick when opening a document.
struct OpenChoice {
    std::string label;  // what the picker shows
    std::string path;   // what gets opened
};

// True for a path whose file name ends in ".bnote" (any case): an internal document.
bool isInternalPath(const std::string& path);

// The file name without its folder, and without ".bnote" for internal documents.
std::string displayName(const std::string& path);

// A choice for `path`, labelled so internal and external files can be told apart.
OpenChoice choiceFor(const std::string& path);

// The files `target` names: internal documents by name, and recent external files by
// file name or full path. Case-insensitive, and each path appears once.
std::vector<OpenChoice> matchOpenTargets(const std::string& target,
                                         const std::vector<std::string>& internalPaths,
                                         const std::vector<std::string>& recentPaths);

}  // namespace bnote
