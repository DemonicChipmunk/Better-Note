#include "bnote/storage/version_policy.h"

#include <gtest/gtest.h>

#include <optional>
#include <string>

using namespace bnote;

namespace {

const VersionRules kRules{10, std::nullopt, 100};  // 10 characters, 100 seconds

}  // namespace

// ---- how much of the text changed ----

TEST(ChangedCharactersTest, IdenticalTextHasNoChange) {
    EXPECT_EQ(changedCharacters("hello", "hello"), 0);
    EXPECT_EQ(changedCharacters("", ""), 0);
}

TEST(ChangedCharactersTest, TextAddedAtTheEndCountsWhatWasAdded) {
    EXPECT_EQ(changedCharacters("hello", "hello world"), 6);
}

TEST(ChangedCharactersTest, TextAddedAtTheStartOrInTheMiddleCountsWhatWasAdded) {
    EXPECT_EQ(changedCharacters("world", "hello world"), 6);
    EXPECT_EQ(changedCharacters("abef", "abcdef"), 2);
}

TEST(ChangedCharactersTest, TextRemovedCountsWhatWasRemoved) {
    EXPECT_EQ(changedCharacters("hello world", "hello"), 6);
    EXPECT_EQ(changedCharacters("abcdef", "aef"), 3);
}

TEST(ChangedCharactersTest, TextReplacedCountsTheLongerOfTheTwoStretches) {
    EXPECT_EQ(changedCharacters("one two three", "one 2 three"), 3);  // "two" became "2"
    EXPECT_EQ(changedCharacters("abcdef", "abXYZef"), 3);
}

TEST(ChangedCharactersTest, TwoEditsFarApartCountEverythingBetweenThem) {
    // Only the stretch from the first change to the last is looked at, so this errs toward counting more.
    EXPECT_EQ(changedCharacters("a-----------------b", "X-----------------Y"), 19);
}

TEST(ChangedCharactersTest, CharactersAreCountedNotBytes) {
    EXPECT_EQ(changedCharacters("ab", "a日本語b"), 3);
    EXPECT_EQ(changedCharacters("a日本語b", "ab"), 3);
}

TEST(ChangedCharactersTest, AnEditInsideACharacterDoesNotSplitIt) {
    // "é" is C3 A9 and "è" is C3 A8: they share their first byte, but the whole character changed.
    EXPECT_EQ(changedCharacters("caf\xC3\xA9", "caf\xC3\xA8"), 1);
    // The emoji share three of their four bytes.
    EXPECT_EQ(changedCharacters("x\xF0\x9F\x98\x80y", "x\xF0\x9F\x98\x81y"), 1);
}

TEST(ChangedCharactersTest, EverythingCountsWhenOneSideIsEmpty) {
    EXPECT_EQ(changedCharacters("", "hello"), 5);
    EXPECT_EQ(changedCharacters("hello", ""), 5);
}

// ---- when an autosave records a version ----

TEST(VersionPolicyTest, NothingIsDueWhenTheTextIsTheNewestVersion) {
    VersionPolicy policy(kRules);
    policy.noteEdit(0);
    EXPECT_FALSE(policy.due(1000, "same", "same").has_value());
}

TEST(VersionPolicyTest, NothingIsDueForASmallChangeSoonAfterTheFirstEdit) {
    VersionPolicy policy(kRules);
    policy.noteEdit(0);
    EXPECT_FALSE(policy.due(50, "hello", "hello!").has_value());
}

TEST(VersionPolicyTest, ABigEnoughChangeIsDueAtOnce) {
    VersionPolicy policy(kRules);
    policy.noteEdit(0);
    EXPECT_EQ(policy.due(1, "hello", "hello, and a lot more"), std::optional<VersionTrigger>(VersionTrigger::Characters));
}

TEST(VersionPolicyTest, TheChangeThatCountsIsExactlyTheLimitOrMore) {
    VersionPolicy policy(kRules);
    policy.noteEdit(0);
    EXPECT_FALSE(policy.due(1, "", "123456789").has_value());                // 9
    EXPECT_EQ(policy.due(1, "", "1234567890"),                                // 10
              std::optional<VersionTrigger>(VersionTrigger::Characters));
}

TEST(VersionPolicyTest, ASmallChangeIsDueOnceTheTimeSinceTheFirstEditIsUp) {
    VersionPolicy policy(kRules);
    policy.noteEdit(1000);
    EXPECT_FALSE(policy.due(1099, "hello", "hello!").has_value());
    EXPECT_EQ(policy.due(1100, "hello", "hello!"), std::optional<VersionTrigger>(VersionTrigger::Time));
}

TEST(VersionPolicyTest, LaterEditsDoNotRestartTheClock) {
    VersionPolicy policy(kRules);
    policy.noteEdit(1000);
    policy.noteEdit(1090);
    policy.noteEdit(1099);
    EXPECT_EQ(policy.due(1100, "hello", "hello!"), std::optional<VersionTrigger>(VersionTrigger::Time));
}

TEST(VersionPolicyTest, RecordingAVersionStartsTheClockOver) {
    VersionPolicy policy(kRules);
    policy.noteEdit(1000);
    policy.noteRecorded();
    policy.noteEdit(1500);
    EXPECT_FALSE(policy.due(1550, "hello", "hello!").has_value());
    EXPECT_EQ(policy.due(1600, "hello", "hello!"), std::optional<VersionTrigger>(VersionTrigger::Time));
}

TEST(VersionPolicyTest, ChangingTheTextBackToTheNewestVersionStartsTheClockOver) {
    VersionPolicy policy(kRules);
    policy.noteEdit(1000);
    EXPECT_FALSE(policy.due(1050, "hello", "hello").has_value());  // undone: nothing differs any more
    policy.noteEdit(1090);                                         // a new first change
    EXPECT_FALSE(policy.due(1150, "hello", "hello!").has_value());
    EXPECT_EQ(policy.due(1190, "hello", "hello!"), std::optional<VersionTrigger>(VersionTrigger::Time));
}

TEST(VersionPolicyTest, TheClockStartsWhenTheChangeIsFirstSeenIfNoEditWasNoted) {
    // A document opened with text newer than its last version has had no edit in this session.
    VersionPolicy policy(kRules);
    EXPECT_FALSE(policy.due(5000, "hello", "hello!").has_value());
    EXPECT_FALSE(policy.due(5099, "hello", "hello!").has_value());
    EXPECT_EQ(policy.due(5100, "hello", "hello!"), std::optional<VersionTrigger>(VersionTrigger::Time));
}

TEST(VersionPolicyTest, WhenBothRulesAreMetTheChangeIsTheReason) {
    VersionPolicy policy(kRules);
    policy.noteEdit(0);
    EXPECT_EQ(policy.due(500, "", "a lot of new text here"), std::optional<VersionTrigger>(VersionTrigger::Characters));
}

TEST(VersionPolicyTest, ZeroTurnsARuleOff) {
    VersionPolicy noChars(VersionRules{0, std::nullopt, 100});
    noChars.noteEdit(0);
    EXPECT_FALSE(noChars.due(50, "", "an enormous amount of new text").has_value());
    EXPECT_EQ(noChars.due(100, "", "x"), std::optional<VersionTrigger>(VersionTrigger::Time));

    VersionPolicy noTime(VersionRules{10, std::nullopt, 0});
    noTime.noteEdit(0);
    EXPECT_FALSE(noTime.due(1000000, "hello", "hello!").has_value());
    EXPECT_EQ(noTime.due(1000000, "", "a lot of new text"), std::optional<VersionTrigger>(VersionTrigger::Characters));

    VersionPolicy neither(VersionRules{0, std::nullopt, 0});
    neither.noteEdit(0);
    EXPECT_FALSE(neither.due(1000000, "", "a lot of new text").has_value());
}

// ---- no character rule of its own: a share of the size of the text ----

TEST(AutomaticThresholdTest, IsATenthOfTheTextWithAFloorOfTwentyCharacters) {
    EXPECT_EQ(automaticChangedCharacters(0), 20);
    EXPECT_EQ(automaticChangedCharacters(5), 20);
    EXPECT_EQ(automaticChangedCharacters(199), 20);  // the floor
    EXPECT_EQ(automaticChangedCharacters(200), 20);
    EXPECT_EQ(automaticChangedCharacters(299), 29);
    EXPECT_EQ(automaticChangedCharacters(300), 30);
    EXPECT_EQ(automaticChangedCharacters(1000), 100);
    EXPECT_EQ(automaticChangedCharacters(12345), 1234);
}

namespace {

const VersionRules kAutomatic{std::nullopt, std::nullopt, 0};  // time rule off, to see the character rule alone

}  // namespace

TEST(VersionPolicyAutomaticTest, ASmallTextNeedsTwentyCharactersChanged) {
    VersionPolicy policy(kAutomatic);
    policy.noteEdit(0);
    EXPECT_FALSE(policy.due(1, "hello", "hello" + std::string(19, 'x')).has_value());
    EXPECT_EQ(policy.due(1, "hello", "hello" + std::string(20, 'x')), std::optional<VersionTrigger>(VersionTrigger::Characters));
}

TEST(VersionPolicyAutomaticTest, ABigTextNeedsATenthOfItChanged) {
    const std::string newest(1000, 'a');
    VersionPolicy policy(kAutomatic);
    policy.noteEdit(0);
    // The text grows as it is added to, and so does the tenth: 1110 characters is 111, 1111 is 111.
    EXPECT_FALSE(policy.due(1, newest, newest + std::string(110, 'b')).has_value());
    EXPECT_EQ(policy.due(1, newest, newest + std::string(111, 'b')), std::optional<VersionTrigger>(VersionTrigger::Characters));
}

TEST(VersionPolicyAutomaticTest, TheSizeIsTheLargerOfTheNewestVersionAndTheText) {
    const std::string newest(1000, 'a');
    VersionPolicy policy(kAutomatic);
    policy.noteEdit(0);
    // Cutting 99 characters from 1000 is under a tenth of it, though it is over a tenth of what is left.
    EXPECT_FALSE(policy.due(1, newest, std::string(901, 'a')).has_value());
    EXPECT_EQ(policy.due(1, newest, std::string(900, 'a')), std::optional<VersionTrigger>(VersionTrigger::Characters));
}

TEST(VersionPolicyAutomaticTest, CharactersAreCountedNotBytesForTheSize) {
    const std::string newest = [] {
        std::string s;
        for (int i = 0; i < 1000; ++i) s += "\xE6\x97\xA5";  // 1000 characters, 3000 bytes
        return s;
    }();
    VersionPolicy policy(kAutomatic);
    policy.noteEdit(0);
    // Counted in bytes the text would be 3000 and a tenth of it 300, and neither of these would be enough.
    EXPECT_FALSE(policy.due(1, newest, newest + std::string(110, 'x')).has_value());
    EXPECT_EQ(policy.due(1, newest, newest + std::string(111, 'x')), std::optional<VersionTrigger>(VersionTrigger::Characters));
}

TEST(VersionPolicyAutomaticTest, ANumberInTheFileIsUsedWhateverTheSize) {
    const std::string newest(100000, 'a');
    VersionPolicy policy(VersionRules{5, std::nullopt, 0});
    policy.noteEdit(0);
    EXPECT_EQ(policy.due(1, newest, newest + "12345"), std::optional<VersionTrigger>(VersionTrigger::Characters));
}

TEST(VersionPolicyAutomaticTest, ZeroInTheFileSwitchesTheCharacterRuleOffRatherThanMakingItAutomatic) {
    VersionPolicy policy(VersionRules{0, std::nullopt, 0});
    policy.noteEdit(0);
    EXPECT_FALSE(policy.due(1, "", std::string(5000, 'x')).has_value());
}

TEST(VersionPolicyAutomaticTest, TheTimeRuleStillAppliesWithAnAutomaticCharacterRule) {
    VersionPolicy policy(VersionRules{std::nullopt, std::nullopt, 100});
    policy.noteEdit(1000);
    EXPECT_FALSE(policy.due(1099, "hello", "hello!").has_value());
    EXPECT_EQ(policy.due(1100, "hello", "hello!"), std::optional<VersionTrigger>(VersionTrigger::Time));
}

// ---- a percent of the size of the text, alone or with a number of characters ----

TEST(VersionPolicyPercentTest, APercentIsTakenOfTheLargerOfTheNewestVersionAndTheText) {
    const std::string newest(1000, 'a');
    VersionPolicy policy(VersionRules{std::nullopt, 5, 0});
    policy.noteEdit(0);
    // 5% of 1051 is 52, so 51 changed is not enough; 5% of 1052 is 52.
    EXPECT_FALSE(policy.due(1, newest, newest + std::string(51, 'b')).has_value());
    EXPECT_EQ(policy.due(1, newest, newest + std::string(52, 'b')), std::optional<VersionTrigger>(VersionTrigger::Characters));
}

TEST(VersionPolicyPercentTest, AStoredPercentHasNoFloorOfTwentyButIsNeverLessThanOneCharacter) {
    VersionPolicy policy(VersionRules{std::nullopt, 5, 0});
    policy.noteEdit(0);
    EXPECT_EQ(policy.due(1, "hello", "hello!!"), std::optional<VersionTrigger>(VersionTrigger::Characters));
    EXPECT_FALSE(policy.due(1, "hello", "hello").has_value());  // nothing changed
}

TEST(VersionPolicyPercentTest, WithBothAVersionIsDueWhenEitherIsReached) {
    VersionPolicy policy(VersionRules{200, 10, 0});
    policy.noteEdit(0);
    // A big text: 200 characters is far less than a tenth of it.
    const std::string big(100000, 'a');
    EXPECT_FALSE(policy.due(1, big, big + std::string(199, 'b')).has_value());
    EXPECT_EQ(policy.due(1, big, big + std::string(200, 'b')), std::optional<VersionTrigger>(VersionTrigger::Characters));
    // A small text: a tenth of it is far less than 200 characters.
    const std::string small(100, 'a');
    EXPECT_EQ(policy.due(1, small, small + std::string(11, 'b')), std::optional<VersionTrigger>(VersionTrigger::Characters));
    EXPECT_FALSE(policy.due(1, small, small + std::string(10, 'b')).has_value());  // 10 changed; a tenth of 110 is 11
}

TEST(VersionPolicyPercentTest, ARuleSetToZeroIsOffAndTheOtherStillApplies) {
    const std::string text(1000, 'a');
    VersionPolicy percentOnly(VersionRules{0, 10, 0});
    percentOnly.noteEdit(0);
    EXPECT_FALSE(percentOnly.due(1, text, text + std::string(50, 'b')).has_value());
    EXPECT_EQ(percentOnly.due(1, text, text + std::string(112, 'b')), std::optional<VersionTrigger>(VersionTrigger::Characters));

    VersionPolicy countOnly(VersionRules{50, 0, 0});
    countOnly.noteEdit(0);
    EXPECT_EQ(countOnly.due(1, text, text + std::string(50, 'b')), std::optional<VersionTrigger>(VersionTrigger::Characters));
}

TEST(VersionPolicyPercentTest, BothSetToZeroTurnTheCharacterRuleOffAndAutomaticDoesNotTakeOver) {
    VersionPolicy policy(VersionRules{0, 0, 0});
    policy.noteEdit(0);
    EXPECT_FALSE(policy.due(1, "", std::string(5000, 'x')).has_value());
    VersionPolicy zeroAndAuto(VersionRules{0, std::nullopt, 0});
    zeroAndAuto.noteEdit(0);
    EXPECT_FALSE(zeroAndAuto.due(1, "", std::string(5000, 'x')).has_value());
    VersionPolicy autoAndZero(VersionRules{std::nullopt, 0, 0});
    autoAndZero.noteEdit(0);
    EXPECT_FALSE(autoAndZero.due(1, "", std::string(5000, 'x')).has_value());
}

TEST(VersionPolicyPercentTest, ANumberOfCharactersAloneLeavesThePercentNotSetAndNotAutomatic) {
    const std::string big(100000, 'a');
    VersionPolicy policy(VersionRules{300, std::nullopt, 0});
    policy.noteEdit(0);
    EXPECT_FALSE(policy.due(1, big, big + std::string(299, 'b')).has_value());  // not a tenth of anything
    EXPECT_EQ(policy.due(1, big, big + std::string(300, 'b')), std::optional<VersionTrigger>(VersionTrigger::Characters));
}

// ---- seconds worked out from the size of the text ----

TEST(AutomaticSecondsTest, IsOneSecondForEveryFiveCharactersBetweenAMinuteAndAnHour) {
    EXPECT_EQ(automaticSeconds(0), 60);
    EXPECT_EQ(automaticSeconds(299), 60);
    EXPECT_EQ(automaticSeconds(300), 60);
    EXPECT_EQ(automaticSeconds(305), 61);
    EXPECT_EQ(automaticSeconds(1000), 200);
    EXPECT_EQ(automaticSeconds(3000), 600);
    EXPECT_EQ(automaticSeconds(17995), 3599);
    EXPECT_EQ(automaticSeconds(18000), 3600);
    EXPECT_EQ(automaticSeconds(18005), 3600);
    EXPECT_EQ(automaticSeconds(100000000), 3600);
}

namespace {

const VersionRules kAutoTime{0, std::nullopt, std::nullopt};  // character rule off, to see the time alone

}  // namespace

TEST(VersionPolicyAutomaticSecondsTest, ASmallTextWaitsTheMinimum) {
    VersionPolicy policy(kAutoTime);
    policy.noteEdit(1000);
    EXPECT_FALSE(policy.due(1059, "hello", "hello!").has_value());
    EXPECT_EQ(policy.due(1060, "hello", "hello!"), std::optional<VersionTrigger>(VersionTrigger::Time));
}

TEST(VersionPolicyAutomaticSecondsTest, ABiggerTextWaitsLonger) {
    const std::string newest(3000, 'a');
    VersionPolicy policy(kAutoTime);
    policy.noteEdit(0);
    EXPECT_FALSE(policy.due(599, newest, newest + "!").has_value());  // 3001 characters: 600 seconds
    EXPECT_EQ(policy.due(600, newest, newest + "!"), std::optional<VersionTrigger>(VersionTrigger::Time));
}

TEST(VersionPolicyAutomaticSecondsTest, NoTextWaitsLongerThanTheMaximum) {
    const std::string newest(500000, 'a');
    VersionPolicy policy(kAutoTime);
    policy.noteEdit(0);
    EXPECT_FALSE(policy.due(3599, newest, newest + "!").has_value());
    EXPECT_EQ(policy.due(3600, newest, newest + "!"), std::optional<VersionTrigger>(VersionTrigger::Time));
}

TEST(VersionPolicyAutomaticSecondsTest, TheSizeIsTheLargerOfTheNewestVersionAndTheText) {
    const std::string newest(3000, 'a');
    VersionPolicy policy(kAutoTime);
    policy.noteEdit(0);
    EXPECT_FALSE(policy.due(599, newest, "a").has_value());  // cut down to one character: still 600
    EXPECT_EQ(policy.due(600, newest, "a"), std::optional<VersionTrigger>(VersionTrigger::Time));
}

TEST(VersionPolicyAutomaticSecondsTest, ANumberInTheFileIsUsedWhateverTheSize) {
    const std::string newest(500000, 'a');
    VersionPolicy policy(VersionRules{0, std::nullopt, 7});
    policy.noteEdit(0);
    EXPECT_EQ(policy.due(7, newest, newest + "!"), std::optional<VersionTrigger>(VersionTrigger::Time));
}

TEST(VersionPolicyAutomaticSecondsTest, ZeroInTheFileSwitchesTheTimeRuleOffRatherThanMakingItAutomatic) {
    VersionPolicy policy(VersionRules{0, std::nullopt, 0});
    policy.noteEdit(0);
    EXPECT_FALSE(policy.due(10000000, "hello", "hello!").has_value());
}

TEST(VersionPolicyTest, TheRulesCanBeReplaced) {
    VersionPolicy policy;
    EXPECT_EQ(policy.rules(), VersionRules{});
    policy.setRules(kRules);
    EXPECT_EQ(policy.rules(), kRules);
}
