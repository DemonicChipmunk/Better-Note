#include "bnote/history/version_history.h"

#include <utility>

namespace bnote {

VersionHistory::VersionHistory(std::vector<StoredVersion> versions)
    : versions_(std::move(versions)) {}

void VersionHistory::record(std::string text, std::int64_t unixSeconds, VersionTrigger trigger) {
    versions_.push_back(StoredVersion{unixSeconds, std::move(text), trigger});
}

void VersionHistory::revertTo(std::size_t index, std::int64_t unixSeconds) {
    record(versions_.at(index).text, unixSeconds, VersionTrigger::Revert);
}

std::size_t VersionHistory::size() const { return versions_.size(); }

const StoredVersion& VersionHistory::at(std::size_t index) const { return versions_.at(index); }

std::vector<DiffLine> VersionHistory::changesIn(std::size_t index) const {
    const std::string& after = versions_.at(index).text;
    if (index == 0) {
        // Everything is new; diffing against "" would report a spurious empty removed line.
        std::vector<DiffLine> lines;
        std::size_t start = 0;
        while (true) {
            std::size_t end = after.find('\n', start);
            if (end == std::string::npos) {
                lines.push_back({DiffKind::Added, after.substr(start)});
                break;
            }
            lines.push_back({DiffKind::Added, after.substr(start, end - start)});
            start = end + 1;
        }
        return lines;
    }
    return diffLines(versions_[index - 1].text, after);
}

const std::vector<StoredVersion>& VersionHistory::versions() const { return versions_; }

}  // namespace bnote
