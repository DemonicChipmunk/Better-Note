#include "bnote/terminal/terminal.h"

#include <windows.h>

#include <conio.h>
#include <cstdio>
#include <deque>

#include "bnote/text/utf8.h"

namespace bnote {

namespace {

constexpr const char* kEnterAlternateScreen = "\x1b[?1049h";
constexpr const char* kLeaveAlternateScreen = "\x1b[?1049l\x1b[?25h";

// Maps the second byte of a Windows extended key code to the ANSI sequence used on other platforms.
const char* arrowSequence(wint_t code) {
    switch (code) {
    case 'H': return "\x1b[A"; // up
    case 'P': return "\x1b[B"; // down
    case 'M': return "\x1b[C"; // right
    case 'K': return "\x1b[D"; // left
    case 0x86: return "\x1b[24~"; // F12
    default:  return nullptr;
    }
}

bool isHighSurrogate(wint_t unit) { return unit >= 0xD800 && unit <= 0xDBFF; }
bool isLowSurrogate(wint_t unit) { return unit >= 0xDC00 && unit <= 0xDFFF; }

} // namespace

struct Terminal::Impl {
    std::deque<char> pending; // UTF-8 bytes waiting to be returned by readByte()
    HANDLE output = nullptr;
    DWORD originalOutputMode = 0;
    bool outputModeSaved = false;
    UINT originalOutputCodePage = 0;
};

Terminal::Terminal() : impl_(std::make_unique<Impl>()) {
    // Let the console interpret ANSI escape sequences (cursor movement, clearing, colours).
    HANDLE output = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (output != INVALID_HANDLE_VALUE && GetConsoleMode(output, &mode)) {
        impl_->output = output;
        impl_->originalOutputMode = mode;
        impl_->outputModeSaved = true;
        SetConsoleMode(output, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING);
    }
    // Output is UTF-8, so the console must decode it as such.
    impl_->originalOutputCodePage = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);

    write(kEnterAlternateScreen);
}

Terminal::~Terminal() {
    write(kLeaveAlternateScreen);
    SetConsoleOutputCP(impl_->originalOutputCodePage);
    if (impl_->outputModeSaved) {
        SetConsoleMode(impl_->output, impl_->originalOutputMode);
    }
}

std::optional<char> Terminal::readByte() {
    auto& pending = impl_->pending;
    while (true) {
        if (!pending.empty()) {
            const char c = pending.front();
            pending.pop_front();
            return c;
        }

        // _getwch does not echo, does not wait for Enter, and returns UTF-16 code units.
        const wint_t key = _getwch();
        if (key == 0 || key == 0xE0) {
            // Extended key: the next unit identifies it. Unsupported keys are skipped.
            const char* sequence = arrowSequence(_getwch());
            if (sequence != nullptr) {
                for (const char* p = sequence; *p != '\0'; ++p) {
                    pending.push_back(*p);
                }
            }
            continue;
        }

        char32_t codePoint = key;
        if (isHighSurrogate(key)) {
            // A character outside the Basic Multilingual Plane arrives as two units.
            const wint_t low = _getwch();
            codePoint = isLowSurrogate(low)
                ? 0x10000 + ((key - 0xD800) << 10) + (low - 0xDC00)
                : 0xFFFD;
        } else if (isLowSurrogate(key)) {
            codePoint = 0xFFFD; // lone low surrogate: nothing sensible to show
        }

        for (char byte : encodeUtf8(codePoint)) {
            pending.push_back(byte);
        }
    }
}

bool Terminal::keyAvailable() const {
    return !impl_->pending.empty() || _kbhit() != 0;
}

std::string Terminal::currentDirectory() const {
    wchar_t buffer[MAX_PATH * 4];
    const DWORD length = GetCurrentDirectoryW(static_cast<DWORD>(sizeof(buffer) / sizeof(buffer[0])), buffer);
    if (length == 0 || length >= sizeof(buffer) / sizeof(buffer[0])) {
        return "";
    }
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, buffer, static_cast<int>(length), nullptr, 0, nullptr, nullptr);
    if (bytes <= 0) {
        return "";
    }
    std::string result(static_cast<std::size_t>(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, buffer, static_cast<int>(length), &result[0], bytes, nullptr, nullptr);
    while (!result.empty() && result.back() == '\\') {
        result.pop_back();
    }
    result.push_back('\\');
    return result;
}

ScreenSize Terminal::size() const {
    constexpr ScreenSize kFallback{24, 80};

    CONSOLE_SCREEN_BUFFER_INFO info{};
    if (impl_->output == nullptr || !GetConsoleScreenBufferInfo(impl_->output, &info)) {
        return kFallback;
    }
    // srWindow is the part of the console buffer currently shown, not the full scrollback.
    const auto cols = info.srWindow.Right - info.srWindow.Left + 1;
    const auto rows = info.srWindow.Bottom - info.srWindow.Top + 1;
    if (rows <= 0 || cols <= 0) {
        return kFallback;
    }
    return {static_cast<std::size_t>(rows), static_cast<std::size_t>(cols)};
}

void Terminal::write(const std::string& text) {
    if (impl_->output == nullptr) {
        std::fwrite(text.data(), 1, text.size(), stdout);
        std::fflush(stdout);
        return;
    }

    // WriteFile sends the bytes unchanged. The C runtime would rewrite "\n" as "\r\n" on top of ours.
    const char* data = text.data();
    DWORD remaining = static_cast<DWORD>(text.size());
    while (remaining > 0) {
        DWORD written = 0;
        if (!WriteFile(impl_->output, data, remaining, &written, nullptr) || written == 0) {
            break;
        }
        data += written;
        remaining -= written;
    }
}

} // namespace bnote
