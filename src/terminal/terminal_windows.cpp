#include "bnote/terminal/terminal.h"

#include <windows.h>

#include <cstdio>
#include <deque>

#include "bnote/terminal/console_keys.h"

namespace bnote {

namespace {

constexpr const char* kEnterAlternateScreen = "\x1b[?1049h";
constexpr const char* kLeaveAlternateScreen = "\x1b[?1049l\x1b[?25h";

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

} // namespace

struct Terminal::Impl {
    // A byte waiting to be returned by readByte(), with the key that was held when it was typed.
    struct PendingByte {
        char byte;
        HeldKey held;
    };
    std::deque<PendingByte> pending;
    HeldKey lastHeld = HeldKey::None;  // held when the byte readByte() returned last was typed
    ConsoleKeyTranslator translator;
    HANDLE output = nullptr;
    DWORD originalOutputMode = 0;
    bool outputModeSaved = false;
    HANDLE input = nullptr;   // CONIN$, opened here; null when there is no console to read
    DWORD originalInputMode = 0;
    UINT originalOutputCodePage = 0;

    // Moves every key record waiting in the console into `pending` without blocking.
    // Returns false if the console input cannot be read.
    bool pump();
};

bool Terminal::Impl::pump() {
    constexpr DWORD kBatch = 32;
    INPUT_RECORD records[kBatch];
    while (true) {
        DWORD waiting = 0;
        if (!GetNumberOfConsoleInputEvents(input, &waiting)) return false;
        if (waiting == 0) return true;
        DWORD got = 0;
        if (!ReadConsoleInputW(input, records, kBatch, &got)) return false;
        for (DWORD i = 0; i < got; ++i) {
            if (records[i].EventType == FOCUS_EVENT) {
                // A key let go while another window had the focus is never reported to this one.
                translator.reset();
                continue;
            }
            if (records[i].EventType != KEY_EVENT) continue;  // mouse and resize records
            const KEY_EVENT_RECORD& event = records[i].Event.KeyEvent;
            const DWORD state = event.dwControlKeyState;
            ConsoleKey key;
            key.down = event.bKeyDown != FALSE;
            key.virtualKey = event.wVirtualKeyCode;
            key.unit = event.uChar.UnicodeChar;
            key.shift = (state & SHIFT_PRESSED) != 0;
            key.ctrl = (state & (LEFT_CTRL_PRESSED | RIGHT_CTRL_PRESSED)) != 0;
            key.alt = (state & (LEFT_ALT_PRESSED | RIGHT_ALT_PRESSED)) != 0;
            key.repeat = event.wRepeatCount;
            const ConsoleKeyTranslator::Translated typed = translator.feed(key);
            for (char byte : typed.bytes) pending.push_back({byte, typed.held});
        }
    }
}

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
    // Keys are read as console key records, which say exactly which modifiers were held. CONIN$ is
    // the console keyboard even when standard input is redirected. Without processed input, Ctrl+C
    // arrives as a key (0x03) instead of stopping the program, so the editor can copy the selection
    // or ask before exiting. Without virtual terminal input the console sends key records, not
    // escape sequences.
    HANDLE input = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_EXISTING, 0, nullptr);
    DWORD inputMode = 0;
    if (input != INVALID_HANDLE_VALUE && GetConsoleMode(input, &inputMode)) {
        impl_->input = input;
        impl_->originalInputMode = inputMode;
        SetConsoleMode(input, inputMode & ~(ENABLE_PROCESSED_INPUT | ENABLE_VIRTUAL_TERMINAL_INPUT));
    } else if (input != INVALID_HANDLE_VALUE) {
        CloseHandle(input);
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
    if (impl_->input != nullptr) {
        SetConsoleMode(impl_->input, impl_->originalInputMode);
        CloseHandle(impl_->input);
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
    while (pending.empty()) {
        // Wait for the console to have input, then turn what arrived into bytes. Records that are
        // not keys the editor uses produce none, so this may go round again.
        if (impl_->input == nullptr || WaitForSingleObject(impl_->input, INFINITE) != WAIT_OBJECT_0 ||
            !impl_->pump()) {
            return std::nullopt;  // the console input is gone
        }
    }
    impl_->lastHeld = pending.front().held;
    const char c = pending.front().byte;
    pending.pop_front();
    return c;
}

bool Terminal::reportsHeldKeys() const { return true; }

HeldKey Terminal::heldWithLastByte() const { return impl_->lastHeld; }

bool Terminal::keyAvailable() const {
    if (!impl_->pending.empty()) return true;
    return impl_->input != nullptr && impl_->pump() && !impl_->pending.empty();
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
