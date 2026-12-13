#include "bnote/storage/document_file.h"

#include <cstddef>
#include <limits>
#include <utility>

namespace bnote {

namespace {

constexpr const char* kHeader = "BNOTE 1\n";

// Cursor over the input; every read method returns false on any mismatch.
class Reader {
public:
    explicit Reader(const std::string& bytes) : bytes_(bytes) {}

    bool literal(const std::string& s) {
        if (bytes_.compare(pos_, s.size(), s) != 0 || pos_ + s.size() > bytes_.size()) {
            return false;
        }
        pos_ += s.size();
        return true;
    }

    // Reads decimal digits (optionally negative) terminated by `end`.
    bool integer(char end, std::int64_t& out) {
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
        if (digits == 0 || pos_ >= bytes_.size() || bytes_[pos_] != end) return false;
        ++pos_;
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

}  // namespace

std::string serializeDocument(const StoredDocument& doc) {
    std::string out = kHeader;
    out += "CURRENT " + std::to_string(doc.current.size()) + "\n";
    out += doc.current;
    out += "VERSIONS " + std::to_string(doc.versions.size()) + "\n";
    for (std::size_t i = 0; i < doc.versions.size(); ++i) {
        const StoredVersion& v = doc.versions[i];
        out += "VERSION " + std::to_string(i) + " " + std::to_string(v.unixSeconds) + " " +
               std::to_string(v.text.size()) + "\n";
        out += v.text;
    }
    return out;
}

std::optional<StoredDocument> parseDocument(const std::string& bytes) {
    Reader r(bytes);
    StoredDocument doc;
    std::int64_t n = 0;

    if (!r.literal(kHeader)) return std::nullopt;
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
    if (!r.atEnd()) return std::nullopt;
    return doc;
}

}  // namespace bnote
