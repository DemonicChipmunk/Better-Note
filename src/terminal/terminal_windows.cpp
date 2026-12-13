#include "bnote/terminal/terminal.h"

#include <windows.h>

#include <conio.h>
#include <cstdio>
#include <deque>

namespace bnote {

namespace {

constexpr const char* kEnterAlternateScreen = "\x1b[?1049h";
constexpr const char* kLeaveAlternateScreen = "\x1b[?1049l\x1b[?25h";

// Maps the second byte of a Windows extended key code to the ANSI sequence used on other platforms.
const char* arrowSequence(int code) {
    switch (code) {
    case 'H': return "\x1b[A"; // up
    case 'P': return "\x1b[B"; // down
    case 'M': return "\x1b[C"; // right
    case 'K': return "\x1b[D"; // left
    default:  return nullptr;
    }
}

} // namespace

struct Terminal::Impl {
    std::deque<char> pending; // bytes produced by translating a key that is not a single byte
    HANDLE output = nullptr;
    DWORD originalOutputMode = 0;
    bool outputModeSaved = false;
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
    write(kEnterAlternateScreen);
}

Terminal::~Terminal() {
    write(kLeaveAlternateScreen);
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

        // _getch does not echo and does not wait for Enter.
        const int key = _getch();
        if (key == 0 || key == 0xE0) {
            // Extended key: the next byte identifies it. Unsupported keys are skipped.
            const char* sequence = arrowSequence(_getch());
            if (sequence != nullptr) {
                for (const char* p = sequence; *p != '\0'; ++p) {
                    pending.push_back(*p);
                }
            }
            continue;
        }
        return static_cast<char>(key);
    }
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
    std::fwrite(text.data(), 1, text.size(), stdout);
    std::fflush(stdout);
}

} // namespace bnote
