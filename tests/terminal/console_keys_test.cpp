#include <gtest/gtest.h>

#include <set>
#include <string>
#include <vector>

#include "bnote/input/key_bindings.h"
#include "bnote/input/key_decoder.h"
#include "bnote/terminal/console_keys.h"

namespace {

using bnote::ConsoleKey;
using bnote::ConsoleKeyTranslator;
using bnote::HeldKey;
using bnote::KeyDecoder;
using bnote::KeyEvent;
using bnote::KeyType;

// Windows virtual-key codes for the keys the editor uses.
constexpr unsigned kVkBack = 0x08;
constexpr unsigned kVkTab = 0x09;
constexpr unsigned kVkReturn = 0x0D;
constexpr unsigned kVkShift = 0x10;
constexpr unsigned kVkEnd = 0x23;
constexpr unsigned kVkHome = 0x24;
constexpr unsigned kVkLeft = 0x25;
constexpr unsigned kVkUp = 0x26;
constexpr unsigned kVkRight = 0x27;
constexpr unsigned kVkDown = 0x28;
constexpr unsigned kVkF1 = 0x70;
constexpr unsigned kVkF2 = 0x71;
constexpr unsigned kVkF3 = 0x72;
constexpr unsigned kVkF4 = 0x73;
constexpr unsigned kVkF12 = 0x7B;
constexpr unsigned kVkLetterA = 0x41;
constexpr unsigned kVkPacket = 0xE7;  // Unicode text that does not come from one key

enum Mod { kNone = 0, kShift = 1, kCtrl = 2, kAlt = 4 };

ConsoleKey press(unsigned virtualKey, char16_t unit = 0, int mods = kNone, unsigned repeat = 1) {
    ConsoleKey key;
    key.down = true;
    key.virtualKey = virtualKey;
    key.unit = unit;
    key.shift = (mods & kShift) != 0;
    key.ctrl = (mods & kCtrl) != 0;
    key.alt = (mods & kAlt) != 0;
    key.repeat = repeat;
    return key;
}

ConsoleKey release(unsigned virtualKey, char16_t unit = 0) {
    ConsoleKey key = press(virtualKey, unit);
    key.down = false;
    return key;
}

std::string translate(const ConsoleKey& key) {
    ConsoleKeyTranslator translator;
    return translator.feed(key).bytes;
}

std::vector<KeyEvent> decode(const std::string& bytes) {
    KeyDecoder decoder;
    std::vector<KeyEvent> events;
    for (char c : bytes) {
        for (const KeyEvent& event : decoder.feed(c)) events.push_back(event);
    }
    return events;
}

TEST(ConsoleKeysTest, CursorKeysAreTheAnsiSequences) {
    EXPECT_EQ(translate(press(kVkUp)), "\x1b[A");
    EXPECT_EQ(translate(press(kVkDown)), "\x1b[B");
    EXPECT_EQ(translate(press(kVkRight)), "\x1b[C");
    EXPECT_EQ(translate(press(kVkLeft)), "\x1b[D");
    EXPECT_EQ(translate(press(kVkHome)), "\x1b[H");
    EXPECT_EQ(translate(press(kVkEnd)), "\x1b[F");
}

TEST(ConsoleKeysTest, ModifiedCursorKeysUseTheXtermModifierNumber) {
    EXPECT_EQ(translate(press(kVkUp, 0, kShift)), "\x1b[1;2A");
    EXPECT_EQ(translate(press(kVkLeft, 0, kCtrl)), "\x1b[1;5D");
    EXPECT_EQ(translate(press(kVkRight, 0, kShift | kCtrl)), "\x1b[1;6C");
    EXPECT_EQ(translate(press(kVkHome, 0, kShift)), "\x1b[1;2H");
    EXPECT_EQ(translate(press(kVkEnd, 0, kShift)), "\x1b[1;2F");
}

TEST(ConsoleKeysTest, FunctionKeysAreTheAnsiSequences) {
    EXPECT_EQ(translate(press(kVkF2)), "\x1b[12~");
    EXPECT_EQ(translate(press(kVkF3)), "\x1b[13~");
    EXPECT_EQ(translate(press(kVkF3, 0, kShift)), "\x1b[13;2~");
    EXPECT_EQ(translate(press(kVkF4)), "\x1b[14~");
    EXPECT_EQ(translate(press(kVkF12)), "\x1b[24~");
}

TEST(ConsoleKeysTest, FunctionKeysWithOtherModifiersAreIgnored) {
    EXPECT_EQ(translate(press(kVkF2, 0, kShift)), "");
    EXPECT_EQ(translate(press(kVkF3, 0, kCtrl)), "");
    EXPECT_EQ(translate(press(kVkF4, 0, kShift)), "");
    EXPECT_EQ(translate(press(kVkF4, 0, kCtrl)), "");
    EXPECT_EQ(translate(press(kVkF12, 0, kCtrl)), "");
}

TEST(ConsoleKeysTest, KeysTheEditorDoesNotUseAreIgnored) {
    EXPECT_EQ(translate(press(kVkF1)), "");
    EXPECT_EQ(translate(press(kVkShift)), "");  // a modifier on its own
    EXPECT_EQ(translate(press(0xFF)), "");
}

TEST(ConsoleKeysTest, ReleasingAKeyProducesNothing) {
    EXPECT_EQ(translate(release(kVkUp)), "");
    EXPECT_EQ(translate(release(kVkF3)), "");
    EXPECT_EQ(translate(release(kVkF4)), "");
    EXPECT_EQ(translate(release(kVkLetterA, u'a')), "");
}

TEST(ConsoleKeysTest, CharactersAreUtf8) {
    EXPECT_EQ(translate(press(kVkLetterA, u'a')), "a");
    EXPECT_EQ(translate(press(kVkPacket, 0x00E9)), "\xC3\xA9");      // e with acute
    EXPECT_EQ(translate(press(kVkPacket, 0x20AC)), "\xE2\x82\xAC");  // euro sign
}

TEST(ConsoleKeysTest, ControlCharactersPassThrough) {
    EXPECT_EQ(translate(press(kVkReturn, u'\r')), "\r");
    EXPECT_EQ(translate(press(kVkBack, 0x08)), "\x08");
    EXPECT_EQ(translate(press(kVkTab, u'\t')), "\t");
    EXPECT_EQ(translate(press(0x53, 0x13, kCtrl)), "\x13");  // Ctrl+S
}

TEST(ConsoleKeysTest, ShiftTabIsBackTab) {
    EXPECT_EQ(translate(press(kVkTab, u'\t', kShift)), "\x1b[Z");
}

TEST(ConsoleKeysTest, AltWithoutCtrlIsIgnored) {
    EXPECT_EQ(translate(press(kVkLetterA, u'a', kAlt)), "");
    EXPECT_EQ(translate(press(kVkUp, 0, kAlt)), "");
}

TEST(ConsoleKeysTest, AltGrStillTypesItsCharacter) {
    // AltGr is reported as Ctrl and Alt together; keyboards use it for characters such as @ and euro.
    EXPECT_EQ(translate(press(0x51, u'@', kCtrl | kAlt)), "@");
}

TEST(ConsoleKeysTest, ASurrogatePairIsOneCharacter) {
    ConsoleKeyTranslator translator;
    EXPECT_EQ(translator.feed(press(kVkPacket, 0xD83D)).bytes, "");  // high half: wait for the low half
    EXPECT_EQ(translator.feed(press(kVkPacket, 0xDE00)).bytes, "\xF0\x9F\x98\x80");  // U+1F600
}

TEST(ConsoleKeysTest, ALoneLowSurrogateBecomesTheReplacementCharacter) {
    EXPECT_EQ(translate(press(kVkPacket, 0xDE00)), "\xEF\xBF\xBD");
}

TEST(ConsoleKeysTest, AHighSurrogateThatIsNotCompletedDoesNotSwallowTheNextKey) {
    ConsoleKeyTranslator translator;
    EXPECT_EQ(translator.feed(press(kVkPacket, 0xD83D)).bytes, "");
    EXPECT_EQ(translator.feed(press(kVkLetterA, u'a')).bytes, "\xEF\xBF\xBD" "a");
}

TEST(ConsoleKeysTest, ACoalescedKeyIsRepeatedOncePerCount) {
    EXPECT_EQ(translate(press(kVkLetterA, u'a', kNone, 3)), "aaa");
    EXPECT_EQ(translate(press(kVkDown, 0, kNone, 2)), "\x1b[B\x1b[B");
}

TEST(ConsoleKeysTest, AFunctionKeyIsNotRepeated) {
    EXPECT_EQ(translate(press(kVkF3, 0, kNone, 3)), "\x1b[13~");
    EXPECT_EQ(translate(press(kVkF4, 0, kNone, 2)), "\x1b[14~");
}

// What matters in the end: each sequence is decoded into the key the editor expects.
TEST(ConsoleKeysTest, EveryKeyIsDecodedIntoTheIntendedKeyType) {
    struct Case {
        ConsoleKey key;
        KeyType expected;
    };
    const std::vector<Case> cases = {
        {press(kVkUp), KeyType::Up},
        {press(kVkDown), KeyType::Down},
        {press(kVkLeft), KeyType::Left},
        {press(kVkRight), KeyType::Right},
        {press(kVkHome), KeyType::Home},
        {press(kVkEnd), KeyType::End},
        {press(kVkUp, 0, kShift), KeyType::ShiftUp},
        {press(kVkDown, 0, kShift), KeyType::ShiftDown},
        {press(kVkLeft, 0, kShift), KeyType::ShiftLeft},
        {press(kVkRight, 0, kShift), KeyType::ShiftRight},
        {press(kVkHome, 0, kShift), KeyType::ShiftHome},
        {press(kVkEnd, 0, kShift), KeyType::ShiftEnd},
        {press(kVkLeft, 0, kCtrl), KeyType::WordLeft},
        {press(kVkRight, 0, kCtrl), KeyType::WordRight},
        {press(kVkLeft, 0, kShift | kCtrl), KeyType::ShiftWordLeft},
        {press(kVkRight, 0, kShift | kCtrl), KeyType::ShiftWordRight},
        {press(kVkTab, u'\t', kShift), KeyType::BackTab},
        {press(kVkTab, u'\t'), KeyType::Tab},
        {press(kVkF2), KeyType::Save},
        {press(kVkF3), KeyType::JumpNext},
        {press(kVkF3, 0, kShift), KeyType::JumpPrevious},
        {press(kVkF4), KeyType::Highlight},
        {press(kVkF12), KeyType::SaveExternal},
        {press(kVkReturn, u'\r'), KeyType::Enter},
        {press(kVkBack, 0x08), KeyType::Backspace},
    };
    for (const Case& c : cases) {
        const std::vector<KeyEvent> events = decode(translate(c.key));
        ASSERT_EQ(events.size(), 1u) << "virtual key " << c.key.virtualKey;
        EXPECT_EQ(events[0].type, c.expected) << "virtual key " << c.key.virtualKey;
    }
}

TEST(ConsoleKeysTest, ReleasingAltAfterAKeypadCodeDeliversTheCharacter) {
    // Alt+0233 on the numeric keypad: the character arrives with the release of Alt.
    EXPECT_EQ(translate(release(0x12, 0x00E9)), "\xC3\xA9");
    EXPECT_EQ(translate(release(0x12)), "");  // an ordinary release of Alt says nothing
}

// Adding a shortcut to key_bindings.h must not leave Windows unable to type it: every CSI binding
// has to be something some Windows key produces. The only exemption is the xterm spelling of
// Shift+F3, which a Windows console never needs.
TEST(ConsoleKeysTest, EveryCsiBindingCanBeProducedByAWindowsKey) {
    std::set<std::string> producible;
    for (unsigned virtualKey = 0; virtualKey < 256; ++virtualKey) {
        for (int mods = 0; mods < 8; ++mods) {
            for (const char16_t unit : {char16_t{0}, u'\t'}) {
                producible.insert(translate(press(virtualKey, unit, mods)));
            }
        }
    }
    for (const auto& binding : bnote::bindings::kCsiKeys) {
        if (binding.terminator == 'R') continue;  // the xterm spelling of Shift+F3
        const std::string sequence = "\x1b[" + std::string(binding.params) + binding.terminator;
        EXPECT_TRUE(producible.count(sequence) > 0) << "no Windows key produces ESC [ " << binding.params
                                                    << binding.terminator;
    }
}

// ---- which of F3 and F4 is held ----

// The key that was held when `key` was pressed, as the translator reports it.
HeldKey heldWhen(ConsoleKeyTranslator& translator, const ConsoleKey& key) { return translator.feed(key).held; }

TEST(ConsoleKeysTest, NothingIsHeldAtFirst) {
    ConsoleKeyTranslator translator;
    EXPECT_EQ(heldWhen(translator, press(kVkLetterA, u'a')), HeldKey::None);
}

TEST(ConsoleKeysTest, KeysPressedWhileF4IsDownSayTheyWereTypedWithItHeld) {
    ConsoleKeyTranslator translator;
    translator.feed(press(kVkF4));
    EXPECT_EQ(heldWhen(translator, press(0x52, u'r')), HeldKey::Highlight);
    EXPECT_EQ(heldWhen(translator, press(kVkDown)), HeldKey::Highlight);
    translator.feed(release(kVkF4));
    EXPECT_EQ(heldWhen(translator, press(0x52, u'r')), HeldKey::None);
}

TEST(ConsoleKeysTest, KeysPressedWhileF3IsDownSayTheyWereTypedWithItHeld) {
    ConsoleKeyTranslator translator;
    translator.feed(press(kVkF3));
    EXPECT_EQ(heldWhen(translator, press(0x52, u'r')), HeldKey::Jump);
    translator.feed(release(kVkF3));
    EXPECT_EQ(heldWhen(translator, press(0x52, u'r')), HeldKey::None);
}

TEST(ConsoleKeysTest, ShiftF3CountsAsF3Held) {
    ConsoleKeyTranslator translator;
    translator.feed(press(kVkF3, 0, kShift));
    EXPECT_EQ(heldWhen(translator, press(0x52, u'r')), HeldKey::Jump);
    translator.feed(release(kVkF3));
    EXPECT_EQ(heldWhen(translator, press(0x52, u'r')), HeldKey::None);
}

TEST(ConsoleKeysTest, F4WinsWhenBothAreHeld) {
    ConsoleKeyTranslator translator;
    translator.feed(press(kVkF3));
    translator.feed(press(kVkF4));
    EXPECT_EQ(heldWhen(translator, press(0x52, u'r')), HeldKey::Highlight);
    translator.feed(release(kVkF4));
    EXPECT_EQ(heldWhen(translator, press(0x52, u'r')), HeldKey::Jump);
}

TEST(ConsoleKeysTest, TheKeyItselfIsNotReportedAsHeldWhenItIsPressed) {
    ConsoleKeyTranslator translator;
    const auto f4 = translator.feed(press(kVkF4));
    EXPECT_EQ(f4.bytes, "\x1b[14~");
    EXPECT_EQ(f4.held, HeldKey::None);
    translator.feed(release(kVkF4));
    const auto f3 = translator.feed(press(kVkF3));
    EXPECT_EQ(f3.bytes, "\x1b[13~");
    EXPECT_EQ(f3.held, HeldKey::None);
}

TEST(ConsoleKeysTest, ReleasingOtherKeysDoesNotEndTheHold) {
    ConsoleKeyTranslator translator;
    translator.feed(press(kVkF4));
    translator.feed(press(0x52, u'r'));
    translator.feed(release(0x52, u'r'));
    EXPECT_EQ(heldWhen(translator, press(0x47, u'g')), HeldKey::Highlight);
}

TEST(ConsoleKeysTest, TheRepeatsOfAHeldFunctionKeyAreSwallowed) {
    ConsoleKeyTranslator translator;
    EXPECT_EQ(translator.feed(press(kVkF3)).bytes, "\x1b[13~");
    EXPECT_EQ(translator.feed(press(kVkF3)).bytes, "");
    EXPECT_EQ(translator.feed(press(kVkF3, 0, kShift)).bytes, "");
    EXPECT_EQ(translator.feed(press(kVkF4)).bytes, "\x1b[14~");
    EXPECT_EQ(translator.feed(press(kVkF4)).bytes, "");
    translator.feed(release(kVkF4));
    translator.feed(release(kVkF3));
    // Pressed again after being let go, they count as new presses.
    EXPECT_EQ(translator.feed(press(kVkF3)).bytes, "\x1b[13~");
    EXPECT_EQ(translator.feed(press(kVkF4)).bytes, "\x1b[14~");
}

TEST(ConsoleKeysTest, ARepeatedFunctionKeyStillHoldsIt) {
    ConsoleKeyTranslator translator;
    translator.feed(press(kVkF4));
    translator.feed(press(kVkF4));
    EXPECT_EQ(heldWhen(translator, press(0x52, u'r')), HeldKey::Highlight);
}

TEST(ConsoleKeysTest, ResetForgetsWhatWasHeld) {
    // The console window can lose the focus while a key is down, and then never says it was let go.
    ConsoleKeyTranslator translator;
    translator.feed(press(kVkF3));
    translator.feed(press(kVkF4));
    translator.reset();
    EXPECT_EQ(heldWhen(translator, press(0x52, u'r')), HeldKey::None);
    EXPECT_EQ(translator.feed(press(kVkF4)).bytes, "\x1b[14~");  // and the next press counts
}

TEST(ConsoleKeysTest, FunctionKeysTheEditorIgnoresAreStillTrackedAsHeld) {
    // Ctrl+F4 produces nothing, but the key is down all the same.
    ConsoleKeyTranslator translator;
    EXPECT_EQ(translator.feed(press(kVkF4, 0, kCtrl)).bytes, "");
    EXPECT_EQ(heldWhen(translator, press(0x52, u'r')), HeldKey::Highlight);
}

}  // namespace
