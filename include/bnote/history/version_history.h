#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "bnote/history/line_diff.h"
#include "bnote/storage/document_file.h"

namespace bnote {

class VersionHistory {
public:
    explicit VersionHistory(std::vector<StoredVersion> versions = {});

    // Appends a version, with the reason it was recorded; no de-duplication.
    void record(std::string text, std::int64_t unixSeconds, VersionTrigger trigger = VersionTrigger::Unknown);
    // Records a copy of version `index` as the newest version (a Revert).
    void revertTo(std::size_t index, std::int64_t unixSeconds);

    std::size_t size() const;
    const StoredVersion& at(std::size_t index) const;  // oldest = 0
    // Diff against version index-1; version 0 diffs against empty text.
    std::vector<DiffLine> changesIn(std::size_t index) const;
    const std::vector<StoredVersion>& versions() const;

private:
    std::vector<StoredVersion> versions_;
};

}  // namespace bnote
