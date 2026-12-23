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
};

// Serializes to the internal format (length-prefixed blocks, never scanned).
std::string serializeDocument(const StoredDocument& doc);

// Returns nullopt on any malformed or truncated input, and for a file in a format newer than
// kFormatVersion (see newerFormatOf).
std::optional<StoredDocument> parseDocument(const std::string& bytes);

// The format number of the file, when that is newer than this program knows. Only the first line is
// read, so a file in a layout this program cannot read can still be told apart from a damaged one.
// Returns nullopt when this program knows the format, or when the bytes are not a bnote document.
std::optional<int> newerFormatOf(const std::string& bytes);

}  // namespace bnote
