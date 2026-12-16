#include "bnote/app/uninstall.h"

#include <windows.h>

#include <vector>

namespace bnote {

namespace {

std::string toUtf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

std::wstring toWide(const std::string& s) {
    if (s.empty()) return std::wstring();
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (n <= 0) return std::wstring();
    std::wstring w(static_cast<std::size_t>(n), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), &w[0], n);
    return w;
}

}  // namespace

bool isUninstallConfirmed(const std::string& answer) {
    return answer == "UNINstall";
}

std::string currentExecutablePath() {
    std::vector<wchar_t> buf(MAX_PATH);
    for (;;) {
        const DWORD got = GetModuleFileNameW(nullptr, buf.data(), static_cast<DWORD>(buf.size()));
        if (got == 0) return std::string();
        if (got < buf.size() - 1) return toUtf8(std::wstring(buf.data(), got));
        buf.resize(buf.size() * 2);  // the path was cut short; try again with more room
    }
}

std::string deleteExecutableAfterExit(const std::string& exePath) {
    // The helper's command runs after this process has exited. It tries the delete up to
    // 20 times, pausing about a second between tries while the file is still there.
    const std::string command =
        "cmd.exe /d /c \"for /l %i in (1,1,20) do @(del /f /q \"" + exePath +
        "\" 2>nul & if exist \"" + exePath + "\" ping -n 2 127.0.0.1 >nul)\"";
    std::wstring line = toWide(command);

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    const BOOL started = CreateProcessW(nullptr, &line[0], nullptr, nullptr, FALSE,
                                        CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process);
    if (!started) {
        return "could not start the removal helper (error " + std::to_string(GetLastError()) + ")";
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return std::string();
}

}  // namespace bnote
