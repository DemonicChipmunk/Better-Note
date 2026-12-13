#include "bnote/storage/document_store.h"

#include <windows.h>

#include <algorithm>
#include <vector>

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

// %LOCALAPPDATA%\bnote\<leaf>; creates the folders that do not exist yet.
std::optional<std::string> storageFolder(const wchar_t* leaf) {
    DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (n == 0) return std::nullopt;
    std::vector<wchar_t> buf(n);
    DWORD got = GetEnvironmentVariableW(L"LOCALAPPDATA", buf.data(), n);
    if (got == 0 || got >= n) return std::nullopt;
    std::wstring dir(buf.data(), got);
    while (!dir.empty() && (dir.back() == L'\\' || dir.back() == L'/')) dir.pop_back();
    if (dir.empty()) return std::nullopt;

    const std::wstring parts[] = {L"\\bnote", std::wstring(L"\\") + leaf};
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

}  // namespace bnote
