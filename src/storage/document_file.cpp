#include "bnote/storage/document_file.h"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <utility>

#include "bnote/editor/highlight_color.h"
#include "bnote/storage/version_number.h"
#include "bnote/version.h"

namespace bnote {

namespace {

// Cursor over the input; every read method returns false on any mismatch.
class Reader {
public:
    explicit Reader(const std::string& bytes) : bytes_(bytes) {}

    // True if the next bytes are `s`, without reading them.
    bool startsWith(const std::string& s) const { return bytes_.compare(pos_, s.size(), s) == 0; }

    // Reads up to and including the next line end, which is not part of `out`.
    bool line(std::string& out) {
        const std::size_t end = bytes_.find('\n', pos_);
        if (end == std::string::npos) return false;
        out.assign(bytes_, pos_, end - pos_);
        pos_ = end + 1;
        return true;
    }

    bool literal(const std::string& s) {
        if (bytes_.compare(pos_, s.size(), s) != 0 || pos_ + s.size() > bytes_.size()) {
            return false;
        }
        pos_ += s.size();
        return true;
    }

    // Reads decimal digits (optionally negative) terminated by `end`.
    bool integer(char end, std::int64_t& out) {
        char found = 0;
        return integer(std::string_view(&end, 1), out, found);
    }

    // The same, ended by any one of `ends`; `end` is the one that was there.
    bool integer(std::string_view ends, std::int64_t& out, char& end) {
        bool negative = false;
        if (pos_ < bytes_.size() && bytes_[pos_] == '-') {
            negative = true;
            ++pos_;
        }
        const std::int64_t max = std::numeric_limits<std::int64_t>::max();
        std::int64_t value = 0;
        std::size_t digits = 0;
        while (pos_ < bytes_.size() && bytes_[pos_] >= '0' && bytes_[pos_] <= '9') {
            int d = bytes_[pos_] - '0';
            if (value > (max - d) / 10) return false;
            value = value * 10 + d;
            ++pos_;
            ++digits;
        }
        if (digits == 0 || pos_ >= bytes_.size() || ends.find(bytes_[pos_]) == std::string_view::npos) return false;
        end = bytes_[pos_++];
        out = negative ? -value : value;
        return true;
    }

    bool block(std::int64_t length, std::string& out) {
        if (length < 0 || static_cast<std::uint64_t>(length) > bytes_.size() - pos_) {
            return false;
        }
        out.assign(bytes_, pos_, static_cast<std::size_t>(length));
        pos_ += static_cast<std::size_t>(length);
        return true;
    }

    bool atEnd() const { return pos_ == bytes_.size(); }

private:
    const std::string& bytes_;
    std::size_t pos_ = 0;
};

// One highlight per line: "startRow startCol endRow endCol color". Files from the first version
// of highlights have no color on a line ("startRow startCol endRow endCol"); those highlights
// were all yellow, so that is the color they get. Everything is written in the full form.
std::string serializeHighlights(const std::vector<StoredHighlight>& highlights) {
    std::string out = "HIGHLIGHTS " + std::to_string(highlights.size()) + "\n";
    for (const StoredHighlight& h : highlights) {
        out += std::to_string(h.startRow) + " " + std::to_string(h.startCol) + " " +
               std::to_string(h.endRow) + " " + std::to_string(h.endCol) + " " + std::to_string(h.color) + "\n";
    }
    return out;
}

// Reads the block written by serializeHighlights. Positions must be non-negative, each
// highlight must cover at least one character, and the color must be one of the eight.
bool parseHighlights(Reader& r, std::vector<StoredHighlight>& out) {
    std::int64_t count = 0;
    if (!r.literal("HIGHLIGHTS ") || !r.integer('\n', count) || count < 0) return false;
    for (std::int64_t i = 0; i < count; ++i) {
        StoredHighlight h{};
        char afterEndCol = 0;
        if (!r.integer(' ', h.startRow) || !r.integer(' ', h.startCol) ||
            !r.integer(' ', h.endRow) || !r.integer(" \n", h.endCol, afterEndCol)) {
            return false;
        }
        h.color = kDefaultHighlightColor;
        if (afterEndCol == ' ' && !r.integer('\n', h.color)) return false;
        const bool negative = h.startRow < 0 || h.startCol < 0 || h.endRow < 0 || h.endCol < 0;
        const bool coversText = h.startRow < h.endRow || (h.startRow == h.endRow && h.startCol < h.endCol);
        const bool knownColor = h.color >= 0 && h.color <= kMaxHighlightColor;
        if (negative || !coversText || !knownColor) return false;
        out.push_back(h);
    }
    return true;
}

// The first lines of a file: "BNOTE <format>" and, from format 2 on, "OLDEST <version>", the oldest
// bnote that can open it. Files from format 1 do not say, and every release can read those.
struct Header {
    int format = 0;
    std::optional<VersionNumber> oldest;
};

bool parseHeader(Reader& r, Header& header) {
    std::int64_t format = 0;
    if (!r.literal("BNOTE ") || !r.integer('\n', format) || format < 1 ||
        format > std::numeric_limits<int>::max()) {
        return false;
    }
    header.format = static_cast<int>(format);
    if (header.format == 1) return true;
    std::string version;
    if (!r.literal("OLDEST ") || !r.line(version)) return false;
    header.oldest = parseVersionNumber(version);
    return header.oldest.has_value();
}

// True when `header` says a newer bnote than this one is needed.
bool needsNewerProgram(const Header& header) {
    const std::optional<VersionNumber> program = parseVersionNumber(kVersion);
    return header.oldest && program && *program < *header.oldest;
}

}  // namespace

std::string serializeDocument(const StoredDocument& doc) {
    std::string out = "BNOTE " + std::to_string(kFormatVersion) + "\nOLDEST " + kOldestCompatibleVersion + "\n";
    out += "CURRENT " + std::to_string(doc.current.size()) + "\n";
    out += doc.current;
    out += "VERSIONS " + std::to_string(doc.versions.size()) + "\n";
    for (std::size_t i = 0; i < doc.versions.size(); ++i) {
        const StoredVersion& v = doc.versions[i];
        out += "VERSION " + std::to_string(i) + " " + std::to_string(v.unixSeconds) + " " +
               std::to_string(v.text.size()) + "\n";
        out += v.text;
    }
    // Written only when there are highlights, so other documents are stored as they always were.
    if (!doc.highlights.empty()) out += serializeHighlights(doc.highlights);
    return out;
}

std::optional<StoredDocument> parseDocument(const std::string& bytes) {
    Reader r(bytes);
    StoredDocument doc;
    std::int64_t n = 0;

    Header header;
    if (!parseHeader(r, header) || needsNewerProgram(header)) return std::nullopt;
    doc.format = header.format;
    if (!r.literal("CURRENT ") || !r.integer('\n', n) || !r.block(n, doc.current)) {
        return std::nullopt;
    }
    std::int64_t count = 0;
    if (!r.literal("VERSIONS ") || !r.integer('\n', count) || count < 0) return std::nullopt;

    for (std::int64_t i = 0; i < count; ++i) {
        std::int64_t index = 0, seconds = 0, length = 0;
        StoredVersion v;
        if (!r.literal("VERSION ") || !r.integer(' ', index) || index != i ||
            !r.integer(' ', seconds) || !r.integer('\n', length) || !r.block(length, v.text)) {
            return std::nullopt;
        }
        v.unixSeconds = seconds;
        doc.versions.push_back(std::move(v));
    }
    if (header.format > kFormatVersion) {
        // A newer format that this program may still read only ever adds to what follows the versions,
        // so what is known is read and the rest is left alone.
        if (r.startsWith("HIGHLIGHTS ") && !parseHighlights(r, doc.highlights)) return std::nullopt;
        return doc;
    }
    if (!r.atEnd() && !parseHighlights(r, doc.highlights)) return std::nullopt;
    if (!r.atEnd()) return std::nullopt;
    return doc;
}

std::optional<std::string> versionNeededToOpen(const std::string& bytes) {
    Reader r(bytes);
    Header header;
    if (!parseHeader(r, header) || !needsNewerProgram(header)) return std::nullopt;
    return toString(*header.oldest);
}

}  // namespace bnote
