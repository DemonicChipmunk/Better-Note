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

struct StoredDocument {
    std::string current;
    std::vector<StoredVersion> versions;  // index 0 is the oldest
};

// Serializes to the internal format (length-prefixed blocks, never scanned).
std::string serializeDocument(const StoredDocument& doc);

// Returns nullopt on any malformed or truncated input.
std::optional<StoredDocument> parseDocument(const std::string& bytes);

}  // namespace bnote
