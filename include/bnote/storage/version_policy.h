#pragma once

#include <cstdint>
#include <optional>
#include <string>

#include "bnote/storage/document_file.h"

namespace bnote {

// How many characters differ between two texts: the characters between the first change and the last,
// whichever text has more of them. Two edits far apart count all the text between them, which is more
// than was typed, so the count errs toward recording a version. Characters are code points, not bytes.
std::int64_t changedCharacters(const std::string& before, const std::string& after);

// How many characters must differ before an autosave records a version, for a document that has no rule of
// its own: kAutoVersionPercent of `documentCharacters`, and at least kAutoVersionMinimumCharacters.
std::int64_t automaticChangedCharacters(std::int64_t documentCharacters);

// How long, in seconds, a document that has no seconds rule of its own waits after the first change before
// an autosave records a version: one second for every kAutoVersionCharactersPerSecond characters of
// `documentCharacters`, between kAutoVersionMinimumSeconds and kAutoVersionMaximumSeconds. Each version
// holds the whole text, so the bigger the text the less often it is worth recording one.
std::int64_t automaticSeconds(std::int64_t documentCharacters);

// Decides when an autosave records a new version of an internal document. It has no clock of its own:
// callers pass the current time in plain seconds. Saving by hand and closing are not decided here; they
// always record a version when the text has changed.
class VersionPolicy {
public:
    explicit VersionPolicy(VersionRules rules = {}) : rules_(rules) {}

    const VersionRules& rules() const { return rules_; }
    void setRules(const VersionRules& rules) { rules_ = rules; }

    // Call on every edit to an internal document. The first edit after a version was recorded starts the
    // clock for the time rule; later ones do not restart it.
    void noteEdit(std::int64_t nowSeconds);
    // Call after a version was recorded, or when the text is the same as the newest version.
    void noteRecorded();
    // Why a version should be recorded now, if it should: `newest` is the text of the newest version
    // (empty if there is none) and `text` the text being saved. If the text is the newest version there
    // is nothing to record, and the clock starts over.
    std::optional<VersionTrigger> due(std::int64_t nowSeconds, const std::string& newest, const std::string& text);

private:
    VersionRules rules_;
    std::optional<std::int64_t> firstChange_;
};

}  // namespace bnote
