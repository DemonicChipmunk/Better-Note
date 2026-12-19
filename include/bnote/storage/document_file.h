#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bnote {

struct StoredVersion {
    std::int64_t unixSeconds;
    std::string text;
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

// The layout this program writes. Format 1 is every file from before documents recorded a format
// ("BNOTE 1"), format 2 added the OLDEST line below the header.
inline constexpr int kFormatVersion = 2;

// The oldest bnote that can open what this program writes. Raise it, with kVersion, only when
// the layout changes in a way earlier releases cannot read; files record it so that a program
// too old to read one can say which release it needs.
inline constexpr const char* kOldestCompatibleVersion = "0.2.0";

struct StoredDocument {
    std::string current;
    std::vector<StoredVersion> versions;  // index 0 is the oldest
    std::vector<StoredHighlight> highlights = {};  // of `current`; the versions have none
    // The format the bytes were in when the document was read. Below kFormatVersion means the file was
    // written by an older bnote; above it, by a newer one that said this program could still read it.
    int format = kFormatVersion;
};

// Serializes to the internal format (length-prefixed blocks, never scanned).
std::string serializeDocument(const StoredDocument& doc);

// Returns nullopt on any malformed or truncated input, and for a file that says it needs a newer
// bnote than this one (see versionNeededToOpen).
std::optional<StoredDocument> parseDocument(const std::string& bytes);

// The oldest bnote version the file says it needs, when that is newer than this program. Only the
// header is read, so a file in a layout this program does not know can still be told apart from a
// damaged one. Returns nullopt when this program is new enough, or when the bytes are not a bnote
// document that records a version.
std::optional<std::string> versionNeededToOpen(const std::string& bytes);

}  // namespace bnote
