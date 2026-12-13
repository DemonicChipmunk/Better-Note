#ifndef BNOTE_TERMINAL_TERMINAL_H
#define BNOTE_TERMINAL_TERMINAL_H

#include <memory>
#include <optional>
#include <string>

namespace bnote {

// Owns the console for the lifetime of the object: raw keyboard input,
// the alternate screen, and output. The previous console state is restored on destruction.
class Terminal {
public:
    Terminal();
    ~Terminal();

    Terminal(const Terminal&) = delete;
    Terminal& operator=(const Terminal&) = delete;

    // Blocks until a byte of input is available. Returns nullopt if input has ended.
    std::optional<char> readByte();

    void write(const std::string& text);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace bnote

#endif // BNOTE_TERMINAL_TERMINAL_H
