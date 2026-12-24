#include "bnote/terminal/terminal.h"

#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <climits>
#include <cstring>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>

namespace bnote {

namespace {

constexpr const char* kEnterAlternateScreen = "\x1b[?1049h";
constexpr const char* kLeaveAlternateScreen = "\x1b[?1049l\x1b[?25h";
constexpr std::size_t kReadChunk = 256;
constexpr ScreenSize kFallbackSize{24, 80};

// SIGHUP and SIGTERM mean the terminal is closing. SIGPIPE is ignored so a write to a
// vanished terminal fails with an error instead of ending the process.
constexpr int kSignalsCount = 3;
constexpr int kSignals[kSignalsCount] = {SIGHUP, SIGTERM, SIGPIPE};

// Only one Terminal exists at a time, so this state is shared with the signal thread.
termios gOriginalTermios{};
bool gRawMode = false;  // true when gOriginalTermios holds a state to put back
int gSignalPipe[2] = {-1, -1};
std::mutex gHandlerMutex;
std::function<void()> gCloseHandler;

bool writeAll(const char* data, std::size_t size) {
    while (size > 0) {
        const ssize_t written = ::write(STDOUT_FILENO, data, size);
        if (written < 0 && errno == EINTR) continue;
        if (written <= 0) return false;
        data += written;
        size -= static_cast<std::size_t>(written);
    }
    return true;
}

// Puts the screen and keyboard back the way they were before bnote started.
void restoreConsole() {
    writeAll(kLeaveAlternateScreen, std::strlen(kLeaveAlternateScreen));
    if (gRawMode) {
        tcsetattr(STDIN_FILENO, TCSANOW, &gOriginalTermios);
        gRawMode = false;
    }
}

// Runs on its own thread. Each byte on the pipe is a signal number (0 stops the thread).
void watchSignals() {
    for (;;) {
        unsigned char signo = 0;
        const ssize_t got = ::read(gSignalPipe[0], &signo, 1);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0 || signo == 0) return;

        std::function<void()> handler;
        {
            std::lock_guard<std::mutex> lock(gHandlerMutex);
            handler = gCloseHandler;
        }
        if (handler) handler();

        // As on Windows, the process ends once the close handler has run. Restore the console
        // first, then let the default action for the signal end the process.
        restoreConsole();
        signal(signo, SIG_DFL);
        raise(signo);
    }
}

// Signal handler: only passes the signal number to the watcher thread (async-signal-safe).
void onSignal(int signo) {
    const int savedErrno = errno;
    const unsigned char byte = static_cast<unsigned char>(signo);
    (void)!::write(gSignalPipe[1], &byte, 1);
    errno = savedErrno;
}

// Standard base64, used to carry clipboard text inside an escape sequence.
std::string base64(const std::string& in) {
    static const char kDigits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    out.reserve((in.size() + 2) / 3 * 4);
    for (std::size_t i = 0; i < in.size(); i += 3) {
        const std::size_t n = std::min<std::size_t>(3, in.size() - i);
        unsigned value = 0;
        for (std::size_t j = 0; j < 3; ++j) {
            value = (value << 8) | (j < n ? static_cast<unsigned char>(in[i + j]) : 0u);
        }
        for (std::size_t j = 0; j < 4; ++j) {
            out += (j <= n) ? kDigits[(value >> (18 - 6 * j)) & 0x3F] : '=';
        }
    }
    return out;
}

} // namespace

struct Terminal::Impl {
    std::deque<char> pending;  // bytes read from the keyboard but not yet returned
    std::thread watcher;       // runs the close handler when a closing signal arrives
    struct sigaction savedActions[kSignalsCount]{};
};

Terminal::Terminal() : impl_(std::make_unique<Impl>()) {
    // Raw mode: keys reach the editor one byte at a time, unechoed. Ctrl+S and Ctrl+Q are
    // passed through (no IXON), Ctrl+C arrives as a key (no ISIG), and Enter is '\r'.
    if (tcgetattr(STDIN_FILENO, &gOriginalTermios) == 0) {
        termios raw = gOriginalTermios;
        raw.c_iflag &= ~(BRKINT | ICRNL | INLCR | IGNCR | INPCK | ISTRIP | IXON);
        raw.c_oflag &= ~OPOST;  // bytes go out unchanged, as the renderer already writes "\r\n"
        raw.c_cflag |= CS8;
        raw.c_lflag &= ~(ECHO | ICANON | IEXTEN | ISIG);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        gRawMode = tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0;
    }
    writeAll(kEnterAlternateScreen, std::strlen(kEnterAlternateScreen));

    // The close handler runs on a thread fed by a pipe, because a signal handler
    // cannot safely run arbitrary code.
    if (pipe(gSignalPipe) == 0) {
        for (int i = 0; i < kSignalsCount; ++i) {
            struct sigaction action{};
            action.sa_handler = kSignals[i] == SIGPIPE ? SIG_IGN : onSignal;
            sigemptyset(&action.sa_mask);
            sigaction(kSignals[i], &action, &impl_->savedActions[i]);
        }
        impl_->watcher = std::thread(watchSignals);
    }
}

Terminal::~Terminal() {
    setCloseHandler(nullptr);
    for (int i = 0; i < kSignalsCount; ++i) {
        sigaction(kSignals[i], &impl_->savedActions[i], nullptr);
    }
    if (impl_->watcher.joinable()) {
        const unsigned char stop = 0;
        (void)!::write(gSignalPipe[1], &stop, 1);
        impl_->watcher.join();
    }
    restoreConsole();
    if (gSignalPipe[0] >= 0) {
        ::close(gSignalPipe[0]);
        ::close(gSignalPipe[1]);
        gSignalPipe[0] = gSignalPipe[1] = -1;
    }
}

void Terminal::setCloseHandler(std::function<void()> onClose) {
    std::lock_guard<std::mutex> lock(gHandlerMutex);
    gCloseHandler = std::move(onClose);
}

bool Terminal::copyToClipboard(const std::string& text) {
    // OSC 52 asks the terminal emulator to store the text in the system clipboard. Terminals
    // without support ignore it and do not reply, so a true result means the request was sent.
    const std::string sequence = std::string("\x1b]52;c;") + base64(text) + "\x1b\\";
    return writeAll(sequence.data(), sequence.size());
}

std::optional<char> Terminal::readByte() {
    auto& pending = impl_->pending;
    if (pending.empty()) {
        char chunk[kReadChunk];
        ssize_t got = 0;
        do {
            got = ::read(STDIN_FILENO, chunk, sizeof(chunk));
        } while (got < 0 && errno == EINTR);
        if (got <= 0) return std::nullopt;  // input closed or failed
        pending.insert(pending.end(), chunk, chunk + got);
    }
    const char c = pending.front();
    pending.pop_front();
    return c;
}

bool Terminal::reportsHeldKeys() const { return false; }  // a terminal never says when a key is let go

HeldKey Terminal::heldWithLastByte() const { return HeldKey::None; }

bool Terminal::keyAvailable() const {
    if (!impl_->pending.empty()) return true;
    pollfd input{STDIN_FILENO, POLLIN, 0};
    return poll(&input, 1, 0) > 0;
}

std::string Terminal::currentDirectory() const {
    char buffer[PATH_MAX];
    if (getcwd(buffer, sizeof(buffer)) == nullptr) return "";
    std::string dir(buffer);
    // getcwd gives no trailing slash, except for the root folder "/", which already ends in one.
    if (dir.back() != '/') dir.push_back('/');
    return dir;
}

ScreenSize Terminal::size() const {
    winsize window{};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &window) != 0 || window.ws_row == 0 || window.ws_col == 0) {
        return kFallbackSize;
    }
    return {window.ws_row, window.ws_col};
}

void Terminal::write(const std::string& text) {
    writeAll(text.data(), text.size());
}

} // namespace bnote
