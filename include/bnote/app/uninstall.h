#ifndef BNOTE_APP_UNINSTALL_H
#define BNOTE_APP_UNINSTALL_H

#include <string>

namespace bnote {

// True only when the typed answer is exactly "UNINstall". The mixed case is deliberate,
// so the confirmation cannot be given by accident.
bool isUninstallConfirmed(const std::string& answer);

// The full path of the running bnote.exe, or an empty string if it cannot be found.
std::string currentExecutablePath();

// Removes `exePath`. On Windows a running program cannot delete its own file, so a hidden
// helper process deletes it after this program exits; on Linux it is deleted at once.
// Returns an empty string on success, or the reason it could not be removed.
std::string deleteExecutableAfterExit(const std::string& exePath);

}  // namespace bnote

#endif  // BNOTE_APP_UNINSTALL_H
