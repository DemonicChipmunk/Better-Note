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

struct StoredDocument {
    std::string current;
    std::vector<StoredVersion> versions;  // index 0 is the oldest
    std::vector<StoredHighlight> highlights = {};  // of `current`; the versions have none
};

// Serializes to the internal format (length-prefixed blocks, never scanned).
std::string serializeDocument(const StoredDocument& doc);

// Returns nullopt on any malformed or truncated input.
std::optional<StoredDocument> parseDocument(const std::string& bytes);

}  // namespace bnote
