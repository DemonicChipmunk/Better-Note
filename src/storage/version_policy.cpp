#include "bnote/storage/version_policy.h"

#include <algorithm>
#include <cstddef>
#include <string_view>

#include "bnote/text/utf8.h"

namespace bnote {

namespace {

// True for the second and later bytes of a UTF-8 character.
bool isContinuation(char byte) { return (static_cast<unsigned char>(byte) & 0xC0) == 0x80; }

// How many characters must have changed for the rules to call for a version: 0 when they are off. With
// neither a number of characters nor a percent set, the automatic rule; with either set, only those (a
// stored 0 is "off", not "not set"), and a version is due when the first of them is reached.
std::int64_t characterThreshold(const VersionRules& rules, std::int64_t size) {
    if (!rules.changedCharacters && !rules.changedPercent) return automaticChangedCharacters(size);
    std::int64_t threshold = 0;
    const auto consider = [&threshold](std::int64_t candidate) {
        if (candidate > 0 && (threshold == 0 || candidate < threshold)) threshold = candidate;
    };
    if (rules.changedCharacters) consider(*rules.changedCharacters);
    if (rules.changedPercent && *rules.changedPercent > 0) {
        consider(std::max<std::int64_t>(1, size * *rules.changedPercent / 100));
    }
    return threshold;
}

}  // namespace

std::int64_t changedCharacters(const std::string& before, const std::string& after) {
    const std::size_t shortest = std::min(before.size(), after.size());

    // The text both start with and the text both end with are unchanged. Neither may end inside a
    // character: a character whose first bytes are shared with another one has still changed.
    std::size_t prefix = 0;
    while (prefix < shortest && before[prefix] == after[prefix]) ++prefix;
    while (prefix > 0 && ((prefix < before.size() && isContinuation(before[prefix])) ||
                          (prefix < after.size() && isContinuation(after[prefix])))) {
        --prefix;
    }
    std::size_t suffix = 0;
    while (suffix < shortest - prefix && before[before.size() - 1 - suffix] == after[after.size() - 1 - suffix]) {
        ++suffix;
    }
    while (suffix > 0 && isContinuation(before[before.size() - suffix])) --suffix;

    const std::string_view removed = std::string_view(before).substr(prefix, before.size() - prefix - suffix);
    const std::string_view added = std::string_view(after).substr(prefix, after.size() - prefix - suffix);
    return static_cast<std::int64_t>(std::max(codePointCount(removed), codePointCount(added)));
}

std::int64_t automaticChangedCharacters(std::int64_t documentCharacters) {
    return std::max(kAutoVersionMinimumCharacters, documentCharacters * kAutoVersionPercent / 100);
}

std::int64_t automaticSeconds(std::int64_t documentCharacters) {
    return std::clamp(documentCharacters / kAutoVersionCharactersPerSecond, kAutoVersionMinimumSeconds,
                      kAutoVersionMaximumSeconds);
}

void VersionPolicy::noteEdit(std::int64_t nowSeconds) {
    if (!firstChange_) firstChange_ = nowSeconds;
}

void VersionPolicy::noteRecorded() { firstChange_.reset(); }

std::optional<VersionTrigger> VersionPolicy::due(std::int64_t nowSeconds, const std::string& newest,
                                                 const std::string& text) {
    if (text == newest) {
        firstChange_.reset();
        return std::nullopt;
    }
    // A change nobody noted (the document was opened with it) counts from when it is first seen.
    if (!firstChange_) firstChange_ = nowSeconds;

    // Rules that are not set are worked out from the size of the text: the larger of the newest version and
    // the text now, so cutting a big text down is measured against what it was.
    const std::int64_t size =
        static_cast<std::int64_t>(std::max(codePointCount(newest), codePointCount(text)));

    const std::int64_t characters = characterThreshold(rules_, size);
    if (characters > 0 && changedCharacters(newest, text) >= characters) return VersionTrigger::Characters;

    const std::int64_t seconds = rules_.seconds ? *rules_.seconds : automaticSeconds(size);
    if (seconds > 0 && nowSeconds - *firstChange_ >= seconds) return VersionTrigger::Time;
    return std::nullopt;
}

}  // namespace bnote
