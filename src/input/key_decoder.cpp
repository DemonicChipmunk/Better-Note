#include "bnote/input/key_decoder.h"

namespace bnote {

namespace {

constexpr char kEscape = '\x1b';
constexpr char kCtrlQ = '\x11';
constexpr char kBackspace = '\x08';
constexpr char kDelete = '\x7f';

KeyEvent decodeNormal(char c) {
    if (c == '\r' || c == '\n') {
        return KeyEvent{KeyType::Enter};
    }
    if (c == kBackspace || c == kDelete) {
        return KeyEvent{KeyType::Backspace};
    }
    if (c == kCtrlQ) {
        return KeyEvent{KeyType::Quit};
    }
    if (c >= ' ' && c <= '~') {
        return KeyEvent{KeyType::Char, c};
    }
    return KeyEvent{KeyType::Unknown};
}

bool isCsiParameterByte(char c) {
    return (c >= '0' && c <= '9') || c == ';';
}

} // namespace

std::vector<KeyEvent> KeyDecoder::feed(char c) {
    switch (state_) {
    case State::Normal:
        if (c == kEscape) {
            state_ = State::Escape;
            return {};
        }
        return {decodeNormal(c)};

    case State::Escape:
        if (c == '[') {
            state_ = State::Csi;
            return {};
        }
        // A lone escape followed by something else: report it, then handle the byte normally.
        state_ = State::Normal;
        {
            std::vector<KeyEvent> events{KeyEvent{KeyType::Unknown}};
            const auto rest = feed(c);
            events.insert(events.end(), rest.begin(), rest.end());
            return events;
        }

    case State::Csi:
        if (isCsiParameterByte(c)) {
            return {};
        }
        state_ = State::Normal;
        switch (c) {
        case 'A': return {KeyEvent{KeyType::Up}};
        case 'B': return {KeyEvent{KeyType::Down}};
        case 'C': return {KeyEvent{KeyType::Right}};
        case 'D': return {KeyEvent{KeyType::Left}};
        default:  return {KeyEvent{KeyType::Unknown}};
        }
    }
    return {};
}

} // namespace bnote
