#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bnote {

// Why a version was recorded. Written after the version's length in format 2 (see versionTriggerName).
//   Manual:     the user saved (Ctrl+S)
//   Close:      the document was closed
//   Characters: autosave found enough text changed since the newest version
//   Time:       autosave found enough time passed since the first change after the newest version
//   Revert:     the user reverted to an older version, or edits were kept so that a revert loses nothing
//   Unknown:    not recorded: the version was written by a bnote that did not say why
enum class VersionTrigger { Unknown, Manual, Close, Characters, Time, Revert };

// The name the reason has in a file: "manual", "close", "characters", "time" or "revert". Unknown has none.
const char* versionTriggerName(VersionTrigger trigger);

struct StoredVersion {
    std::int64_t unixSeconds;
    std::string text;
    VersionTrigger trigger = VersionTrigger::Unknown;
};

// When autosave records a version of a document. Saving by hand and closing the document always do,
// whatever these say. The rules are kept in the document (the POLICY line of format 2), so a document goes
// on following its own rules. Each is a number, 0 (switched off), or nullopt ("auto" in the file): not set.
//   changedCharacters: the text differs from the newest version by at least this many characters.
//   changedPercent:    the same, as a percent (0 to 100) of the size of the text, which is the larger of
//                      the newest version and the text now. Never fewer than one character.
//   Both can be set: a version is due when either is reached. When neither is set, the program uses
//   kAutoVersionPercent of the size and never fewer than kAutoVersionMinimumCharacters (see
//   automaticChangedCharacters). If either is set, even to 0, that replaces the automatic rule.
//   seconds:           this long has passed since the first change after the newest version. When it
//                      is not set, the program works it out from the size of the text: one second for
//                      every kAutoVersionCharactersPerSecond characters, but never less than
//                      kAutoVersionMinimumSeconds or more than kAutoVersionMaximumSeconds (see
//                      automaticSeconds).
inline constexpr std::int64_t kAutoVersionPercent = 10;
inline constexpr std::int64_t kAutoVersionMinimumCharacters = 20;
inline constexpr std::int64_t kAutoVersionCharactersPerSecond = 5;
inline constexpr std::int64_t kAutoVersionMinimumSeconds = 60;
inline constexpr std::int64_t kAutoVersionMaximumSeconds = 3600;

struct VersionRules {
    std::optional<std::int64_t> changedCharacters = std::nullopt;
    std::optional<std::int64_t> changedPercent = std::nullopt;
    std::optional<std::int64_t> seconds = std::nullopt;

    bool operator==(const VersionRules& other) const {
        return changedCharacters == other.changedCharacters && changedPercent == other.changedPercent &&
               seconds == other.seconds;
    }
};

// A highlighted stretch of the current text: from (startRow, startCol) up to, not including,
// (endRow, endCol). Rows and columns count from 0; columns count characters, not bytes.
// `color` is 0 to 7: the red, green and blue channels as bits 1, 2 and 4.
struct StoredHighlight {
    std::int64_t startRow;
    std::int64_t startCol;
    std::int64_t endRow;
    std::int64_t endCol;
    std::int64_t color;

    bool operator==(const StoredHighlight& other) const {
        return startRow == other.startRow && startCol == other.startCol &&
               endRow == other.endRow && endCol == other.endCol && color == other.color;
    }
};

// The layout this program writes, the number on the first line of every file ("BNOTE 2"). A program
// reads its own format and every earlier one, and refuses any later one: nothing in a file says
// whether a later layout is safe to read, so it is not guessed at. Format 1 is every file from before
// highlights had colors. Raise this whenever what serializeDocument writes changes; the tests that
// hold the bytes of each format fail until it is raised.
inline constexpr int kFormatVersion = 2;

struct StoredDocument {
    std::string current;
    std::vector<StoredVersion> versions;  // index 0 is the oldest
    std::vector<StoredHighlight> highlights = {};  // of `current`; the versions have none
    // The format the bytes were in when the document was read. Below kFormatVersion means the file was
    // written by an older bnote, and is rewritten in the current format when it is next saved.
    int format = kFormatVersion;
    // The rules for recording versions. A file that does not hold any (format 1, or a development build
    // of format 2) gets the defaults.
    VersionRules rules = {};
    // Set only by salvageDocument: the file was damaged, and this is what could be read of it.
    bool damaged = false;
};

// Serializes to the internal format (length-prefixed blocks, never scanned).
std::string serializeDocument(const StoredDocument& doc);

// Returns nullopt on any malformed or truncated input, and for a file in a format newer than
// kFormatVersion (see newerFormatOf).
std::optional<StoredDocument> parseDocument(const std::string& bytes);

// Reads as much as it can of a file parseDocument refuses. The text has to be readable; after it, the
// versions are kept up to the first one that is not, and the highlights only if they are all there. When
// anything was left out, `damaged` is set. Whatever is returned is written back in full by
// serializeDocument. Returns nullopt for a file whose text cannot be read, and, as parseDocument does,
// for one in a format newer than kFormatVersion. A file that is intact comes back as parseDocument has it.
std::optional<StoredDocument> salvageDocument(const std::string& bytes);

// The format number of the file, when that is newer than this program knows. Only the first line is
// read, so a file in a layout this program cannot read can still be told apart from a damaged one.
// Returns nullopt when this program knows the format, or when the bytes are not a bnote document.
std::optional<int> newerFormatOf(const std::string& bytes);

}  // namespace bnote
