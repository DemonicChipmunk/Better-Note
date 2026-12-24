#include "bnote/input/key_decoder.h"

#include <string_view>

#include "bnote/input/key_bindings.h"

namespace bnote {

namespace {

constexpr char kEscape = '\x1b';
constexpr std::size_t kMaxCsiParams = 16;

KeyEvent decodeNormal(char c) {
    for (const auto& binding : bindings::kControlKeys) {
        if (binding.byte == c) {
            return KeyEvent{binding.key};
        }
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

// The key for "ESC [ <params> <terminator>", or Unknown when no binding matches.
KeyType lookupCsi(std::string_view params, char terminator) {
    for (const auto& binding : bindings::kCsiKeys) {
        if (binding.terminator == terminator && binding.params == params) {
            return binding.key;
        }
    }
    return KeyType::Unknown;
}

// The key for "ESC O <terminator>", or Unknown when no binding matches.
KeyType lookupSs3(char terminator) {
    for (const auto& binding : bindings::kSs3Keys) {
        if (binding.terminator == terminator) {
            return binding.key;
        }
    }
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
        if (c == 'O') {
            state_ = State::Ss3;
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
        if (csiOverflow_) return {KeyEvent{KeyType::Unknown}}; // too long to be a sequence we know
        return {KeyEvent{lookupCsi(csiParams_, c)}};

    case State::Ss3:
        // One byte finishes the sequence, whether or not it is bound, so a stray one is dropped
        // as Unknown rather than typed into the document.
        state_ = State::Normal;
        return {KeyEvent{lookupSs3(c)}};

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
