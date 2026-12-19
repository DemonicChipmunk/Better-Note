#include "bnote/storage/document_store.h"

#include <windows.h>

#include <algorithm>
#include <vector>

#include "bnote/storage/open_targets.h"

namespace bnote {

namespace {

std::wstring widen(const std::string& s) {
    if (s.empty()) return std::wstring();
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

std::string narrow(const std::wstring& w) {
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

// %LOCALAPPDATA%\bnote\<leaf>, or %LOCALAPPDATA%\bnote when leaf is null. Creates the
// folders that do not exist yet.
std::optional<std::string> storageFolder(const wchar_t* leaf) {
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (n == 0) return std::nullopt;
    std::vector<wchar_t> buf(n);
    DWORD got = GetEnvironmentVariableW(L"LOCALAPPDATA", buf.data(), n);
    if (got == 0 || got >= n) return std::nullopt;
    std::wstring dir(buf.data(), got);
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
    if (dir.empty()) return std::nullopt;

    std::vector<std::wstring> parts{L"\\bnote"};
    if (leaf) parts.push_back(std::wstring(L"\\") + leaf);
    for (const std::wstring& part : parts) {
        dir += part;
        if (!CreateDirectoryW(dir.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) return std::nullopt;
    }
    return narrow(dir);
}

}  // namespace

bool FileDocumentStore::exists(const std::string& path) const {
    DWORD a = GetFileAttributesW(widen(path).c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

bool FileDocumentStore::read(const std::string& path, std::string& bytes) const {
    HANDLE h = CreateFileW(widen(path).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                           OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::string out;
    char buf[65536];
    bool ok = true;
    for (;;) {
        DWORD got = 0;
        if (!ReadFile(h, buf, sizeof(buf), &got, nullptr)) { ok = false; break; }
        if (got == 0) break;
        out.append(buf, got);
    }
    CloseHandle(h);
    if (ok) bytes = std::move(out);
    return ok;
}

bool FileDocumentStore::remove(const std::string& path) {
    return DeleteFileW(widen(path).c_str()) != 0;
}

bool FileDocumentStore::write(const std::string& path, const std::string& bytes) {
    const std::wstring target = widen(path);
    const std::wstring tmp = target + L".tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    bool ok = true;
    std::size_t off = 0;
    while (off < bytes.size()) {
        DWORD chunk = static_cast<DWORD>(std::min<std::size_t>(bytes.size() - off, 1u << 20));
        DWORD wrote = 0;
        if (!WriteFile(h, bytes.data() + off, chunk, &wrote, nullptr) || wrote == 0) { ok = false; break; }
        off += wrote;
    }
    if (ok && !FlushFileBuffers(h)) ok = false;
    if (!CloseHandle(h)) ok = false;
    if (ok && !MoveFileExW(tmp.c_str(), target.c_str(), MOVEFILE_REPLACE_EXISTING)) ok = false;
    if (!ok) DeleteFileW(tmp.c_str());
    return ok;
}

std::optional<std::string> internalPathFor(const std::string& name) {
    const std::optional<std::string> folder = storageFolder(L"documents");
    if (!folder) return std::nullopt;
    return *folder + "\\" + name + ".bnote";
}

std::optional<std::string> recoveryPathFor(std::int64_t startedAt) {
    const std::optional<std::string> folder = storageFolder(L"recovery");
    if (!folder) return std::nullopt;
    return *folder + "\\unsaved-" + std::to_string(startedAt) + ".txt";
}

FileDocumentStore::~FileDocumentStore() {
    for (const auto& held : locks_) CloseHandle(static_cast<HANDLE>(held.second));
}

namespace {

// Lower case with backslashes, so the same file always gets the same lock.
std::string lockKey(const std::string& path) {
    std::string key = path;
    for (char& c : key) {
        if (c == '/') c = '\\';
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    return key;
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

}  // namespace

bool FileDocumentStore::tryLock(const std::string& path) {
    const std::string key = lockKey(path);
    if (locks_.count(key) != 0) return true;
    const std::optional<std::string> folder = storageFolder(L"locks");
    if (!folder) return false;
    // Opened with no sharing, so no other session can open the lock file while it is
    // held. Windows closes the handle when the process ends, even after a crash.
    const std::wstring file = widen(*folder + "\\" + hashName(key) + ".lock");
    HANDLE h = CreateFileW(file.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                           OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    locks_[key] = h;
    return true;
}

void FileDocumentStore::unlock(const std::string& path) {
    auto it = locks_.find(lockKey(path));
    if (it == locks_.end()) return;
    CloseHandle(static_cast<HANDLE>(it->second));
    locks_.erase(it);
}

std::vector<std::string> listRecoveryFiles() {
    std::vector<std::string> paths;
    const std::optional<std::string> folder = storageFolder(L"recovery");
    if (!folder) return paths;
    WIN32_FIND_DATAW found{};
    HANDLE h = FindFirstFileW(widen(*folder + "\\unsaved-*.txt").c_str(), &found);
    if (h == INVALID_HANDLE_VALUE) return paths;
    do {
        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            paths.push_back(*folder + "\\" + narrow(found.cFileName));
        }
    } while (FindNextFileW(h, &found));
    FindClose(h);
    // The names end in the start time, so reverse order is newest first.
    std::sort(paths.rbegin(), paths.rend());
    return paths;
}

std::vector<std::string> listFiles(const std::string& dir) {
    std::vector<std::string> paths;
    std::string base = dir;
    while (!base.empty() && (base.back() == '\\' || base.back() == '/')) base.pop_back();
    WIN32_FIND_DATAW found{};
    HANDLE h = FindFirstFileW(widen(base + "\\*").c_str(), &found);
    if (h == INVALID_HANDLE_VALUE) return paths;
    do {
        if (!(found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            paths.push_back(base + "\\" + narrow(found.cFileName));
        }
    } while (FindNextFileW(h, &found));
    FindClose(h);
    std::sort(paths.begin(), paths.end());
    return paths;
}

std::vector<std::string> listInternalDocuments() {
    std::vector<std::string> paths;
    const std::optional<std::string> folder = storageFolder(L"documents");
    if (!folder) return paths;
    for (const std::string& path : listFiles(*folder)) {
        if (isInternalPath(path)) paths.push_back(path);
    }
    return paths;
}

bool isDirectory(const std::string& path) {
    const DWORD attributes = GetFileAttributesW(widen(path).c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

std::string absolutePath(const std::string& path) {
    const std::wstring in = widen(path);
    const DWORD needed = GetFullPathNameW(in.c_str(), 0, nullptr, nullptr);
    if (needed == 0) return path;
    std::wstring out(needed, L'\0');
    const DWORD got = GetFullPathNameW(in.c_str(), needed, &out[0], nullptr);
    if (got == 0 || got >= needed) return path;
    out.resize(got);
    return narrow(out);
}

std::optional<std::string> recentFilesPath() {
    const std::optional<std::string> folder = storageFolder(nullptr);
    if (!folder) return std::nullopt;
    return *folder + "\\recent.txt";
}

std::optional<std::string> settingsFilePath() {
    const std::optional<std::string> folder = storageFolder(nullptr);
    if (!folder) return std::nullopt;
    return *folder + "\\settings.txt";
}

std::optional<std::string> storageRootPath() {
    return storageFolder(nullptr);
}

}  // namespace bnote
