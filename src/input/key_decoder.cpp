#include "bnote/input/key_decoder.h"

namespace bnote {

namespace {

constexpr char kEscape = '\x1b';
constexpr char kCtrlQ = '\x11';
constexpr char kCtrlW = '\x17';
constexpr std::size_t kMaxCsiParams = 16;
constexpr char kCtrlS = '\x13';
constexpr char kCtrlR = '\x12';
constexpr char kCtrlC = '\x03';
constexpr char kCtrlF = '\x06';
constexpr char kBackspace = '\x08';
constexpr char kDelete = '\x7f';
constexpr char kTab = '\t';

KeyEvent decodeNormal(char c) {
    if (c == '\r' || c == '\n') {
        return KeyEvent{KeyType::Enter};
    }
    if (c == kBackspace || c == kDelete) {
        return KeyEvent{KeyType::Backspace};
    }
    if (c == kTab) {
        return KeyEvent{KeyType::Tab};
    }
    if (c == kCtrlQ) {
        return KeyEvent{KeyType::Quit};
    }
    if (c == kCtrlS) {
        return KeyEvent{KeyType::Save};
    }
    if (c == kCtrlR) {
        return KeyEvent{KeyType::History};
    }
    if (c == kCtrlC) {
        return KeyEvent{KeyType::Copy};
    }
    if (c == kCtrlF) {
        return KeyEvent{KeyType::Find};
    }
    if (c == kCtrlW) {
        return KeyEvent{KeyType::ToggleWrap};
    }
    if (c >= ' ' && c <= '~') {
        return KeyEvent{KeyType::Char, static_cast<char32_t>(c)};
    }
    return KeyEvent{KeyType::Unknown};
}

bool isCsiParameterByte(char c) {
    return (c >= '0' && c <= '9') || c == ';';
}

bool isContinuationByte(unsigned char c) {
    return (c & 0xC0) == 0x80;
}

// A cursor key. The parameter says which modifiers were held: none is plain, "1;2" is
// Shift, "1;5" is Ctrl and "1;6" is Ctrl+Shift.
KeyType navigationKey(const std::string& params, bool overflow, KeyType plain, KeyType shifted,
                      KeyType ctrl, KeyType ctrlShifted) {
    if (overflow) return KeyType::Unknown;
    if (params.empty()) return plain;
    if (params == "1;2") return shifted;
    if (params == "1;5") return ctrl;
    if (params == "1;6") return ctrlShifted;
    return KeyType::Unknown;
}

} // namespace

std::vector<KeyEvent> KeyDecoder::feed(char c) {
    const auto byte = static_cast<unsigned char>(c);

    switch (state_) {
    case State::Normal:
        if (c == kEscape) {
            state_ = State::Escape;
            return {};
        }
        if (byte >= 0x80) {
            return startUtf8(byte);
        }
        return {decodeNormal(c)};

    case State::Escape:
        if (c == '[') {
            state_ = State::Csi;
            csiParams_.clear();
            csiOverflow_ = false;
            return {};
        }
        // A lone escape followed by something else: report it, then handle the byte normally.
        state_ = State::Normal;
        {
            std::vector<KeyEvent> events{KeyEvent{KeyType::Escape}};
            const auto rest = feed(c);
            events.insert(events.end(), rest.begin(), rest.end());
            return events;
        }

    case State::Csi:
        if (isCsiParameterByte(c)) {
            if (csiParams_.size() < kMaxCsiParams) {
                csiParams_.push_back(c);
            } else {
                csiOverflow_ = true; // too long to be a sequence we understand
            }
            return {};
        }
        state_ = State::Normal;
        switch (c) {
        case '~':
            if (csiOverflow_) return {KeyEvent{KeyType::Unknown}};
            if (csiParams_ == "12") return {KeyEvent{KeyType::Save}};         // F2
            if (csiParams_ == "24") return {KeyEvent{KeyType::SaveExternal}}; // F12
            return {KeyEvent{KeyType::Unknown}};
        case 'A':
            return {KeyEvent{navigationKey(csiParams_, csiOverflow_, KeyType::Up, KeyType::ShiftUp,
                                           KeyType::Unknown, KeyType::Unknown)}};
        case 'B':
            return {KeyEvent{navigationKey(csiParams_, csiOverflow_, KeyType::Down, KeyType::ShiftDown,
                                           KeyType::Unknown, KeyType::Unknown)}};
        case 'C':
            return {KeyEvent{navigationKey(csiParams_, csiOverflow_, KeyType::Right, KeyType::ShiftRight,
                                           KeyType::WordRight, KeyType::ShiftWordRight)}};
        case 'D':
            return {KeyEvent{navigationKey(csiParams_, csiOverflow_, KeyType::Left, KeyType::ShiftLeft,
                                           KeyType::WordLeft, KeyType::ShiftWordLeft)}};
        case 'H':
            return {KeyEvent{navigationKey(csiParams_, csiOverflow_, KeyType::Home, KeyType::ShiftHome,
                                           KeyType::Unknown, KeyType::Unknown)}};
        case 'F':
            return {KeyEvent{navigationKey(csiParams_, csiOverflow_, KeyType::End, KeyType::ShiftEnd,
                                           KeyType::Unknown, KeyType::Unknown)}};
        case 'Z': // Shift+Tab
            return {KeyEvent{csiOverflow_ || !csiParams_.empty() ? KeyType::Unknown : KeyType::BackTab}};
        default:  return {KeyEvent{KeyType::Unknown}};
        }

    case State::Utf8:
        if (isContinuationByte(byte)) {
            utf8Value_ = (utf8Value_ << 6) | (byte & 0x3F);
            if (--utf8Remaining_ > 0) {
                return {};
            }
            state_ = State::Normal;
            if (utf8Value_ < utf8Minimum_ || utf8Value_ > 0x10FFFF ||
                (utf8Value_ >= 0xD800 && utf8Value_ <= 0xDFFF)) {
                return {KeyEvent{KeyType::Unknown}}; // overlong, out of range, or a surrogate
            }
            return {KeyEvent{KeyType::Char, utf8Value_}};
        }
        // The sequence was cut short by a non-continuation byte: report it, then handle that byte.
        state_ = State::Normal;
        {
            std::vector<KeyEvent> events{KeyEvent{KeyType::Unknown}};
            const auto rest = feed(c);
            events.insert(events.end(), rest.begin(), rest.end());
            return events;
        }
    }
    return {};
}

std::vector<KeyEvent> KeyDecoder::flush() {
    if (state_ == State::Escape) {
        state_ = State::Normal;
        return {KeyEvent{KeyType::Escape}};
    }
    return {};
}

std::vector<KeyEvent> KeyDecoder::startUtf8(unsigned char lead) {
    if (lead >= 0xC2 && lead <= 0xDF) {
        utf8Value_ = lead & 0x1F;
        utf8Remaining_ = 1;
        utf8Minimum_ = 0x80;
    } else if (lead >= 0xE0 && lead <= 0xEF) {
        utf8Value_ = lead & 0x0F;
        utf8Remaining_ = 2;
        utf8Minimum_ = 0x800;
    } else if (lead >= 0xF0 && lead <= 0xF4) {
        utf8Value_ = lead & 0x07;
        utf8Remaining_ = 3;
        utf8Minimum_ = 0x10000;
    } else {
        return {KeyEvent{KeyType::Unknown}}; // stray continuation byte or invalid lead byte
    }
    state_ = State::Utf8;
    return {};
}

} // namespace bnote
