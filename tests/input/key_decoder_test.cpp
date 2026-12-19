#include <gtest/gtest.h>

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "bnote/input/key_bindings.h"
#include "bnote/input/key_decoder.h"

namespace {

using bnote::KeyDecoder;
using bnote::KeyEvent;
using bnote::KeyType;

std::vector<KeyEvent> decodeAll(std::string_view bytes) {
    KeyDecoder decoder;
    std::vector<KeyEvent> events;
    for (char c : bytes) {
        for (const auto& event : decoder.feed(c)) {
            events.push_back(event);
        }
    }
    return events;
}

// Renders bytes readably for failure messages, e.g. "<ESC>[1;2A".
std::string describe(std::string_view bytes) {
    static const char* const kHex = "0123456789abcdef";
    std::string out;
    for (char c : bytes) {
        const auto byte = static_cast<unsigned char>(c);
        if (c == '\x1b') {
            out += "<ESC>";
        } else if (byte >= ' ' && byte <= '~') {
            out += c;
        } else {
            out += "\\x";
            out += kHex[byte >> 4];
            out += kHex[byte & 0x0F];
        }
    }
    return out;
}

// One row of a binding table: the bytes a terminal sends and the single event they decode to.
struct Case {
    std::string_view bytes;
    KeyEvent expected;
};

// Checks that `bytes` decodes to exactly `expected`, and that fed one byte at a time the
// decoder stays silent until the final byte (so a sequence split across reads is safe).
void expectDecodesTo(std::string_view bytes, KeyEvent expected) {
    SCOPED_TRACE(describe(bytes));
    ASSERT_FALSE(bytes.empty());

    EXPECT_EQ(decodeAll(bytes), std::vector<KeyEvent>{expected});

    KeyDecoder decoder;
    for (std::size_t i = 0; i + 1 < bytes.size(); ++i) {
        EXPECT_TRUE(decoder.feed(bytes[i]).empty()) << "event emitted early at byte " << i;
    }
    EXPECT_EQ(decoder.feed(bytes.back()), std::vector<KeyEvent>{expected});

    // The decoder must be back in its initial state afterwards.
    EXPECT_EQ(decoder.feed('a'), (std::vector<KeyEvent>{{KeyType::Char, U'a'}}));
}

void expectAll(const std::vector<Case>& cases) {
    for (const auto& c : cases) {
        expectDecodesTo(c.bytes, c.expected);
    }
}

std::string csi(std::string_view params, char final) {
    return "\x1b[" + std::string(params) + final;
}

std::string ss3(char final) {
    return std::string("\x1b") + 'O' + final;
}

} // namespace

TEST(KeyDecoderTest, PrintableCharacterBecomesCharEvent) {
    EXPECT_EQ(decodeAll("a"), (std::vector<KeyEvent>{{KeyType::Char, 'a'}}));
    EXPECT_EQ(decodeAll(" "), (std::vector<KeyEvent>{{KeyType::Char, ' '}}));
    EXPECT_EQ(decodeAll("~"), (std::vector<KeyEvent>{{KeyType::Char, '~'}}));
}

TEST(KeyDecoderTest, CarriageReturnAndLineFeedBecomeEnter) {
    EXPECT_EQ(decodeAll("\r"), (std::vector<KeyEvent>{{KeyType::Enter, '\0'}}));
    EXPECT_EQ(decodeAll("\n"), (std::vector<KeyEvent>{{KeyType::Enter, '\0'}}));
}

TEST(KeyDecoderTest, BackspaceAndDeleteBecomeBackspace) {
    EXPECT_EQ(decodeAll("\x7f"), (std::vector<KeyEvent>{{KeyType::Backspace, '\0'}}));
    EXPECT_EQ(decodeAll("\x08"), (std::vector<KeyEvent>{{KeyType::Backspace, '\0'}}));
}

TEST(KeyDecoderTest, ArrowSequencesBecomeArrowEvents) {
    EXPECT_EQ(decodeAll("\x1b[A"), (std::vector<KeyEvent>{{KeyType::Up, '\0'}}));
    EXPECT_EQ(decodeAll("\x1b[B"), (std::vector<KeyEvent>{{KeyType::Down, '\0'}}));
    EXPECT_EQ(decodeAll("\x1b[C"), (std::vector<KeyEvent>{{KeyType::Right, '\0'}}));
    EXPECT_EQ(decodeAll("\x1b[D"), (std::vector<KeyEvent>{{KeyType::Left, '\0'}}));
}

TEST(KeyDecoderTest, ArrowSequenceSplitAcrossFeedsIsDecodedOnceComplete) {
    KeyDecoder decoder;

    EXPECT_TRUE(decoder.feed('\x1b').empty());
    EXPECT_TRUE(decoder.feed('[').empty());

    const auto events = decoder.feed('D');
    EXPECT_EQ(events, (std::vector<KeyEvent>{{KeyType::Left, '\0'}}));
}

TEST(KeyDecoderTest, ArrowFollowedByTypingYieldsBothEvents) {
    EXPECT_EQ(decodeAll("\x1b[Ax"),
              (std::vector<KeyEvent>{{KeyType::Up, '\0'}, {KeyType::Char, 'x'}}));
}

TEST(KeyDecoderTest, CtrlQBecomesQuit) {
    EXPECT_EQ(decodeAll("\x11"), (std::vector<KeyEvent>{{KeyType::Quit, '\0'}}));
}

TEST(KeyDecoderTest, EscapeNotFollowedByBracketIsEscapeThenKeyIsReprocessed) {
    EXPECT_EQ(decodeAll("\x1bx"),
              (std::vector<KeyEvent>{{KeyType::Escape, '\0'}, {KeyType::Char, 'x'}}));
}

TEST(KeyDecoderTest, CtrlSDecodesToSave) {
    KeyDecoder decoder;
    EXPECT_EQ(decoder.feed('\x13'), std::vector<KeyEvent>{KeyEvent{KeyType::Save}});
}

TEST(KeyDecoderTest, CtrlRDecodesToHistory) {
    KeyDecoder decoder;
    EXPECT_EQ(decoder.feed('\x12'), std::vector<KeyEvent>{KeyEvent{KeyType::History}});
}

TEST(KeyDecoderTest, HomeAndEndDecode) {
    EXPECT_EQ(decodeAll("\x1b[H"), std::vector<KeyEvent>{KeyEvent{KeyType::Home}});
    EXPECT_EQ(decodeAll("\x1b[F"), std::vector<KeyEvent>{KeyEvent{KeyType::End}});
    EXPECT_EQ(decodeAll("\x1b[1;2H"), std::vector<KeyEvent>{KeyEvent{KeyType::ShiftHome}});
    EXPECT_EQ(decodeAll("\x1b[1;2F"), std::vector<KeyEvent>{KeyEvent{KeyType::ShiftEnd}});
}

TEST(KeyDecoderTest, CtrlArrowsMoveByWord) {
    EXPECT_EQ(decodeAll("\x1b[1;5C"), std::vector<KeyEvent>{KeyEvent{KeyType::WordRight}});
    EXPECT_EQ(decodeAll("\x1b[1;5D"), std::vector<KeyEvent>{KeyEvent{KeyType::WordLeft}});
    EXPECT_EQ(decodeAll("\x1b[1;6C"), std::vector<KeyEvent>{KeyEvent{KeyType::ShiftWordRight}});
    EXPECT_EQ(decodeAll("\x1b[1;6D"), std::vector<KeyEvent>{KeyEvent{KeyType::ShiftWordLeft}});
}

TEST(KeyDecoderTest, TabAndShiftTabDecode) {
    EXPECT_EQ(decodeAll("\t"), std::vector<KeyEvent>{KeyEvent{KeyType::Tab}});
    EXPECT_EQ(decodeAll("\x1b[Z"), std::vector<KeyEvent>{KeyEvent{KeyType::BackTab}});
}

TEST(KeyDecoderTest, F2DecodesToSave) {
    EXPECT_EQ(decodeAll("\x1b[12~"), std::vector<KeyEvent>{KeyEvent{KeyType::Save}});
}

TEST(KeyDecoderTest, F3DecodesToJumpNext) {
    EXPECT_EQ(decodeAll("\x1b[13~"), std::vector<KeyEvent>{KeyEvent{KeyType::JumpNext}});
}

TEST(KeyDecoderTest, ShiftF3DecodesToJumpPrevious) {
    EXPECT_EQ(decodeAll("\x1b[13;2~"), std::vector<KeyEvent>{KeyEvent{KeyType::JumpPrevious}});
}

TEST(KeyDecoderTest, ShiftF3InTheXtermStyleDecodesToJumpPrevious) {
    EXPECT_EQ(decodeAll("\x1b[1;2R"), std::vector<KeyEvent>{KeyEvent{KeyType::JumpPrevious}});
}

TEST(KeyDecoderTest, F4DecodesToHighlight) {
    EXPECT_EQ(decodeAll("\x1b[14~"), std::vector<KeyEvent>{KeyEvent{KeyType::Highlight}});
}

TEST(KeyDecoderTest, F12DecodesToSaveExternal) {
    EXPECT_EQ(decodeAll("\x1b[24~"), std::vector<KeyEvent>{KeyEvent{KeyType::SaveExternal}});
}

TEST(KeyDecoderTest, LoneEscapeIsEscapeAfterFlush) {
    KeyDecoder decoder;
    EXPECT_TRUE(decoder.feed('\x1b').empty());
    EXPECT_EQ(decoder.flush(), std::vector<KeyEvent>{KeyEvent{KeyType::Escape}});
    EXPECT_TRUE(decoder.flush().empty());
}

TEST(KeyDecoderTest, EscapeThenCharYieldsEscapeAndChar) {
    KeyDecoder decoder;
    EXPECT_TRUE(decoder.feed('\x1b').empty());
    EXPECT_EQ(decoder.feed('x'),
              (std::vector<KeyEvent>{{KeyType::Escape, '\0'}, {KeyType::Char, 'x'}}));
}

TEST(KeyDecoderTest, FlushDoesNothingMidCsiSequence) {
    KeyDecoder decoder;
    decoder.feed('\x1b');
    decoder.feed('[');
    EXPECT_TRUE(decoder.flush().empty());
    EXPECT_EQ(decoder.feed('A'), std::vector<KeyEvent>{KeyEvent{KeyType::Up}});
}

TEST(KeyDecoderTest, OverlongCsiParameterIsUnknownAndDecoderRecovers) {
    const std::string input = "\x1b[" + std::string(100, '2') + "~a";
    EXPECT_EQ(decodeAll(input),
              (std::vector<KeyEvent>{{KeyType::Unknown, '\0'}, {KeyType::Char, 'a'}}));
}

TEST(KeyDecoderTest, TildeWithOtherParameterIsUnknown) {
    EXPECT_EQ(decodeAll("\x1b[5~"), std::vector<KeyEvent>{KeyEvent{KeyType::Unknown}});
}

TEST(KeyDecoderTest, UnsupportedControlCharacterIsUnknown) {
    EXPECT_EQ(decodeAll("\x01"), (std::vector<KeyEvent>{{KeyType::Unknown, '\0'}}));
}

TEST(KeyDecoderTest, TwoByteUtf8BecomesSingleCharEvent) {
    EXPECT_EQ(decodeAll("\xC3\xA9"), (std::vector<KeyEvent>{{KeyType::Char, U'é'}}));
}

TEST(KeyDecoderTest, ThreeByteUtf8BecomesSingleCharEvent) {
    EXPECT_EQ(decodeAll("\xE4\xB8\xAD"), (std::vector<KeyEvent>{{KeyType::Char, U'中'}}));
}

TEST(KeyDecoderTest, FourByteUtf8BecomesSingleCharEvent) {
    EXPECT_EQ(decodeAll("\xF0\x9F\x98\x80"),
              (std::vector<KeyEvent>{{KeyType::Char, U'\U0001F600'}}));
}

TEST(KeyDecoderTest, Utf8SequenceSplitAcrossFeedsIsDecodedOnceComplete) {
    KeyDecoder decoder;

    EXPECT_TRUE(decoder.feed('\xE4').empty());
    EXPECT_TRUE(decoder.feed('\xB8').empty());
    EXPECT_EQ(decoder.feed('\xAD'), (std::vector<KeyEvent>{{KeyType::Char, U'中'}}));
}

TEST(KeyDecoderTest, StrayContinuationByteIsUnknown) {
    EXPECT_EQ(decodeAll("\x80"), (std::vector<KeyEvent>{{KeyType::Unknown, '\0'}}));
}

TEST(KeyDecoderTest, TruncatedUtf8SequenceIsUnknownThenNextByteIsReprocessed) {
    EXPECT_EQ(decodeAll("\xE4x"),
              (std::vector<KeyEvent>{{KeyType::Unknown, '\0'}, {KeyType::Char, 'x'}}));
}

TEST(KeyDecoderTest, OverlongUtf8EncodingIsUnknown) {
    EXPECT_EQ(decodeAll("\xE0\x80\x80"), (std::vector<KeyEvent>{{KeyType::Unknown, '\0'}}));
}

TEST(KeyDecoderTest, EncodedSurrogateIsUnknown) {
    EXPECT_EQ(decodeAll("\xED\xA0\x80"), (std::vector<KeyEvent>{{KeyType::Unknown, '\0'}}));
}

TEST(KeyDecoderTest, CtrlWTogglesWrap) {
    EXPECT_EQ(decodeAll("\x17"), (std::vector<KeyEvent>{{KeyType::ToggleWrap, '\0'}}));
}

TEST(KeyDecoderTest, UnsupportedCsiSequenceIsUnknownAndDecoderResets) {
    EXPECT_EQ(decodeAll("\x1b[3~x"),
              (std::vector<KeyEvent>{{KeyType::Unknown, '\0'}, {KeyType::Char, 'x'}}));
}

TEST(KeyDecoderTest, CtrlCDecodesToCopy) {
    EXPECT_EQ(decodeAll("\x03"), (std::vector<KeyEvent>{{KeyType::Copy, '\0'}}));
}

TEST(KeyDecoderTest, ShiftedArrowKeysDecodeToSelectionKeys) {
    EXPECT_EQ(decodeAll("\x1b[1;2A\x1b[1;2D"),
              (std::vector<KeyEvent>{{KeyType::ShiftUp, '\0'}, {KeyType::ShiftLeft, '\0'}}));
}

TEST(KeyDecoderTest, CtrlFDecodesToFind) {
    EXPECT_EQ(decodeAll("\x06"), (std::vector<KeyEvent>{{KeyType::Find, '\0'}}));
}

// ---------------------------------------------------------------------------------------------
// Binding tables. To cover a new shortcut, add one row to the matching table here.
// ---------------------------------------------------------------------------------------------

TEST(KeyDecoderBindingsTest, ControlKeysDecode) {
    expectAll({
        {"\r", KeyEvent{KeyType::Enter}},
        {"\n", KeyEvent{KeyType::Enter}},
        {"\x08", KeyEvent{KeyType::Backspace}},
        {"\x7f", KeyEvent{KeyType::Backspace}},
        {"\t", KeyEvent{KeyType::Tab}},
        {"\x11", KeyEvent{KeyType::Quit}},        // Ctrl+Q
        {"\x13", KeyEvent{KeyType::Save}},        // Ctrl+S
        {"\x12", KeyEvent{KeyType::History}},     // Ctrl+R
        {"\x03", KeyEvent{KeyType::Copy}},        // Ctrl+C
        {"\x06", KeyEvent{KeyType::Find}},        // Ctrl+F
        {"\x17", KeyEvent{KeyType::ToggleWrap}},  // Ctrl+W
    });
}

TEST(KeyDecoderBindingsTest, EveryPrintableAsciiByteIsAChar) {
    for (int byte = ' '; byte <= '~'; ++byte) {
        SCOPED_TRACE(byte);
        EXPECT_EQ(decodeAll(std::string(1, static_cast<char>(byte))),
                  (std::vector<KeyEvent>{{KeyType::Char, static_cast<char32_t>(byte)}}));
    }
}

TEST(KeyDecoderBindingsTest, EveryUnboundControlByteIsUnknown) {
    const std::string bound = std::string("\x08\x7f\t\r\n\x11\x13\x12\x03\x06\x17") + '\x1b';
    for (int byte = 0; byte < ' '; ++byte) {
        if (bound.find(static_cast<char>(byte)) != std::string::npos) continue;
        SCOPED_TRACE(byte);
        EXPECT_EQ(decodeAll(std::string(1, static_cast<char>(byte))),
                  (std::vector<KeyEvent>{{KeyType::Unknown, U'\0'}}));
    }
}

TEST(KeyDecoderBindingsTest, CsiCursorKeysAcrossTheModifierMatrix) {
    struct Row {
        char final;
        KeyType plain, shift, ctrl, ctrlShift;
    };
    const Row rows[] = {
        {'A', KeyType::Up,    KeyType::ShiftUp,    KeyType::Unknown,   KeyType::Unknown},
        {'B', KeyType::Down,  KeyType::ShiftDown,  KeyType::Unknown,   KeyType::Unknown},
        {'C', KeyType::Right, KeyType::ShiftRight, KeyType::WordRight, KeyType::ShiftWordRight},
        {'D', KeyType::Left,  KeyType::ShiftLeft,  KeyType::WordLeft,  KeyType::ShiftWordLeft},
        {'H', KeyType::Home,  KeyType::ShiftHome,  KeyType::Unknown,   KeyType::Unknown},
        {'F', KeyType::End,   KeyType::ShiftEnd,   KeyType::Unknown,   KeyType::Unknown},
    };
    for (const auto& row : rows) {
        expectDecodesTo(csi("", row.final), KeyEvent{row.plain});
        expectDecodesTo(csi("1;2", row.final), KeyEvent{row.shift});
        expectDecodesTo(csi("1;5", row.final), KeyEvent{row.ctrl});
        expectDecodesTo(csi("1;6", row.final), KeyEvent{row.ctrlShift});
    }
}

TEST(KeyDecoderBindingsTest, CsiCursorKeysWithUnboundParametersAreUnknown) {
    for (char final : {'A', 'B', 'C', 'D', 'H', 'F'}) {
        for (const char* params : {"1", "2", "5", "1;1", "1;3", "1;4", "1;7", "1;2;3", ";", "1;"}) {
            expectDecodesTo(csi(params, final), KeyEvent{KeyType::Unknown});
        }
    }
}

TEST(KeyDecoderBindingsTest, CsiBackTabAndFunctionKeys) {
    expectAll({
        {"\x1b[Z", KeyEvent{KeyType::BackTab}},
        {"\x1b[12~", KeyEvent{KeyType::Save}},          // F2
        {"\x1b[13~", KeyEvent{KeyType::JumpNext}},      // F3
        {"\x1b[13;2~", KeyEvent{KeyType::JumpPrevious}}, // Shift+F3
        {"\x1b[1;2R", KeyEvent{KeyType::JumpPrevious}},  // Shift+F3, xterm style
        {"\x1b[14~", KeyEvent{KeyType::Highlight}},     // F4
        {"\x1b[24~", KeyEvent{KeyType::SaveExternal}},  // F12
    });
}

TEST(KeyDecoderBindingsTest, CsiBackTabAndTildeWithUnboundParametersAreUnknown) {
    for (const char* params : {"1;2", "1", "2"}) {
        expectDecodesTo(csi(params, 'Z'), KeyEvent{KeyType::Unknown});
    }
    for (const char* params : {"", "1", "2", "3", "5", "6", "11", "120", "124", "1;2", "12;2", "14;2", "13;3", "13;5", "13;6", "13;1", "13;2;3"}) {
        expectDecodesTo(csi(params, '~'), KeyEvent{KeyType::Unknown});
    }
}

TEST(KeyDecoderBindingsTest, CsiUnboundFinalIsUnknownAndDecoderRecovers) {
    for (char final : {'x', 'm', 'a', 'z', '@', '`', '}'}) {
        expectDecodesTo(csi("", final), KeyEvent{KeyType::Unknown});
        expectDecodesTo(csi("1;2", final), KeyEvent{KeyType::Unknown});
    }
}

TEST(KeyDecoderBindingsTest, ABareCsiRIsAScreenReportNotAKey) {
    // "ESC [ R" with no parameters is not F3: it must not trigger a jump. Terminals also send
    // "ESC [ <row> ; <col> R" to report the cursor position.
    expectDecodesTo(csi("", 'R'), KeyEvent{KeyType::Unknown});
    expectDecodesTo(csi("24;80", 'R'), KeyEvent{KeyType::Unknown});
    expectDecodesTo(csi("1;1", 'R'), KeyEvent{KeyType::Unknown});
    expectDecodesTo(csi("1;3", 'R'), KeyEvent{KeyType::Unknown});
    expectDecodesTo(csi("1", 'R'), KeyEvent{KeyType::Unknown});
}

TEST(KeyDecoderBindingsTest, CsiParametersJustAtAndOverTheCapAreUnknown) {
    // 16 parameter bytes is the cap; none of the bound sequences is anywhere near that long.
    for (std::size_t length : {std::size_t{16}, std::size_t{17}, std::size_t{100}}) {
        for (char final : {'A', 'C', 'H', 'Z', '~'}) {
            expectDecodesTo(csi(std::string(length, '2'), final), KeyEvent{KeyType::Unknown});
        }
    }
}

// ---------------------------------------------------------------------------------------------
// SS3 ("ESC O <final>"): what xterm-style terminals send for cursor keys in application mode
// and for F1-F4 in any mode.
// ---------------------------------------------------------------------------------------------

TEST(KeyDecoderSs3Test, SupportedKeysDecode) {
    expectAll({
        {"\x1bOA", KeyEvent{KeyType::Up}},
        {"\x1bOB", KeyEvent{KeyType::Down}},
        {"\x1bOC", KeyEvent{KeyType::Right}},
        {"\x1bOD", KeyEvent{KeyType::Left}},
        {"\x1bOH", KeyEvent{KeyType::Home}},
        {"\x1bOF", KeyEvent{KeyType::End}},
        {"\x1bOQ", KeyEvent{KeyType::Save}},       // F2
        {"\x1bOR", KeyEvent{KeyType::JumpNext}},   // F3
        {"\x1bOS", KeyEvent{KeyType::Highlight}},  // F4
    });
}

TEST(KeyDecoderSs3Test, CursorKeysMatchTheirCsiForms) {
    for (char final : {'A', 'B', 'C', 'D', 'H', 'F'}) {
        SCOPED_TRACE(final);
        const auto viaSs3 = decodeAll(ss3(final));
        ASSERT_EQ(viaSs3.size(), 1u);
        EXPECT_NE(viaSs3[0].type, KeyType::Unknown);
        EXPECT_EQ(viaSs3, decodeAll(csi("", final)));
    }
}

TEST(KeyDecoderSs3Test, F2MatchesItsCsiForm) {
    EXPECT_EQ(decodeAll("\x1bOQ"), decodeAll("\x1b[12~"));
}

TEST(KeyDecoderSs3Test, F3MatchesItsCsiForm) {
    EXPECT_EQ(decodeAll("\x1bOR"), decodeAll("\x1b[13~"));
}

TEST(KeyDecoderSs3Test, F4MatchesItsCsiForm) {
    EXPECT_EQ(decodeAll("\x1bOS"), decodeAll("\x1b[14~"));
}

TEST(KeyDecoderSs3Test, UnboundFinalIsUnknownAndDecoderRecovers) {
    // F1 and the keypad keys are not bound; they must not leak text into the document.
    for (char final : {'P', 'M', 'j', 'z', 'O', '[', '1', '2', ';', ' ', '~'}) {
        expectDecodesTo(ss3(final), KeyEvent{KeyType::Unknown});
    }
}

TEST(KeyDecoderSs3Test, ModifiedSs3FormsAreUnknownNotText) {
    // "ESC O 2 A" (an old xterm Shift+Up form) is not supported, but it must not type "2A".
    EXPECT_EQ(decodeAll("\x1bO" "2A"),
              (std::vector<KeyEvent>{{KeyType::Unknown, U'\0'}, {KeyType::Char, U'A'}}));
}

TEST(KeyDecoderSs3Test, HighBitFinalByteIsUnknownNotUtf8) {
    EXPECT_EQ(decodeAll("\x1bO\xC3x"),
              (std::vector<KeyEvent>{{KeyType::Unknown, U'\0'}, {KeyType::Char, U'x'}}));
}

TEST(KeyDecoderSs3Test, SequenceSplitAcrossFeedsIsDecodedOnceComplete) {
    KeyDecoder decoder;
    EXPECT_TRUE(decoder.feed('\x1b').empty());
    EXPECT_TRUE(decoder.feed('O').empty());
    EXPECT_EQ(decoder.feed('A'), std::vector<KeyEvent>{KeyEvent{KeyType::Up}});
}

TEST(KeyDecoderSs3Test, FlushDoesNothingMidSequence) {
    KeyDecoder decoder;
    decoder.feed('\x1b');
    decoder.feed('O');
    EXPECT_TRUE(decoder.flush().empty());
    EXPECT_EQ(decoder.feed('A'), std::vector<KeyEvent>{KeyEvent{KeyType::Up}});
}

TEST(KeyDecoderSs3Test, FlushStillReportsALoneEscape) {
    KeyDecoder decoder;
    decoder.feed('\x1b');
    EXPECT_EQ(decoder.flush(), std::vector<KeyEvent>{KeyEvent{KeyType::Escape}});
}

TEST(KeyDecoderSs3Test, SequencesCombineWithOtherInput) {
    EXPECT_EQ(decodeAll("\x1bOA" "x"),
              (std::vector<KeyEvent>{{KeyType::Up, U'\0'}, {KeyType::Char, U'x'}}));
    EXPECT_EQ(decodeAll("x\x1bOHy"),
              (std::vector<KeyEvent>{{KeyType::Char, U'x'}, {KeyType::Home, U'\0'},
                                     {KeyType::Char, U'y'}}));
    EXPECT_EQ(decodeAll("\x1bOA\x1bOB"),
              (std::vector<KeyEvent>{{KeyType::Up, U'\0'}, {KeyType::Down, U'\0'}}));
    EXPECT_EQ(decodeAll("\x1bOA\x1b[B\x1bOC"),
              (std::vector<KeyEvent>{{KeyType::Up, U'\0'}, {KeyType::Down, U'\0'},
                                     {KeyType::Right, U'\0'}}));
    EXPECT_EQ(decodeAll("\x1bOA\xC3\xA9"),
              (std::vector<KeyEvent>{{KeyType::Up, U'\0'}, {KeyType::Char, U'\u00e9'}}));
}

TEST(KeyDecoderSs3Test, EscapeBeforeSs3IsReportedThenSequenceDecodes) {
    EXPECT_EQ(decodeAll("\x1b\x1bOA"),
              (std::vector<KeyEvent>{{KeyType::Escape, U'\0'}, {KeyType::Up, U'\0'}}));
}

TEST(KeyDecoderSs3Test, EscapeInsideSs3IsConsumedAsUnknown) {
    // Mirrors an unbound CSI final: the sequence is dropped as a unit, then input continues.
    EXPECT_EQ(decodeAll("\x1bO\x1b[A"),
              (std::vector<KeyEvent>{{KeyType::Unknown, U'\0'}, {KeyType::Char, U'['},
                                     {KeyType::Char, U'A'}}));
}

TEST(KeyDecoderSs3Test, CapitalOWithoutEscapeIsStillText) {
    EXPECT_EQ(decodeAll("OA"),
              (std::vector<KeyEvent>{{KeyType::Char, U'O'}, {KeyType::Char, U'A'}}));
}

TEST(KeyDecoderSs3Test, EverySecondByteAfterEscOEndsTheSequenceAndDecoderRecovers) {
    for (int value = 0; value < 256; ++value) {
        SCOPED_TRACE(value);
        KeyDecoder decoder;
        decoder.feed('\x1b');
        decoder.feed('O');
        const auto events = decoder.feed(static_cast<char>(value));
        ASSERT_EQ(events.size(), 1u);  // always exactly one event: a known key or Unknown
        EXPECT_EQ(decoder.feed('a'), (std::vector<KeyEvent>{{KeyType::Char, U'a'}}));
    }
}

TEST(KeyDecoderSs3Test, EveryByteAfterEscBracketEitherContinuesOrEndsTheSequence) {
    for (int value = 0; value < 256; ++value) {
        SCOPED_TRACE(value);
        const char c = static_cast<char>(value);
        KeyDecoder decoder;
        decoder.feed('\x1b');
        decoder.feed('[');
        const auto events = decoder.feed(c);
        if ((c >= '0' && c <= '9') || c == ';') {
            EXPECT_TRUE(events.empty());                               // a parameter byte
            EXPECT_EQ(decoder.feed('a').size(), 1u);                   // 'a' terminates it
        } else {
            EXPECT_EQ(events.size(), 1u);
        }
        EXPECT_EQ(decoder.feed('a'), (std::vector<KeyEvent>{{KeyType::Char, U'a'}}));
    }
}

TEST(KeyDecoderSs3Test, RandomByteStreamNeverBreaksTheDecoder) {
    // A fixed-seed stream biased towards escape-sequence bytes, so partial and malformed
    // sequences of every kind get exercised.
    const std::string alphabet = std::string("\x1b\x1b[O;0123456789ABCDFHQZ~xz\r\t \x7f\x03\x01") +
                                 "\xC3\xA9\x80\xE4\xB8\xAD\xF0\xFF";
    std::uint32_t state = 12345;
    const auto next = [&state]() {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    };

    KeyDecoder decoder;
    for (int i = 0; i < 200000; ++i) {
        const char c = alphabet[next() % alphabet.size()];
        for (const auto& event : decoder.feed(c)) {
            if (event.type == KeyType::Char) {
                EXPECT_LE(event.ch, 0x10FFFFu);
                EXPECT_FALSE(event.ch >= 0xD800 && event.ch <= 0xDFFF);
            }
        }
        if (next() % 50 == 0) decoder.flush();
    }

    // Whatever state the stream left behind, a couple of plain letters must bring it back.
    decoder.feed('a');
    decoder.feed('a');
    EXPECT_EQ(decoder.feed('a'), (std::vector<KeyEvent>{{KeyType::Char, U'a'}}));
}

// ---------------------------------------------------------------------------------------------
// Integrity of the real tables in key_bindings.h. These run over every row, so a shortcut added
// later is checked automatically: it must be unique, well-formed and actually decode.
// ---------------------------------------------------------------------------------------------

namespace {

bool isParameterByte(char c) {
    return (c >= '0' && c <= '9') || c == ';';
}

} // namespace

TEST(KeyBindingsTest, ControlBindingsAreUniqueAndWellFormed) {
    const auto& table = bnote::bindings::kControlKeys;
    for (std::size_t i = 0; i < table.size(); ++i) {
        SCOPED_TRACE(describe(std::string(1, table[i].byte)));
        EXPECT_TRUE(table[i].byte < ' ' || table[i].byte == '\x7f');  // not printable text
        EXPECT_NE(table[i].byte, '\x1b');                            // ESC starts sequences
        EXPECT_NE(table[i].key, KeyType::Char);
        EXPECT_NE(table[i].key, KeyType::Unknown);
        for (std::size_t j = i + 1; j < table.size(); ++j) {
            EXPECT_NE(table[i].byte, table[j].byte);
        }
        expectDecodesTo(std::string(1, table[i].byte), KeyEvent{table[i].key});
    }
}

TEST(KeyBindingsTest, CsiBindingsAreUniqueAndWellFormed) {
    const auto& table = bnote::bindings::kCsiKeys;
    for (std::size_t i = 0; i < table.size(); ++i) {
        const auto& row = table[i];
        SCOPED_TRACE(describe(csi(row.params, row.terminator)));
        EXPECT_GE(row.terminator, '@');  // a CSI final byte is 0x40-0x7E
        EXPECT_LE(row.terminator, '~');
        EXPECT_FALSE(isParameterByte(row.terminator));
        EXPECT_LE(row.params.size(), 16u);  // the decoder's parameter cap
        for (char c : row.params) {
            EXPECT_TRUE(isParameterByte(c));
        }
        EXPECT_NE(row.key, KeyType::Char);
        EXPECT_NE(row.key, KeyType::Unknown);
        for (std::size_t j = i + 1; j < table.size(); ++j) {
            EXPECT_FALSE(row.terminator == table[j].terminator && row.params == table[j].params);
        }
        expectDecodesTo(csi(row.params, row.terminator), KeyEvent{row.key});
    }
}

TEST(KeyBindingsTest, Ss3BindingsAreUniqueAndWellFormed) {
    const auto& table = bnote::bindings::kSs3Keys;
    for (std::size_t i = 0; i < table.size(); ++i) {
        const auto& row = table[i];
        SCOPED_TRACE(describe(ss3(row.terminator)));
        EXPECT_TRUE(row.terminator > ' ' && row.terminator <= '~');
        EXPECT_NE(row.key, KeyType::Char);
        EXPECT_NE(row.key, KeyType::Unknown);
        for (std::size_t j = i + 1; j < table.size(); ++j) {
            EXPECT_NE(row.terminator, table[j].terminator);
        }
        expectDecodesTo(ss3(row.terminator), KeyEvent{row.key});
    }
}

TEST(KeyBindingsTest, EveryUnboundSs3TerminatorIsUnknown) {
    // The complement of the table check above: nothing outside the table decodes to a key.
    for (int value = 0; value < 256; ++value) {
        const char c = static_cast<char>(value);
        bool bound = false;
        for (const auto& row : bnote::bindings::kSs3Keys) {
            bound = bound || row.terminator == c;
        }
        if (bound) continue;
        SCOPED_TRACE(value);
        EXPECT_EQ(decodeAll(ss3(c)), std::vector<KeyEvent>{KeyEvent{KeyType::Unknown}});
    }
}

TEST(KeyBindingsTest, SameKeyArrivingBothWaysDecodesIdentically) {
    // Every key reachable through SS3 must also be reachable through CSI, so the two never
    // disagree about what a key means.
    for (const auto& row : bnote::bindings::kSs3Keys) {
        SCOPED_TRACE(row.terminator);
        bool inCsi = false;
        for (const auto& csiRow : bnote::bindings::kCsiKeys) {
            inCsi = inCsi || csiRow.key == row.key;
        }
        EXPECT_TRUE(inCsi);
    }
}

TEST(KeyEventTest, WhichKeyWasHeldIsPartOfWhatMakesEventsEqual) {
    using bnote::HeldKey;
    const KeyEvent plain{KeyType::Char, U'r'};
    EXPECT_EQ(plain, (KeyEvent{KeyType::Char, U'r', HeldKey::None}));
    EXPECT_NE(plain, (KeyEvent{KeyType::Char, U'r', HeldKey::Highlight}));
    EXPECT_NE((KeyEvent{KeyType::Char, U'r', HeldKey::Jump}), (KeyEvent{KeyType::Char, U'r', HeldKey::Highlight}));
}

