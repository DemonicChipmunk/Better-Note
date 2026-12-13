#include <gtest/gtest.h>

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

TEST(KeyDecoderTest, EscapeNotFollowedByBracketIsUnknownThenKeyIsReprocessed) {
    EXPECT_EQ(decodeAll("\x1bx"),
              (std::vector<KeyEvent>{{KeyType::Unknown, '\0'}, {KeyType::Char, 'x'}}));
}

TEST(KeyDecoderTest, UnsupportedControlCharacterIsUnknown) {
    EXPECT_EQ(decodeAll("\x01"), (std::vector<KeyEvent>{{KeyType::Unknown, '\0'}}));
}

TEST(KeyDecoderTest, UnsupportedCsiSequenceIsUnknownAndDecoderResets) {
    EXPECT_EQ(decodeAll("\x1b[3~x"),
              (std::vector<KeyEvent>{{KeyType::Unknown, '\0'}, {KeyType::Char, 'x'}}));
}
