#ifndef BNOTE_TERMINAL_TERMINAL_H
#define BNOTE_TERMINAL_TERMINAL_H

#include <memory>
#include <cstddef>
#include <functional>
#include <optional>
#include <string>

#include "bnote/input/key_event.h"

namespace bnote {

struct ScreenSize {
    std::size_t rows;
    std::size_t cols;
};

// Owns the console for the lifetime of the object: raw keyboard input,
// the alternate screen, and output. The previous console state is restored on destruction.
// Windows consoles (terminal_windows.cpp) and POSIX terminals (terminal_posix.cpp) are
// both supported; the rest of the program only sees this interface.
class Terminal {
public:
    Terminal();
    ~Terminal();

    Terminal(const Terminal&) = delete;
    Terminal& operator=(const Terminal&) = delete;

    // Blocks until a byte of input is available. Returns nullopt if input has ended.
    std::optional<char> readByte();

    // True when the terminal tells which of F3 and F4 is held down while other keys are pressed,
    // which it can only do where it is given key releases (Windows consoles). Elsewhere it is false
    // and heldWithLastByte() is always HeldKey::None.
    bool reportsHeldKeys() const;
    // The key that was held down when the key behind the byte last returned by readByte() was pressed.
    HeldKey heldWithLastByte() const;

    // True if a key press is waiting, so readByte() would not block.
    bool keyAvailable() const;

    // Current working directory as UTF-8, with exactly one trailing path separator
    // ('\' on Windows, '/' on Linux).
    std::string currentDirectory() const;

    // Puts UTF-8 text on the system clipboard. Returns false if that failed. On POSIX
    // terminals this uses the OSC 52 escape sequence, which only some terminal emulators
    // support; the others ignore it, and the call still reports success.
    bool copyToClipboard(const std::string& text);

    // Runs `onClose` when the console window is closed, the user logs off or shuts
    // down, or Ctrl+Break is pressed. It runs on another thread, and the process ends
    // shortly after it returns, so it cannot wait for the user. Pass nullptr to remove it.
    void setCloseHandler(std::function<void()> onClose);

    // Size of the visible window, in character cells.
    ScreenSize size() const;

    void write(const std::string& text);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace bnote

#endif // BNOTE_TERMINAL_TERMINAL_H
