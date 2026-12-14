#include <gtest/gtest.h>

#include <string>
#include <string_view>
#include <vector>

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
