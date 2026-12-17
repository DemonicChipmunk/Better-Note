#include "bnote/app/uninstall.h"

#include <unistd.h>

#include <cerrno>
#include <cstring>
#include <vector>

namespace bnote {

std::string currentExecutablePath() {
    // Linux exposes the running program's file as a symbolic link.
    std::vector<char> buf(4096);
    for (;;) {
        const ssize_t got = readlink("/proc/self/exe", buf.data(), buf.size());
        if (got < 0) return std::string();
        if (static_cast<std::size_t>(got) < buf.size()) return std::string(buf.data(), static_cast<std::size_t>(got));
        buf.resize(buf.size() * 2);  // the path was cut short; try again with more room
    }
}

std::string deleteExecutableAfterExit(const std::string& exePath) {
    // Unlike Windows, Linux lets a running program's file be removed, so there is no need
    // to wait for this process to exit.
    if (unlink(exePath.c_str()) != 0) return std::strerror(errno);
    return std::string();
}

}  // namespace bnote
