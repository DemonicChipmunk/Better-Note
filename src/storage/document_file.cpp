#include "bnote/storage/document_file.h"

#include <charconv>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#include "bnote/editor/highlight_color.h"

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

// The first line of a file: "BNOTE <format>". Builds made while format 2 was being written also put
// an "OLDEST <version>" line under it. No release did, but documents saved by those builds exist, so
// that line is skipped, whatever it says.
bool parseHeader(Reader& r, int& format) {
    std::int64_t number = 0;
    if (!r.literal("BNOTE ") || !r.integer('\n', number) || number < 1 ||
        number > std::numeric_limits<int>::max()) {
        return false;
    }
    format = static_cast<int>(number);
    if (format == 2 && r.startsWith("OLDEST ")) {
        std::string skipped;
        return r.line(skipped);
    }
    return true;
}

// The reason after a version's length: "manual", "close", "characters", "time" or "revert".
std::optional<VersionTrigger> triggerNamed(const std::string& name) {
    for (VersionTrigger t : {VersionTrigger::Manual, VersionTrigger::Close, VersionTrigger::Characters,
                             VersionTrigger::Time, VersionTrigger::Revert}) {
        if (name == versionTriggerName(t)) return t;
    }
    return std::nullopt;
}

// One field of the POLICY line: digits only, or the word "auto" (not set).
bool parseRuleField(const std::string& token, std::optional<std::int64_t>& out) {
    if (token == "auto") {
        out = std::nullopt;
        return true;
    }
    if (token.empty() || token.find_first_not_of("0123456789") != std::string::npos) return false;
    std::int64_t value = 0;
    const auto [end, error] = std::from_chars(token.data(), token.data() + token.size(), value);
    if (error != std::errc() || end != token.data() + token.size()) return false;
    out = value;
    return true;
}

// "POLICY <characters> <percent> <seconds>": each a number or "auto", the percent no more than 100.
// A development build of format 2 wrote only "POLICY <characters or auto> <seconds>", with the seconds
// always a number; that is still read, with no percent.
bool parsePolicy(Reader& r, VersionRules& out) {
    std::string line;
    if (!r.literal("POLICY ") || !r.line(line)) return false;
    std::vector<std::string> fields(1);
    for (char c : line) {
        if (c == ' ') {
            fields.emplace_back();
        } else {
            fields.back() += c;
        }
    }
    VersionRules rules;
    if (fields.size() == 3) {
        if (!parseRuleField(fields[0], rules.changedCharacters) || !parseRuleField(fields[1], rules.changedPercent) ||
            !parseRuleField(fields[2], rules.seconds)) {
            return false;
        }
        if (rules.changedPercent && *rules.changedPercent > 100) return false;
    } else if (fields.size() == 2) {
        if (!parseRuleField(fields[0], rules.changedCharacters) || fields[1] == "auto" ||
            !parseRuleField(fields[1], rules.seconds)) {
            return false;
        }
    } else {
        return false;
    }
    out = rules;
    return true;
}

// A field of the POLICY line as it is written.
std::string ruleField(const std::optional<std::int64_t>& value) {
    return value ? std::to_string(*value) : std::string("auto");
}

// "VERSION <index> <seconds> <length>", then " <reason>" in format 2 and later, then a line end and
// <length> bytes of text.
bool parseVersion(Reader& r, std::int64_t position, int format, StoredVersion& out) {
    std::int64_t index = 0, seconds = 0, length = 0;
    char after = 0;
    if (!r.literal("VERSION ") || !r.integer(' ', index) || index != position || !r.integer(' ', seconds) ||
        !r.integer(" \n", length, after)) {
        return false;
    }
    StoredVersion v;
    if (after == ' ') {
        std::string name;
        if (format < 2 || !r.line(name)) return false;
        const std::optional<VersionTrigger> trigger = triggerNamed(name);
        if (!trigger) return false;
        v.trigger = *trigger;
    }
    if (!r.block(length, v.text)) return false;
    v.unixSeconds = seconds;
    out = std::move(v);
    return true;
}

// Reads a document. With `salvage`, damage after the text ends the reading instead of failing it: what
// was read up to there is returned, marked damaged.
std::optional<StoredDocument> readDocument(const std::string& bytes, bool salvage) {
    Reader r(bytes);
    StoredDocument doc;
    std::int64_t n = 0;

    if (!parseHeader(r, doc.format) || doc.format > kFormatVersion) return std::nullopt;
    if (!r.literal("CURRENT ") || !r.integer('\n', n) || !r.block(n, doc.current)) {
        return std::nullopt;
    }
    const auto damagedAfterText = [&]() -> std::optional<StoredDocument> {
        if (!salvage) return std::nullopt;
        doc.damaged = true;
        return std::move(doc);
    };

    // Formats before 2 had no policy, and neither did development builds of 2.
    if (doc.format >= 2 && r.startsWith("POLICY ") && !parsePolicy(r, doc.rules)) return damagedAfterText();

    std::int64_t count = 0;
    if (!r.literal("VERSIONS ") || !r.integer('\n', count) || count < 0) return damagedAfterText();
    for (std::int64_t i = 0; i < count; ++i) {
        StoredVersion v;
        if (!parseVersion(r, i, doc.format, v)) return damagedAfterText();
        doc.versions.push_back(std::move(v));
    }
    if (!r.atEnd() && !parseHighlights(r, doc.highlights)) {
        doc.highlights.clear();
        return damagedAfterText();
    }
    if (!r.atEnd()) return damagedAfterText();
    return doc;
}

}  // namespace

const char* versionTriggerName(VersionTrigger trigger) {
    switch (trigger) {
    case VersionTrigger::Manual:     return "manual";
    case VersionTrigger::Close:      return "close";
    case VersionTrigger::Characters: return "characters";
    case VersionTrigger::Time:       return "time";
    case VersionTrigger::Revert:     return "revert";
    case VersionTrigger::Unknown:    break;
    }
    return "";
}

std::string serializeDocument(const StoredDocument& doc) {
    std::string out = "BNOTE " + std::to_string(kFormatVersion) + "\n";
    out += "CURRENT " + std::to_string(doc.current.size()) + "\n";
    out += doc.current;
    out += "POLICY " + ruleField(doc.rules.changedCharacters) + " " + ruleField(doc.rules.changedPercent) + " " +
           ruleField(doc.rules.seconds) + "\n";
    out += "VERSIONS " + std::to_string(doc.versions.size()) + "\n";
    for (std::size_t i = 0; i < doc.versions.size(); ++i) {
        const StoredVersion& v = doc.versions[i];
        out += "VERSION " + std::to_string(i) + " " + std::to_string(v.unixSeconds) + " " +
               std::to_string(v.text.size());
        // A version whose reason is not known is written as it always was.
        if (v.trigger != VersionTrigger::Unknown) out += std::string(" ") + versionTriggerName(v.trigger);
        out += "\n";
        out += v.text;
    }
    // Written only when there are highlights, so other documents are stored as they always were.
    if (!doc.highlights.empty()) out += serializeHighlights(doc.highlights);
    return out;
}

std::optional<StoredDocument> parseDocument(const std::string& bytes) { return readDocument(bytes, false); }

std::optional<StoredDocument> salvageDocument(const std::string& bytes) { return readDocument(bytes, true); }

std::optional<int> newerFormatOf(const std::string& bytes) {
    Reader r(bytes);
    int format = 0;
    if (!parseHeader(r, format) || format <= kFormatVersion) return std::nullopt;
    return format;
}

}  // namespace bnote
