#ifndef BNOTE_APP_UNINSTALL_H
#define BNOTE_APP_UNINSTALL_H

#include <string>

namespace bnote {

// True only when the typed answer is exactly "UNINstall". The mixed case is deliberate,
// so the confirmation cannot be given by accident.
bool isUninstallConfirmed(const std::string& answer);

// The full path of the running bnote.exe, or an empty string if it cannot be found.
std::string currentExecutablePath();

// Starts a hidden process that deletes `exePath` after this program exits. A running
// executable cannot be deleted by its own process on Windows, so the helper retries for
// a short while. Returns an empty string once the helper has started, or the reason it
// could not start.
std::string deleteExecutableAfterExit(const std::string& exePath);

}  // namespace bnote

#endif  // BNOTE_APP_UNINSTALL_H
