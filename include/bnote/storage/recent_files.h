#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace bnote {

// How many recent files are remembered.
constexpr std::size_t kMaxRecentFiles = 20;

// One path per line; blank lines are ignored.
std::vector<std::string> parseRecentFiles(const std::string& text);
std::string serializeRecentFiles(const std::vector<std::string>& paths);

// Moves `path` to the front (newest first), adding it if needed and dropping the
// oldest entries past kMaxRecentFiles. Returns true if the list changed.
bool touchRecentFile(std::vector<std::string>& recents, const std::string& path);

// Removes `path` from the list. Returns true if it was there.
bool forgetRecentFile(std::vector<std::string>& recents, const std::string& path);

}  // namespace bnote
