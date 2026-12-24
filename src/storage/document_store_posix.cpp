#include "bnote/storage/document_store.h"

#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <system_error>
#include <vector>

#include "bnote/storage/open_targets.h"

namespace bnote {

namespace {

namespace fs = std::filesystem;

// $XDG_DATA_HOME/bnote/<leaf>, or ~/.local/share/bnote when XDG_DATA_HOME is not set, or
// the root when leaf is null. Creates the folders that do not exist yet.
std::optional<std::string> storageFolder(const char* leaf) {
    std::string base;
    if (const char* xdg = std::getenv("XDG_DATA_HOME"); xdg != nullptr && *xdg != '\0') {
        base = xdg;
    } else if (const char* home = std::getenv("HOME"); home != nullptr && *home != '\0') {
        base = std::string(home) + "/.local/share";
    } else {
        return std::nullopt;
    }
    fs::path dir = fs::path(base) / "bnote";
    if (leaf) dir /= leaf;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) return std::nullopt;
    return dir.string();
}

bool endsWith(const std::string& text, const std::string& suffix) {
    return text.size() >= suffix.size() &&
           text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

// 64-bit FNV-1a as 16 hex digits, to name a lock file.
std::string hashName(const std::string& text) {
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : text) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    static const char digits[] = "0123456789abcdef";
    std::string out(16, '0');
    for (int i = 15; i >= 0; --i, hash >>= 4) out[static_cast<std::size_t>(i)] = digits[hash & 0xF];
    return out;
}

// A file descriptor stored in the void* handle slot of FileDocumentStore::locks_.
void* toHandle(int fd) { return reinterpret_cast<void*>(static_cast<std::intptr_t>(fd)); }
int fromHandle(void* handle) { return static_cast<int>(reinterpret_cast<std::intptr_t>(handle)); }

}  // namespace

FileDocumentStore::~FileDocumentStore() {
    for (const auto& held : locks_) ::close(fromHandle(held.second));
}

bool FileDocumentStore::exists(const std::string& path) const {
    std::error_code ec;
    const fs::file_status status = fs::status(path, ec);
    return !ec && fs::exists(status) && !fs::is_directory(status);
}

bool FileDocumentStore::read(const std::string& path, std::string& bytes) const {
    const int fd = ::open(path.c_str(), O_RDONLY);
    if (fd < 0) return false;
    std::string out;
    char buf[65536];
    bool ok = true;
    for (;;) {
        const ssize_t got = ::read(fd, buf, sizeof(buf));
        if (got < 0 && errno == EINTR) continue;
        if (got < 0) { ok = false; break; }  // includes reading a folder
        if (got == 0) break;
        out.append(buf, static_cast<std::size_t>(got));
    }
    ::close(fd);
    if (ok) bytes = std::move(out);
    return ok;
}

bool FileDocumentStore::remove(const std::string& path) {
    return ::unlink(path.c_str()) == 0;
}

bool FileDocumentStore::write(const std::string& path, const std::string& bytes) {
    // Write a temporary file, then rename it over the target, so a crash never leaves a
    // half-written document behind. Documents are private, so only the owner can read them.
    const std::string tmp = path + ".tmp";
    const int fd = ::open(tmp.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) return false;
    bool ok = true;
    std::size_t off = 0;
    while (off < bytes.size()) {
        const ssize_t wrote = ::write(fd, bytes.data() + off, bytes.size() - off);
        if (wrote < 0 && errno == EINTR) continue;
        if (wrote <= 0) { ok = false; break; }
        off += static_cast<std::size_t>(wrote);
    }
    if (ok && ::fsync(fd) != 0) ok = false;
    if (::close(fd) != 0) ok = false;
    if (ok && ::rename(tmp.c_str(), path.c_str()) != 0) ok = false;
    if (!ok) ::unlink(tmp.c_str());
    return ok;
}

std::optional<std::string> internalPathFor(const std::string& name) {
    const std::optional<std::string> folder = storageFolder("documents");
    if (!folder) return std::nullopt;
    return *folder + "/" + name + ".bnote";
}

std::optional<std::string> recoveryPathFor(std::int64_t startedAt) {
    const std::optional<std::string> folder = storageFolder("recovery");
    if (!folder) return std::nullopt;
    return *folder + "/unsaved-" + std::to_string(startedAt) + ".txt";
}

bool FileDocumentStore::tryLock(const std::string& path) {
    if (locks_.count(path) != 0) return true;
    const std::optional<std::string> folder = storageFolder("locks");
    if (!folder) return false;
    const std::string file = *folder + "/" + hashName(path) + ".lock";
    const int fd = ::open(file.c_str(), O_RDWR | O_CREAT, 0600);
    if (fd < 0) return false;
    // An exclusive flock on the open file. The kernel releases it when the process exits,
    // even after a crash, so a stale lock cannot be left behind.
    if (::flock(fd, LOCK_EX | LOCK_NB) != 0) {
        ::close(fd);
        return false;
    }
    locks_[path] = toHandle(fd);
    return true;
}

void FileDocumentStore::unlock(const std::string& path) {
    auto it = locks_.find(path);
    if (it == locks_.end()) return;
    ::close(fromHandle(it->second));  // closing the descriptor releases the flock
    locks_.erase(it);
}

std::vector<std::string> listFiles(const std::string& dir) {
    std::vector<std::string> paths;
    std::error_code ec;
    fs::directory_iterator it(dir, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        if (!it->is_directory(ec)) paths.push_back(it->path().string());
    }
    std::sort(paths.begin(), paths.end());
    return paths;
}

std::vector<std::string> listRecoveryFiles() {
    std::vector<std::string> paths;
    const std::optional<std::string> folder = storageFolder("recovery");
    if (!folder) return paths;
    for (const std::string& path : listFiles(*folder)) {
        const std::string name = fs::path(path).filename().string();
        if (name.rfind("unsaved-", 0) == 0 && endsWith(name, ".txt")) paths.push_back(path);
    }
    // The names end in the start time, so reverse order is newest first.
    std::sort(paths.rbegin(), paths.rend());
    return paths;
}

std::vector<std::string> listInternalDocuments() {
    std::vector<std::string> paths;
    const std::optional<std::string> folder = storageFolder("documents");
    if (!folder) return paths;
    for (const std::string& path : listFiles(*folder)) {
        if (isInternalPath(path)) paths.push_back(path);
    }
    return paths;
}

bool isDirectory(const std::string& path) {
    std::error_code ec;
    return fs::is_directory(path, ec);
}

std::string absolutePath(const std::string& path) {
    std::error_code ec;
    const fs::path full = fs::absolute(path, ec);
    if (ec) return path;
    return full.lexically_normal().string();
}

std::optional<std::string> recentFilesPath() {
    const std::optional<std::string> folder = storageFolder(nullptr);
    if (!folder) return std::nullopt;
    return *folder + "/recent.txt";
}

std::optional<std::string> settingsFilePath() {
    const std::optional<std::string> folder = storageFolder(nullptr);
    if (!folder) return std::nullopt;
    return *folder + "/settings.txt";
}

std::optional<std::string> storageRootPath() {
    return storageFolder(nullptr);
}

}  // namespace bnote
