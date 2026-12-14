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

// Maps the second byte of a Windows extended key code to the ANSI sequence used on other
// platforms. Modified cursor keys use the xterm form "ESC [ 1 ; <mod> <letter>", where
// mod is 2 for Shift, 5 for Ctrl and 6 for Ctrl+Shift. Returns an empty string for keys
// the editor does not use.
std::string extendedKeySequence(wint_t code, bool shift, bool ctrl) {
    char letter = 0;
    switch (code) {
    case 'H': letter = 'A'; break; // up
    case 'P': letter = 'B'; break; // down
    case 'M': letter = 'C'; break; // right
    case 'K': letter = 'D'; break; // left
    case 'G': letter = 'H'; break; // home
    case 'O': letter = 'F'; break; // end
    case 0x73: letter = 'D'; ctrl = true; break; // Ctrl+Left
    case 0x74: letter = 'C'; ctrl = true; break; // Ctrl+Right
    case 0x3C: return "\x1b[12~";                // F2
    case 0x86: return "\x1b[24~";                // F12
    default:   return std::string();
    }
    const int modifier = (shift ? 1 : 0) + (ctrl ? 4 : 0) + 1; // xterm: 1 + bits (shift 1, ctrl 4)
    if (modifier == 1) {
        return std::string("\x1b[") + letter;
    }
    return "\x1b[1;" + std::to_string(modifier) + letter;
}

// Windows does not say whether Shift or Ctrl was held with a key, so ask the keyboard state.
bool shiftHeld() {
    return (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
}

bool ctrlHeld() {
    return (GetAsyncKeyState(VK_CONTROL) & 0x8000) != 0;
}

// The close handler set through Terminal::setCloseHandler. Windows calls the console
// control handler on its own thread, so this is set before the handler is registered.
std::function<void()> gCloseHandler;

BOOL WINAPI consoleControl(DWORD type) {
    switch (type) {
    case CTRL_CLOSE_EVENT:
    case CTRL_LOGOFF_EVENT:
    case CTRL_SHUTDOWN_EVENT:
    case CTRL_BREAK_EVENT:
        if (gCloseHandler) gCloseHandler();
        return TRUE;  // handled here; Windows still ends the process after close/logoff/shutdown
    default:
        return FALSE;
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
    HANDLE input = nullptr;
    DWORD originalInputMode = 0;
    bool inputModeSaved = false;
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
    // Without processed input, Ctrl+C arrives as a key (0x03) instead of stopping the
    // program, so the editor can copy the selection or ask before exiting.
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD inputMode = 0;
    if (input != INVALID_HANDLE_VALUE && GetConsoleMode(input, &inputMode)) {
        impl_->input = input;
        impl_->originalInputMode = inputMode;
        impl_->inputModeSaved = true;
        SetConsoleMode(input, inputMode & ~ENABLE_PROCESSED_INPUT);
    }
    // Output is UTF-8, so the console must decode it as such.
    impl_->originalOutputCodePage = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);

    write(kEnterAlternateScreen);
}

Terminal::~Terminal() {
    setCloseHandler(nullptr);
    write(kLeaveAlternateScreen);
    SetConsoleOutputCP(impl_->originalOutputCodePage);
    if (impl_->outputModeSaved) {
        SetConsoleMode(impl_->output, impl_->originalOutputMode);
    }
    if (impl_->inputModeSaved) {
        SetConsoleMode(impl_->input, impl_->originalInputMode);
    }
}

void Terminal::setCloseHandler(std::function<void()> onClose) {
    gCloseHandler = std::move(onClose);
    SetConsoleCtrlHandler(consoleControl, gCloseHandler ? TRUE : FALSE);
}

bool Terminal::copyToClipboard(const std::string& text) {
    // The clipboard takes UTF-16 text, so convert, then hand over a moveable global block.
    const int units = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (units < 0) {
        return false;
    }
    const std::size_t bytes = (static_cast<std::size_t>(units) + 1) * sizeof(wchar_t);
    HGLOBAL block = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (block == nullptr) {
        return false;
    }
    wchar_t* data = static_cast<wchar_t*>(GlobalLock(block));
    if (data == nullptr) {
        GlobalFree(block);
        return false;
    }
    if (units > 0) {
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), data, units);
    }
    data[units] = L'\0';
    GlobalUnlock(block);

    if (!OpenClipboard(nullptr)) {
        GlobalFree(block);
        return false;
    }
    EmptyClipboard();
    // On success the clipboard owns the block; on failure it is still ours to free.
    const bool ok = SetClipboardData(CF_UNICODETEXT, block) != nullptr;
    CloseClipboard();
    if (!ok) {
        GlobalFree(block);
    }
    return ok;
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
            const wint_t extended = _getwch();
            for (char byte : extendedKeySequence(extended, shiftHeld(), ctrlHeld())) {
                pending.push_back(byte);
            }
            continue;
        }

        if (key == '\t' && shiftHeld()) {
            // Shift+Tab arrives as a plain tab, so it is told apart by the Shift state.
            for (const char* p = "\x1b[Z"; *p != '\0'; ++p) {
                pending.push_back(*p);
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
